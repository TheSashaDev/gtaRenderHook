// Engine-independent adapter between saik and a skinned world-space skeleton.
// This file is MIT-compatible glue; it contains no game or Rockstar data.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "saik/saik.hpp"

namespace ik_pipeline {

using Vec3 = saik::Vec3;

struct Mat34 {
    Vec3 right{1.0f, 0.0f, 0.0f};
    Vec3 up{0.0f, 1.0f, 0.0f};
    Vec3 at{0.0f, 0.0f, 1.0f};
    Vec3 pos{};
};

inline bool Finite(const Mat34& m) {
    return saik::IsFinite(m.right) && saik::IsFinite(m.up) && saik::IsFinite(m.at) && saik::IsFinite(m.pos);
}

inline Vec3 TransformVector(const Mat34& m, const Vec3& v) {
    return m.right * v.x + m.up * v.y + m.at * v.z;
}

inline Vec3 TransformPoint(const Mat34& m, const Vec3& v) { return TransformVector(m, v) + m.pos; }

inline Mat34 MakeMatrix(const saik::Quat& q, const Vec3& p) {
    Mat34 out;
    saik::ToColumns(saik::Normalize(q), out.right, out.up, out.at);
    out.pos = p;
    return out;
}

struct GroundHit {
    bool hit = false;
    Vec3 point{};
    Vec3 normal{0.0f, 0.0f, 1.0f};
    std::uint8_t surfaceB = 0U;
};

inline bool Finite(const GroundHit& h) {
    return !h.hit || (saik::IsFinite(h.point) && saik::IsFinite(h.normal));
}

struct Ray {
    Vec3 origin{};
    Vec3 direction{0.0f, 0.0f, -1.0f};
    float length = 0.0f;
    bool enabled = false;
};

struct RayPlan {
    Ray left;
    Ray right;
    bool shouldTrace = false;
    bool culled = false;
};

struct PipelineSettings {
    saik::FootPlacementSettings foot{};
    float maxDistance = 65.0f;
    float rayRateHz = 30.0f;
    float rayStart = 0.45f;
    float rayLength = 1.50f;
    float cacheStaleSeconds = 10.0f;
};

inline PipelineSettings SanitizeSettings(const PipelineSettings& in) {
    PipelineSettings out{};
    out.foot = saik::SanitizeSettings(in.foot);
    const auto nonNegative = [](float v, float fallback) { return std::isfinite(v) && v >= 0.0f ? v : fallback; };
    out.maxDistance = nonNegative(in.maxDistance, out.maxDistance);
    out.rayRateHz = nonNegative(in.rayRateHz, out.rayRateHz);
    out.rayStart = nonNegative(in.rayStart, out.rayStart);
    out.rayLength = nonNegative(in.rayLength, out.rayLength);
    out.cacheStaleSeconds = nonNegative(in.cacheStaleSeconds, out.cacheStaleSeconds);
    return out;
}

// The adapter uses named roles rather than an array index: eBoneTag values are
// hierarchy IDs, not guaranteed matrix-array indices.
struct Skeleton {
    Mat34* root = nullptr;
    Mat34* leftThigh = nullptr;
    Mat34* leftCalf = nullptr;
    Mat34* leftFoot = nullptr;
    Mat34* leftToe = nullptr;
    Mat34* rightThigh = nullptr;
    Mat34* rightCalf = nullptr;
    Mat34* rightFoot = nullptr;
    Mat34* rightToe = nullptr;
    Mat34* const* nonRootBones = nullptr;
    std::size_t nonRootCount = 0;
};

inline bool Complete(const Skeleton& s) {
    return s.root != nullptr && s.leftThigh != nullptr && s.leftCalf != nullptr && s.leftFoot != nullptr &&
           s.leftToe != nullptr && s.rightThigh != nullptr && s.rightCalf != nullptr && s.rightFoot != nullptr &&
           s.rightToe != nullptr;
}

inline bool Finite(const Skeleton& s) {
    if (!(Complete(s) && Finite(*s.root) && Finite(*s.leftThigh) && Finite(*s.leftCalf) && Finite(*s.leftFoot) &&
          Finite(*s.leftToe) && Finite(*s.rightThigh) && Finite(*s.rightCalf) && Finite(*s.rightFoot) &&
          Finite(*s.rightToe))) return false;
    for (std::size_t i = 0; i < s.nonRootCount; ++i) {
        if (s.nonRootBones == nullptr || s.nonRootBones[i] == nullptr || !Finite(*s.nonRootBones[i])) return false;
    }
    return true;
}

struct PedState {
    void* key = nullptr;
    float now = 0.0f;
    float dt = 1.0f / 60.0f;
    float distance = 0.0f;
    float animGroundHeight = 0.0f;
    Vec3 up{0.0f, 0.0f, 1.0f};
    Vec3 forward{0.0f, 1.0f, 0.0f};
    float weight = 1.0f;
};

inline bool Finite(const PedState& s) {
    return std::isfinite(s.now) && std::isfinite(s.dt) && std::isfinite(s.distance) &&
           std::isfinite(s.animGroundHeight) && saik::IsFinite(s.up) && saik::IsFinite(s.forward) &&
           std::isfinite(s.weight);
}

struct CacheEntry {
    // Fixed storage is intentional: this adapter runs from the animation hook.
    // No map node or solver allocation is permitted after DLL initialization.
    void* key = nullptr;
    void* identity = nullptr;
    saik::FootPlacement solver{saik::FootPlacementSettings{}};
    GroundHit left{};
    GroundHit right{};
    bool hasHits = false;
    float lastTrace = -1.0e30f;
    float lastSeen = -1.0e30f;
};

class StateCache {
public:
    explicit StateCache(const PipelineSettings& settings = PipelineSettings{}) : m_settings(SanitizeSettings(settings)) {}

