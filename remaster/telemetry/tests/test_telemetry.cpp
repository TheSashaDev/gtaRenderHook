#include <cassert>
#include <cmath>
#include <vector>
#include "satelem/telemetry.hpp"
int main() {
    constexpr std::uintptr_t frame_call_site = 0x53E981U;
    constexpr std::uintptr_t vanilla_target = 0x53BEE0U;
    const std::int32_t vanilla_rel = static_cast<std::int32_t>(vanilla_target - (frame_call_site + 5U));
    assert(vanilla_rel == static_cast<std::int32_t>(-0x2AA6));
    satelem::SpscRing<4> ring; satelem::FrameSample sample{}; sample.frame_ms = 1.0;
    assert(ring.push(sample)); assert(ring.pop(sample)); assert(sample.frame_ms == 1.0); assert(!ring.pop(sample));
    std::vector<satelem::FrameSample> values;
    for (std::size_t i = 0; i < 1000U; ++i) { satelem::FrameSample x{}; x.frame = i; x.frame_ms = 10.0; values.push_back(x); }
    for (std::size_t i = 500U; i <= 900U; i += 40U) values[i].frame_ms = 30.0;
    const auto stats = satelem::summarize(values, 2.0);
    assert(stats.samples == 1000U); assert(std::fabs(stats.p50_frame_ms - 10.0) < 1e-9); assert(stats.one_percent_low_fps < 34.0 && stats.one_percent_low_fps > 33.0); assert(stats.stutter_count == 11U);
    satelem::TimerRegistry registry; const auto id = registry.register_timer("entities"); assert(id == 0U); assert(registry.find("entities") == id);
    std::array<double, satelem::kMaxTimers> sink{}; { satelem::ScopedTimer timer(registry, sink, id); }
    assert(sink[0] >= 0.0);
    return 0;
}
