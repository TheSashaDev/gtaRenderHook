#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <array>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "satelem/telemetry.hpp"
#include "hooking.hpp"
namespace {
constexpr std::uintptr_t kGameProcessCallSite = 0x53E981u; // plugin-sdk Events::gameProcessEvent / Idle
constexpr std::uintptr_t kFrameCounter = 0xB7CB4Cu; // CTimer::m_FrameCounter sanity check
telemetry_hook::CallTarget g_original_frame_target = nullptr;
struct Config { bool enabled = true; unsigned window_seconds = 10U; double stutter_factor = 2.0; char csv_path[MAX_PATH] = "telemetry.csv"; };
Config g_config{}; HMODULE g_self = nullptr; FILE* g_log = nullptr; LONG g_state = 0; LONG g_disabled = 0;
class Runtime {
    using Clock = std::chrono::steady_clock;
    satelem::SpscRing<4096U> ring_{}; satelem::TimerRegistry timers_{}; satelem::CsvWriter csv_{};
    satelem::FrameSample current_{}; std::vector<satelem::FrameSample> window_{}; std::vector<satelem::WindowStats> session_{};
    std::uint32_t frame_counter_ = 0U; bool have_frame_ = false; Clock::time_point window_start_{}; unsigned window_index_ = 0U;
    std::array<std::uint64_t, satelem::kMaxTimers> timer_start_{}; std::array<bool, satelem::kMaxTimers> timer_active_{};
    std::uint64_t qpc_frequency_ = 0U; std::uint64_t last_qpc_ = 0U; std::uint64_t window_qpc_ = 0U; std::uint64_t sanity_repeats_ = 0U; std::uint32_t last_sanity_counter_ = 0U;
    double elapsed_ms(std::uint64_t begin, std::uint64_t end) const noexcept { return (static_cast<double>(end - begin) * 1000.0) / static_cast<double>(qpc_frequency_); }
    void path_for_window(char* output, std::size_t capacity, unsigned index) const noexcept {
        char base[MAX_PATH]{}; std::strncpy(base, g_config.csv_path, sizeof(base) - 1U); base[sizeof(base) - 1U] = '\0';
        char* dot = std::strrchr(base, '.'); if (dot != nullptr) *dot = '\0'; _snprintf_s(output, capacity, _TRUNCATE, "%s_%04u.csv", base, index);
    }
    bool is_stutter(const std::vector<satelem::FrameSample>& values, std::size_t index) const noexcept {
        const std::size_t begin = index > 31U ? index - 31U : 0U; std::array<double, 32U> values_copy{}; std::size_t count = 0U;
        for (std::size_t i = begin; i <= index && count < values_copy.size(); ++i) if (values[i].frame_ms > 0.0 && std::isfinite(values[i].frame_ms)) values_copy[count++] = values[i].frame_ms;
        if (count == 0U) return false; std::sort(values_copy.begin(), values_copy.begin() + static_cast<std::ptrdiff_t>(count)); const double median = values_copy[(count - 1U) / 2U]; return median > 0.0 && values[index].frame_ms > g_config.stutter_factor * median;
    }
    void flush_window() noexcept {
        satelem::FrameSample sample{}; while (ring_.pop(sample)) window_.push_back(sample); if (window_.empty()) return;
        const satelem::WindowStats stats = satelem::summarize(window_, g_config.stutter_factor); session_.push_back(stats); char path[MAX_PATH]{}; path_for_window(path, sizeof(path), ++window_index_);
        if (csv_.open(path, timers_)) { for (std::size_t i = 0U; i < window_.size(); ++i) csv_.write(window_[i], is_stutter(window_, i), timers_); csv_.close(); }
        window_.clear(); window_start_ = Clock::now(); LARGE_INTEGER boundary{}; QueryPerformanceCounter(&boundary); window_qpc_ = static_cast<std::uint64_t>(boundary.QuadPart);
    }
public:
    bool initialize() noexcept {
        window_.reserve(4096U); session_.reserve(256U); timers_.register_timer("entities"); timers_.register_timer("ik"); timers_.register_timer("streaming"); window_start_ = Clock::now();
        LARGE_INTEGER frequency{}; if (QueryPerformanceFrequency(&frequency)) qpc_frequency_ = static_cast<std::uint64_t>(frequency.QuadPart); LARGE_INTEGER start{}; QueryPerformanceCounter(&start); window_qpc_ = static_cast<std::uint64_t>(start.QuadPart); return qpc_frequency_ != 0U;
    }
    std::size_t timer(const char* name) noexcept { return timers_.find(name); }
    void begin_timer(std::size_t id) noexcept { if (id >= satelem::kMaxTimers || timer_active_[id]) return; LARGE_INTEGER value{}; QueryPerformanceCounter(&value); timer_start_[id] = static_cast<std::uint64_t>(value.QuadPart); timer_active_[id] = true; }
    void end_timer(std::size_t id) noexcept { if (id >= satelem::kMaxTimers || !timer_active_[id]) return; LARGE_INTEGER value{}; QueryPerformanceCounter(&value); const double ms = (static_cast<double>(static_cast<std::uint64_t>(value.QuadPart) - timer_start_[id]) * 1000.0) / static_cast<double>(qpc_frequency_); current_.timer_ms[id] += ms; timer_active_[id] = false; }
    void on_frame_boundary() noexcept {
        if (!g_config.enabled || InterlockedCompareExchange(&g_disabled, 0, 0) != 0) return;
        LARGE_INTEGER counter{}; QueryPerformanceCounter(&counter); const std::uint64_t now = static_cast<std::uint64_t>(counter.QuadPart);
        const std::uint32_t observed = *reinterpret_cast<volatile std::uint32_t*>(kFrameCounter);
        if (!have_frame_) { have_frame_ = true; frame_counter_ = observed; last_sanity_counter_ = observed; last_qpc_ = now; current_.frame = observed; return; }
        // The call site is the authoritative frame boundary. The game counter is only a sanity signal: menu/replay paths can legitimately repeat it.
        const bool counter_repeated = observed == last_sanity_counter_; if (counter_repeated) ++sanity_repeats_;
        current_.frame = observed; current_.timestamp_us = static_cast<std::uint64_t>((static_cast<long double>(now) * 1000000.0L) / static_cast<long double>(qpc_frequency_)); current_.frame_ms = elapsed_ms(last_qpc_, now); ring_.push(current_); current_ = satelem::FrameSample{}; frame_counter_ = observed; last_sanity_counter_ = observed; current_.frame = observed; last_qpc_ = now;
        if (elapsed_ms(window_qpc_, now) >= static_cast<double>(g_config.window_seconds) * 1000.0) { window_qpc_ = now; flush_window(); }
    }
    void shutdown() noexcept { if (have_frame_) { LARGE_INTEGER counter{}; QueryPerformanceCounter(&counter); const std::uint64_t now = static_cast<std::uint64_t>(counter.QuadPart); current_.frame = frame_counter_; current_.timestamp_us = static_cast<std::uint64_t>((static_cast<long double>(now) * 1000000.0L) / static_cast<long double>(qpc_frequency_)); current_.frame_ms = elapsed_ms(last_qpc_, now); ring_.push(current_); } flush_window(); char path[MAX_PATH]{}; _snprintf_s(path, sizeof(path), _TRUNCATE, "%s_session_summary.csv", g_config.csv_path); FILE* summary = std::fopen(path, "wb"); if (!summary) return; std::fputs("window,samples,avg_frame_ms,p50_frame_ms,p95_frame_ms,p99_frame_ms,one_percent_low_fps,point_one_percent_low_fps,stutter_count\n", summary); for (std::size_t i = 0U; i < session_.size(); ++i) { const auto& s = session_[i]; std::fprintf(summary, "%u,%zu,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%zu\n", static_cast<unsigned>(i + 1U), s.samples, s.average_frame_ms, s.p50_frame_ms, s.p95_frame_ms, s.p99_frame_ms, s.one_percent_low_fps, s.point_one_percent_low_fps, s.stutter_count); } std::fclose(summary); }
};
Runtime g_runtime;
void Log(const char* message) noexcept { if (g_log) { std::fputs(message, g_log); std::fputc('\n', g_log); std::fflush(g_log); } OutputDebugStringA(message); OutputDebugStringA("\n"); }
void ReadConfig() noexcept {
    char module_path[MAX_PATH]{}; GetModuleFileNameA(g_self, module_path, MAX_PATH); char* slash = std::strrchr(module_path, '\\'); if (slash) *slash = '\0'; char ini[MAX_PATH]{}; _snprintf_s(ini, sizeof(ini), _TRUNCATE, "%s\\telemetry.ini", module_path);
    g_config.enabled = GetPrivateProfileIntA("telemetry", "enable", 1, ini) != 0; g_config.window_seconds = static_cast<unsigned>((std::max)(1, GetPrivateProfileIntA("telemetry", "window_seconds", 10, ini))); char factor[32]{}; GetPrivateProfileStringA("telemetry", "stutter_factor", "2.0", factor, sizeof(factor), ini); const double parsed = std::strtod(factor, nullptr); if (parsed > 1.0 && std::isfinite(parsed)) g_config.stutter_factor = parsed;
    GetPrivateProfileStringA("telemetry", "csv_path", "telemetry.csv", g_config.csv_path, sizeof(g_config.csv_path), ini);
    char exe_path[MAX_PATH]{}; GetModuleFileNameA(nullptr, exe_path, MAX_PATH); slash = std::strrchr(exe_path, '\\'); if (slash) *slash = '\0'; char resolved[MAX_PATH]{}; if (g_config.csv_path[0] != '\\' && !(std::strlen(g_config.csv_path) > 1U && g_config.csv_path[1] == ':')) { _snprintf_s(resolved, sizeof(resolved), _TRUNCATE, "%s\\%s", exe_path, g_config.csv_path); std::strncpy(g_config.csv_path, resolved, sizeof(g_config.csv_path) - 1U); g_config.csv_path[sizeof(g_config.csv_path) - 1U] = '\0'; }
}
void __cdecl HookFrameCall() noexcept { if (g_original_frame_target != nullptr) g_original_frame_target(); if (InterlockedCompareExchange(&g_disabled, 0, 0) == 0) { __try { g_runtime.on_frame_boundary(); } __except(EXCEPTION_EXECUTE_HANDLER) { InterlockedExchange(&g_disabled, 1); Log("telemetry: disabled after access fault"); } } }
bool Install(HMODULE self) noexcept { g_self = self; if (!telemetry_hook::IsSa10UsModule(GetModuleHandleA(nullptr))) { Log("telemetry: not GTA SA 1.0 US Hoodlum; refused"); return false; } if (!telemetry_hook::InstallCallSite(reinterpret_cast<void*>(kGameProcessCallSite), reinterpret_cast<void*>(&HookFrameCall), g_original_frame_target)) return false; Log("telemetry: chained existing frame-loop CALL target"); return true; }
void TryInstall(HMODULE self) noexcept { if (InterlockedCompareExchange(&g_state, 1, 0) != 0) return; ReadConfig(); g_runtime.initialize(); if (!g_config.enabled) { InterlockedExchange(&g_state, 2); Log("telemetry: disabled by configuration"); return; } if (Install(self)) { InterlockedExchange(&g_state, 2); Log("telemetry: cooperative frame CALL installed at 0x53E981"); } else InterlockedExchange(&g_state, 3); }
}
extern "C" __declspec(dllexport) void InitializeASI() noexcept { HMODULE self = nullptr; GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(&InitializeASI), &self); TryInstall(self); }
extern "C" __declspec(dllexport) unsigned TelemetryTimerRegister(const char* name) noexcept { return static_cast<unsigned>(g_runtime.timer(name)); }
extern "C" __declspec(dllexport) void TelemetryTimerBegin(const char* name) noexcept { g_runtime.begin_timer(g_runtime.timer(name)); }
extern "C" __declspec(dllexport) void TelemetryTimerEnd(const char* name) noexcept { g_runtime.end_timer(g_runtime.timer(name)); }
extern "C" BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) noexcept { if (reason == DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(instance); g_self = instance; } if (reason == DLL_PROCESS_DETACH) g_runtime.shutdown(); return TRUE; }