    void SetSettings(const PipelineSettings& settings) { m_settings = SanitizeSettings(settings); }
    const PipelineSettings& Settings() const { return m_settings; }

    void Cleanup(float now) {
        if (!std::isfinite(now)) return;
        for (CacheEntry& entry : m_entries) {
            if (entry.key != nullptr && (m_settings.cacheStaleSeconds == 0.0f ||
                now - entry.lastSeen > m_settings.cacheStaleSeconds)) entry = CacheEntry{};
        }
    }

    RayPlan Plan(void* key, const Mat34& leftFoot, const Mat34& rightFoot, const Vec3& up, float distance, float now,
                 void* identity = nullptr) {
        RayPlan out;
        if (key == nullptr || !Finite(leftFoot) || !Finite(rightFoot) || !saik::IsFinite(up) ||
            !std::isfinite(distance) || !std::isfinite(now)) return out;
        CacheEntry* entry = FindOrCreate(key, identity, now);
        if (entry == nullptr) return out;
        entry->lastSeen = now;
        out.culled = distance > m_settings.maxDistance;
        if (out.culled) return out;
        const float rate = m_settings.rayRateHz > saik::kEpsilon ? m_settings.rayRateHz : 1.0f;
        const bool due = now - entry->lastTrace >= 1.0f / rate;
        out.shouldTrace = due;
        if (due) entry->lastTrace = now;
        const Vec3 unitUp = saik::NormalizeOr(up, Vec3{0.0f, 0.0f, 1.0f});
        const Vec3 down = -unitUp;
        out.left = Ray{leftFoot.pos + unitUp * m_settings.rayStart, down, m_settings.rayLength, due};
        out.right = Ray{rightFoot.pos + unitUp * m_settings.rayStart, down, m_settings.rayLength, due};
        return out;
    }

    void StoreHits(void* key, const GroundHit& left, const GroundHit& right, float now) {
        if (key == nullptr || !Finite(left) || !Finite(right) || !std::isfinite(now)) return;
        CacheEntry* entry = Find(key);
        if (entry == nullptr) return;
        entry->left = left; entry->right = right; entry->hasHits = true; entry->lastSeen = now;
    }

