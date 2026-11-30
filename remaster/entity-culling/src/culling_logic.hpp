#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace entity_culling {

struct Vec3 { float x; float y; float z; };

inline bool Finite(const Vec3& v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
inline float Dot(const Vec3& a, const Vec3& b) noexcept { return a.x*b.x + a.y*b.y + a.z*b.z; }
inline Vec3 Sub(const Vec3& a, const Vec3& b) noexcept { return {a.x-b.x, a.y-b.y, a.z-b.z}; }

struct Camera {
    Vec3 position{0.0F, 0.0F, 0.0F};
    Vec3 forward{0.0F, 1.0F, 0.0F};
    Vec3 right{1.0F, 0.0F, 0.0F};
    Vec3 up{0.0F, 0.0F, 1.0F};
    float nearClip = 0.1F;
    float farClip = 300.0F;
    float half_horizontal_fov = 0.78539816339F;
    float half_vertical_fov = 0.52359877559F;
    bool frustum_known = false;
    std::array<Vec3, 4> frustum_normals{};
    std::array<float, 4> frustum_offsets{};
};

struct Snapshot {
    std::uint64_t id = 0;
    std::uint32_t generation = 0;
    Vec3 position{};
    float radius = 0.0F;
    bool is_ped = false;
    bool is_vehicle = false;
    bool in_world = false;
    bool player = false;
    bool player_vehicle = false;
    bool mission = false;
    bool script_owned = false;
    bool cutscene_actor = false;
    bool occupant = false;
    bool camera_target = false;
    bool first_person_vehicle = false;
    bool physics_active = false;
    bool recently_damaged = false;
    bool gameplay_visible = false;
    bool attached = false;
    bool transition = false;
    bool unsupported = false;
    // Bone/weapon/attached render state can be consumed after PreRender.
    bool render_side_effects = false;
    bool engine_frustum_visible = true;
    // PreRender can enqueue a ped shadow whose footprint reaches the view even
    // when the ped origin is outside a plane. Keep this conservative margin.
    bool shadow_candidate = false;
    bool engine_frustum_known = false;
    bool occlusion_candidate = false;
    bool occluded = false;
};

struct Settings {
    bool enabled = true;
    bool occlusion_enabled = false;
    float minimum_radius = 15.0F;
    std::uint32_t hidden_frames = 3;
    std::uint32_t ray_budget = 8;
    std::uint32_t max_cache_age = 12;
    float shadow_distance = 15.0F;
};

struct Counters {
    std::uint32_t candidates = 0;
    std::uint32_t frustum_rejects = 0;
    std::uint32_t helper_rejects = 0;
    std::uint32_t rays = 0;
    std::uint32_t visible = 0;
    std::uint32_t occluded = 0;
    std::uint32_t unknown = 0;
    std::uint32_t applied_culled = 0;
    std::uint32_t safety_visible = 0;
};

enum class Result : std::uint8_t { Visible, CullingCandidate, Culled };

inline bool ValidSnapshot(const Snapshot& s) noexcept {
    return s.id != 0 && s.generation != 0 && Finite(s.position) && std::isfinite(s.radius) && s.radius >= 0.0F;
}

inline bool SafetyForcesVisible(const Snapshot& s) noexcept {
    return !ValidSnapshot(s) || !s.in_world || (!s.is_ped && !s.is_vehicle) || s.player || s.player_vehicle ||
           s.mission || s.script_owned || s.cutscene_actor || s.occupant || s.camera_target ||
           s.first_person_vehicle || s.physics_active || s.recently_damaged || s.gameplay_visible ||
           s.render_side_effects || s.attached || s.transition || s.unsupported;
}

// Conservative sphere frustum: an invalid camera or snapshot is visible/fail-open.
inline bool SphereInsideFrustum(const Snapshot& s, const Camera& c) noexcept {
    if (!ValidSnapshot(s) || !Finite(c.position) || !Finite(c.forward) || !Finite(c.right) || !Finite(c.up) ||
        !std::isfinite(c.nearClip) || !std::isfinite(c.farClip) || !std::isfinite(c.half_horizontal_fov) ||
        !std::isfinite(c.half_vertical_fov) || c.nearClip < 0.0F || c.farClip <= c.nearClip ||
        c.half_horizontal_fov <= 0.0F || c.half_vertical_fov <= 0.0F) return true;
    const Vec3 d = Sub(s.position, c.position);
    if (c.frustum_known) {
        for (std::size_t i = 0; i < c.frustum_normals.size(); ++i) {
            if (!Finite(c.frustum_normals[i]) || !std::isfinite(c.frustum_offsets[i])) return true;
            if (Dot(s.position, c.frustum_normals[i]) > c.frustum_offsets[i] + s.radius) return false;
        }
        return true;
    }
    const float depth = Dot(d, c.forward);
    const float margin = s.radius;
    if (depth + margin < c.nearClip || depth - margin > c.farClip) return false;
    const float side = (std::max)(depth, c.nearClip) * std::tan(c.half_horizontal_fov) + margin;
    const float vertical = (std::max)(depth, c.nearClip) * std::tan(c.half_vertical_fov) + margin;
    return std::fabs(Dot(d, c.right)) <= side && std::fabs(Dot(d, c.up)) <= vertical;
}

class Engine {
public:
    static constexpr std::size_t kMaxEntries = 1024;
    struct Entry {
        std::uint64_t id = 0;
        std::uint32_t generation = 0;
        std::uint32_t hidden = 0;
        std::uint32_t visible = 0;
        std::uint32_t last_frame = 0;
        bool culled = false;
    };

    explicit Engine(Settings settings = {}) noexcept : settings_(settings) {}
    void SetSettings(Settings settings) noexcept { settings_ = settings; }
    const Settings& GetSettings() const noexcept { return settings_; }
    const Counters& GetCounters() const noexcept { return counters_; }
    void ResetCounters() noexcept { counters_ = {}; }

    // Select ray work fairly before individual render hooks run. The cursor moves
    // across the candidate list, so a low budget cannot starve later entities.
    void BeginFrame(const Snapshot* snapshots, std::size_t count, std::uint32_t frame) noexcept {
        ray_count_ = 0;
        if (!settings_.occlusion_enabled || settings_.ray_budget == 0 || snapshots == nullptr || count == 0) return;
        std::size_t chosen = 0;
        const std::size_t start = cursor_ % count;
        for (std::size_t step = 0; step < count && chosen < settings_.ray_budget; ++step) {
            const std::size_t i = (start + step) % count;
            const Snapshot& s = snapshots[i];
            if (s.occlusion_candidate && ValidSnapshot(s) && !SafetyForcesVisible(s)) {
                ray_indices_[chosen++] = i;
            }
        }
        ray_count_ = chosen;
        counters_.rays += static_cast<std::uint32_t>(chosen);
        cursor_ = (start + (count == 0 ? 0 : (std::min)(count, static_cast<std::size_t>(settings_.ray_budget)))) % count;
        (void)frame;
    }

    bool RaySelected(std::uint64_t id, std::uint32_t generation, const Snapshot* snapshots, std::size_t count) const noexcept {
        if (snapshots == nullptr) return false;
        for (std::size_t n = 0; n < ray_count_; ++n) {
            const std::size_t i = ray_indices_[n];
            if (i < count && snapshots[i].id == id && snapshots[i].generation == generation) return true;
        }
        return false;
    }

    Result Evaluate(const Snapshot& s, const Camera& c, std::uint32_t frame) noexcept {
        ++counters_.candidates;
        if (!settings_.enabled || SafetyForcesVisible(s) || WithinMinimumRadius(s, c)) { ++counters_.safety_visible; Reset(s); return Result::Visible; }
        Entry* state = Find(s);
        // CPed::PreRenderAfterTest stores dummy/real shadows before the draw.
        // A shadow can remain visible when the ped sphere misses a side plane.
        if (s.shadow_candidate && std::isfinite(settings_.shadow_distance) && settings_.shadow_distance > 0.0F) {
            const Vec3 delta = Sub(s.position, c.position);
            const float distance2 = Dot(delta, delta);
            const float margin2 = settings_.shadow_distance * settings_.shadow_distance;
            if (std::isfinite(distance2) && std::isfinite(margin2) && distance2 <= margin2) {
                ++counters_.safety_visible;
                Reset(s);
                return Result::Visible;
            }
        }
        if (state->last_frame != 0U && frame > state->last_frame && frame - state->last_frame > settings_.max_cache_age) {
            state->hidden = 0; state->visible = 0; state->culled = false;
            ++counters_.unknown;
            return Result::Visible;
        }
        if (!SphereInsideFrustum(s, c)) {
            ++counters_.frustum_rejects;
            if (!s.engine_frustum_known || s.engine_frustum_visible) return Result::Visible;
            return ApplyHidden(s, frame, true);
        }
        if (!s.engine_frustum_known || !s.engine_frustum_visible) {
            ++counters_.helper_rejects;
            return Result::Visible;
        }
        if (s.occlusion_candidate && settings_.occlusion_enabled) {
            if (s.occluded) { ++counters_.occluded; return ApplyHidden(s, frame, false); }
            ResetVisible(s, frame);
            ++counters_.visible;
            return Result::Visible;
        }
        ResetVisible(s, frame);
        ++counters_.unknown;
        return Result::Visible;
    }

private:
    Entry* Find(const Snapshot& s) noexcept {
        for (auto& e : entries_) if (e.id == s.id && e.generation == s.generation) return &e;
        Entry* slot = &entries_[entry_cursor_++ % entries_.size()];
        *slot = Entry{s.id, s.generation, 0, 0, 0, false};
        return slot;
    }
    void Reset(const Snapshot& s) noexcept { Entry* e = Find(s); e->hidden = e->visible = 0; e->culled = false; }
    void ResetVisible(const Snapshot& s, std::uint32_t frame) noexcept {
        Entry* e = Find(s); e->visible = (std::min)(e->visible + 1U, settings_.hidden_frames); e->hidden = 0; e->culled = false; e->last_frame = frame;
    }
    bool WithinMinimumRadius(const Snapshot& s, const Camera& c) const noexcept {
        if (!ValidSnapshot(s) || !Finite(c.position) || !std::isfinite(settings_.minimum_radius) || settings_.minimum_radius < 0.0F) return true;
        const Vec3 d = Sub(s.position, c.position);
        const float distance2 = Dot(d, d);
        const float radius2 = settings_.minimum_radius * settings_.minimum_radius;
        return !std::isfinite(distance2) || !std::isfinite(radius2) || distance2 <= radius2;
    }
    Result ApplyHidden(const Snapshot& s, std::uint32_t frame, bool frustum) noexcept {
        Entry* e = Find(s); e->last_frame = frame; e->hidden = (std::min)(e->hidden + 1U, settings_.hidden_frames);
        e->visible = 0;
        if (e->hidden >= (std::max)(1U, settings_.hidden_frames)) { e->culled = true; ++counters_.applied_culled; return Result::Culled; }
        (void)frustum; ++counters_.unknown; return Result::CullingCandidate;
    }
    Settings settings_{};
    Counters counters_{};
    std::array<Entry, kMaxEntries> entries_{};
    std::array<std::size_t, kMaxEntries> ray_indices_{};
    std::size_t entry_cursor_ = 0;
    std::size_t cursor_ = 0;
    std::size_t ray_count_ = 0;
};

} // namespace entity_culling
