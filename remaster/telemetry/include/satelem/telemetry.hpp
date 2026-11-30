#pragma once
// satelem: allocation-free on-frame telemetry primitives (C++17).
#include <algorithm>
#include <atomic>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

namespace satelem {

inline constexpr std::size_t kMaxTimers = 32U;
struct FrameSample {
    std::uint64_t frame = 0U;
    std::uint64_t timestamp_us = 0U;
    double frame_ms = 0.0;
    std::array<double, kMaxTimers> timer_ms{};
};

// Single-producer/single-consumer ring. The producer owns push(), consumer owns pop().
template <std::size_t Capacity>
class SpscRing {
    static_assert(Capacity > 1U, "ring must have at least two slots");
    std::array<FrameSample, Capacity> data_{};
    alignas(64) std::atomic<std::size_t> write_{0U};
    alignas(64) std::atomic<std::size_t> read_{0U};
public:
    bool push(const FrameSample& value) noexcept {
        const std::size_t write = write_.load(std::memory_order_relaxed);
        const std::size_t read = read_.load(std::memory_order_acquire);
        if (write - read >= Capacity) return false;
        data_[write % Capacity] = value;
        write_.store(write + 1U, std::memory_order_release);
        return true;
    }
    bool pop(FrameSample& value) noexcept {
        const std::size_t read = read_.load(std::memory_order_relaxed);
        if (read == write_.load(std::memory_order_acquire)) return false;
        value = data_[read % Capacity];
        read_.store(read + 1U, std::memory_order_release);
        return true;
    }
    std::size_t size() const noexcept { return write_.load(std::memory_order_acquire) - read_.load(std::memory_order_acquire); }
    std::size_t dropped_capacity() const noexcept { return 0U; }
};

class TimerRegistry;
class ScopedTimer {
    TimerRegistry* registry_ = nullptr;
    std::array<double, kMaxTimers>* sink_ = nullptr;
    std::size_t timer_ = kMaxTimers;
    std::chrono::steady_clock::time_point started_{};
public:
    ScopedTimer() noexcept = default;
    ScopedTimer(TimerRegistry& registry, std::array<double, kMaxTimers>& sink, std::size_t timer) noexcept;
    ScopedTimer(TimerRegistry& registry, std::array<double, kMaxTimers>& sink, const char* name) noexcept;
    ScopedTimer(const ScopedTimer&) = delete;
    ScopedTimer& operator=(const ScopedTimer&) = delete;
    ScopedTimer(ScopedTimer&& other) noexcept : registry_(other.registry_), sink_(other.sink_), timer_(other.timer_), started_(other.started_) { other.registry_ = nullptr; }
    ScopedTimer& operator=(ScopedTimer&&) = delete;
    ~ScopedTimer() noexcept;
};

class TimerRegistry {
public:
    struct Entry { char name[32]{}; bool used = false; };
private:
    std::array<Entry, kMaxTimers> entries_{};
public:
    std::size_t register_timer(const char* name) noexcept {
        if (name == nullptr || name[0] == '\0') return kMaxTimers;
        for (std::size_t i = 0U; i < entries_.size(); ++i) if (entries_[i].used && std::strncmp(entries_[i].name, name, sizeof(entries_[i].name)) == 0) return i;
        for (std::size_t i = 0U; i < entries_.size(); ++i) if (!entries_[i].used) {
            std::strncpy(entries_[i].name, name, sizeof(entries_[i].name) - 1U);
            entries_[i].name[sizeof(entries_[i].name) - 1U] = '\0'; entries_[i].used = true; return i;
        }
        return kMaxTimers;
    }
    std::size_t find(const char* name) const noexcept {
        if (name == nullptr) return kMaxTimers;
        for (std::size_t i = 0U; i < entries_.size(); ++i) if (entries_[i].used && std::strncmp(entries_[i].name, name, sizeof(entries_[i].name)) == 0) return i;
        return kMaxTimers;
    }
    const Entry& entry(std::size_t index) const noexcept { return entries_[index]; }
    std::size_t size() const noexcept { std::size_t count = 0U; for (const Entry& e : entries_) if (e.used) ++count; return count; }
};
inline ScopedTimer::ScopedTimer(TimerRegistry& registry, std::array<double, kMaxTimers>& sink, std::size_t timer) noexcept : registry_(&registry), sink_(&sink), timer_(timer), started_(std::chrono::steady_clock::now()) {}
inline ScopedTimer::ScopedTimer(TimerRegistry& registry, std::array<double, kMaxTimers>& sink, const char* name) noexcept : ScopedTimer(registry, sink, registry.register_timer(name)) {}
inline ScopedTimer::~ScopedTimer() noexcept {
    if (registry_ != nullptr && sink_ != nullptr && timer_ < kMaxTimers) {
        const auto elapsed = std::chrono::steady_clock::now() - started_;
        (*sink_)[timer_] += std::chrono::duration<double, std::milli>(elapsed).count();
    }
}

struct WindowStats {
    std::size_t samples = 0U;
    double average_frame_ms = 0.0;
    double p50_frame_ms = 0.0;
    double p95_frame_ms = 0.0;
    double p99_frame_ms = 0.0;
    double one_percent_low_fps = 0.0;
    double point_one_percent_low_fps = 0.0;
    std::size_t stutter_count = 0U;
    std::uint64_t dropped_samples = 0U;
};
inline double percentile_nearest_rank(std::vector<double> values, double quantile) {
    if (values.empty()) return 0.0;
    std::sort(values.begin(), values.end());
    const double rank = std::ceil(quantile * static_cast<double>(values.size()));
    const std::size_t index = rank <= 1.0 ? 0U : static_cast<std::size_t>(rank - 1.0);
    return values[(std::min)(index, values.size() - 1U)];
}
inline WindowStats summarize(const std::vector<FrameSample>& samples, double stutter_factor = 2.0) {
    WindowStats out{}; out.samples = samples.size();
    if (samples.empty()) return out;
    std::vector<double> times; times.reserve(samples.size()); double sum = 0.0;
    for (const FrameSample& sample : samples) if (std::isfinite(sample.frame_ms) && sample.frame_ms > 0.0) { times.push_back(sample.frame_ms); sum += sample.frame_ms; }
    if (times.empty()) return out;
    out.samples = times.size(); out.average_frame_ms = sum / static_cast<double>(times.size());
    out.p50_frame_ms = percentile_nearest_rank(times, 0.50); out.p95_frame_ms = percentile_nearest_rank(times, 0.95); out.p99_frame_ms = percentile_nearest_rank(times, 0.99);
    const double p99_0 = percentile_nearest_rank(times, 0.99); const double p999 = percentile_nearest_rank(times, 0.999);
    out.one_percent_low_fps = p99_0 > 0.0 ? 1000.0 / p99_0 : 0.0; out.point_one_percent_low_fps = p999 > 0.0 ? 1000.0 / p999 : 0.0;
    for (std::size_t i = 0U; i < samples.size(); ++i) {
        const std::size_t begin = i > 31U ? i - 31U : 0U; std::vector<double> rolling; rolling.reserve(i - begin + 1U);
        for (std::size_t j = begin; j <= i; ++j) if (samples[j].frame_ms > 0.0 && std::isfinite(samples[j].frame_ms)) rolling.push_back(samples[j].frame_ms);
        const double median = percentile_nearest_rank(rolling, 0.50);
        if (median > 0.0 && samples[i].frame_ms > stutter_factor * median) ++out.stutter_count;
    }
    return out;
}

class CsvWriter {
    std::FILE* file_ = nullptr;
public:
    CsvWriter() noexcept = default;
    ~CsvWriter() noexcept { close(); }
    bool open(const char* path, const TimerRegistry& registry) noexcept {
        close(); file_ = std::fopen(path, "wb"); if (file_ == nullptr) return false;
        std::fputs("frame,timestamp_us,frame_ms,stutter", file_);
        for (std::size_t i = 0U; i < registry.size(); ++i) { std::fputc(',', file_); std::fputs(registry.entry(i).name, file_); }
        std::fputc('\n', file_); return true;
    }
    bool write(const FrameSample& sample, bool stutter, const TimerRegistry& registry) noexcept {
        if (file_ == nullptr) return false;
        std::fprintf(file_, "%llu,%llu,%.6f,%u", static_cast<unsigned long long>(sample.frame), static_cast<unsigned long long>(sample.timestamp_us), sample.frame_ms, stutter ? 1U : 0U);
        for (std::size_t i = 0U; i < registry.size(); ++i) std::fprintf(file_, ",%.6f", sample.timer_ms[i]);
        std::fputc('\n', file_); return true;
    }
    void flush() noexcept { if (file_ != nullptr) std::fflush(file_); }
    void close() noexcept { if (file_ != nullptr) { std::fflush(file_); std::fclose(file_); file_ = nullptr; } }
};

} // namespace satelem