    bool CachedHits(void* key, GroundHit& left, GroundHit& right) const {
        const CacheEntry* entry = Find(key);
        if (entry == nullptr) return false;
        left = entry->left; right = entry->right;
        return entry->hasHits && Finite(left) && Finite(right);
    }

    CacheEntry* Find(void* key) {
        if (key == nullptr) return nullptr;
        for (CacheEntry& entry : m_entries) if (entry.key == key) return &entry;
        return nullptr;
    }
    const CacheEntry* Find(void* key) const {
        if (key == nullptr) return nullptr;
        for (const CacheEntry& entry : m_entries) if (entry.key == key) return &entry;
        return nullptr;
    }
    void Erase(void* key) { if (CacheEntry* entry = Find(key)) *entry = CacheEntry{}; }
    std::size_t Size() const { std::size_t count = 0U; for (const CacheEntry& entry : m_entries) if (entry.key != nullptr) ++count; return count; }

private:
    static constexpr std::size_t kMaxEntries = 256U;
    PipelineSettings m_settings;
    std::array<CacheEntry, kMaxEntries> m_entries{};

    CacheEntry* FindOrCreate(void* key, void* identity, float now) {
        if (CacheEntry* existing = Find(key)) {
            if (identity != nullptr && existing->identity != nullptr && existing->identity != identity) {
                *existing = CacheEntry{}; existing->key = key; existing->identity = identity; existing->lastSeen = now;
            }
            if (identity != nullptr) existing->identity = identity;
            return existing;
        }
        CacheEntry* free = nullptr;
        CacheEntry* oldest = &m_entries[0];
        for (CacheEntry& entry : m_entries) {
            if (entry.key == nullptr) { free = &entry; break; }
            if (entry.lastSeen < oldest->lastSeen) oldest = &entry;
        }
        CacheEntry* selected = free != nullptr ? free : oldest;
        *selected = CacheEntry{}; selected->key = key; selected->identity = identity; selected->lastSeen = now;
        return selected;
    }
};

struct Result {
    bool applied = false;
    float pelvisOffset = 0.0f;
    saik::FootPlacementResult placement{};
};

inline void Translate(Mat34& m, const Vec3& delta) {
    m.pos += delta;
}

inline void ApplyLeg(const Mat34& oldThigh, const Mat34& oldCalf, const Mat34& oldFoot, const Mat34& oldToe,
                     Mat34& thigh, Mat34& calf, Mat34& foot, Mat34& toe, const saik::LegResult& leg,
                     const Vec3& pelvisShift) {
    const saik::Quat oldThighQ = saik::FromColumns(oldThigh.right, oldThigh.up, oldThigh.at);
    const saik::Quat oldCalfQ = saik::FromColumns(oldCalf.right, oldCalf.up, oldCalf.at);
    const saik::Quat oldFootQ = saik::FromColumns(oldFoot.right, oldFoot.up, oldFoot.at);
    const saik::Quat newThighQ = saik::Normalize(leg.ik.rootDelta * oldThighQ);
    const saik::Quat newCalfQ = saik::Normalize(leg.ik.midDelta * leg.ik.rootDelta * oldCalfQ);
    const saik::Quat newFootQ = saik::Normalize(leg.footDelta * oldFootQ);
    const saik::Quat toeLocal = saik::Normalize(saik::Conjugate(oldFootQ) * saik::FromColumns(oldToe.right, oldToe.up, oldToe.at));
    thigh = MakeMatrix(newThighQ, oldThigh.pos + pelvisShift);
    calf = MakeMatrix(newCalfQ, leg.ik.mid + Vec3{});
    foot = MakeMatrix(newFootQ, leg.ik.end + Vec3{});
    toe = MakeMatrix(newFootQ * toeLocal, foot.pos + saik::Rotate(newFootQ * saik::Conjugate(oldFootQ), oldToe.pos - oldFoot.pos));
    (void)oldCalf;
}

// Applies a post-animation world-space pass. All input matrices must be present
// and finite; otherwise the function leaves the skeleton byte-for-byte intact.
inline Result Apply(Skeleton& s, const GroundHit& leftHit, const GroundHit& rightHit, const PedState& state,
                    StateCache& cache) {
    Result out;
    if (!Finite(s) || !Finite(leftHit) || !Finite(rightHit) || !Finite(state) || state.key == nullptr) return out;
    const PipelineSettings settings = cache.Settings();
    if (state.distance > settings.maxDistance || !(state.weight > 0.0f)) return out;
    CacheEntry* entry = cache.Find(state.key);
    if (entry == nullptr) return out;
    const Vec3 up = saik::NormalizeOr(state.up, Vec3{0.0f, 0.0f, 1.0f});
    const Vec3 forward = saik::NormalizeOr(state.forward, Vec3{0.0f, 1.0f, 0.0f});
    saik::FootPlacementInput in;
    in.left.hip = s.leftThigh->pos;
    in.left.knee = s.leftCalf->pos;
    in.left.ankle = s.leftFoot->pos;
    in.left.groundHit = leftHit.hit;
    in.left.groundPoint = leftHit.point;
    in.left.groundNormal = leftHit.normal;
    in.right.hip = s.rightThigh->pos;
    in.right.knee = s.rightCalf->pos;
    in.right.ankle = s.rightFoot->pos;
    in.right.groundHit = rightHit.hit;
    in.right.groundPoint = rightHit.point;
    in.right.groundNormal = rightHit.normal;
    in.animGroundHeight = state.animGroundHeight;
    in.up = up;
    in.kneeForward = forward;
    in.weight = std::isfinite(state.weight) ? saik::Saturate(state.weight) : 0.0f;
    in.dt = std::isfinite(state.dt) ? (std::max)(state.dt, 0.0f) : 0.0f;
    const saik::FootPlacementResult placement = entry->solver.Update(in);
    if (!std::isfinite(placement.pelvisOffset) || !saik::IsFinite(placement.left.ik.mid) ||
        !saik::IsFinite(placement.left.ik.end) || !saik::IsFinite(placement.right.ik.mid) ||
        !saik::IsFinite(placement.right.ik.end)) return out;
    const Mat34 oldLeftThigh = *s.leftThigh;
    const Mat34 oldLeftCalf = *s.leftCalf;
    const Mat34 oldLeftFoot = *s.leftFoot;
    const Mat34 oldLeftToe = *s.leftToe;
    const Mat34 oldRightThigh = *s.rightThigh;
    const Mat34 oldRightCalf = *s.rightCalf;
    const Mat34 oldRightFoot = *s.rightFoot;
    const Mat34 oldRightToe = *s.rightToe;
    const Vec3 shift = up * placement.pelvisOffset;
    ApplyLeg(oldLeftThigh, oldLeftCalf, oldLeftFoot, oldLeftToe, *s.leftThigh, *s.leftCalf, *s.leftFoot,
             *s.leftToe, placement.left, shift);
    ApplyLeg(oldRightThigh, oldRightCalf, oldRightFoot, oldRightToe, *s.rightThigh, *s.rightCalf, *s.rightFoot,
             *s.rightToe, placement.right, shift);
    // The solver has already included shift in the leg joint locations. Apply
    // the same translation to every additional non-root matrix, without
    // assuming a matrix-array index is a bone ID and without translating a leg twice.
    for (std::size_t i = 0; i < s.nonRootCount; ++i) {
        Mat34* const bone = s.nonRootBones[i];
        if (bone != s.leftThigh && bone != s.leftCalf && bone != s.leftFoot && bone != s.leftToe &&
            bone != s.rightThigh && bone != s.rightCalf && bone != s.rightFoot && bone != s.rightToe) {
            Translate(*bone, shift);
        }
    }
    out.applied = true;
    out.pelvisOffset = placement.pelvisOffset;
    out.placement = placement;
    return out;
}

}  // namespace ik_pipeline
