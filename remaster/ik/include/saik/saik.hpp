// saik.hpp - GTA SA Remaster IK core (header-only, C++17, no dependencies).
//
// Engine-agnostic math for the post-blend IK layer:
//   * Vec3 / Quat helpers (Z-up world, like GTA SA / RenderWare)
//   * SolveTwoBoneIk: analytic two-bone IK (hip-knee-ankle, shoulder-elbow-wrist)
//   * Spring: exact critically damped smoothing
//   * FootPlacement: pelvis offset + per-foot IK + slope alignment
//   * ToLocal / FromColumns helpers for writing results back into a skeleton
//
// Quaternion convention: (x, y, z, w), Hamilton product,
// (a * b) applied to v == a applied to (b applied to v).
//
// Safe to include after <windows.h> without NOMINMAX: std::min/std::max are
// always called as (std::min)(...) so the min/max macros never expand.
//
// MIT License. Copyright (c) 2026 GTA SA Remaster contributors.
#pragma once

#include <algorithm>
#include <cmath>

namespace saik {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kEpsilon = 1e-6f;
constexpr float kLn2 = 0.69314718056f;

// ---------------------------------------------------------------------------
// Scalars
// ---------------------------------------------------------------------------
// NaN-safe: NaN maps to 0.
inline float Saturate(float v) { return v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f; }

inline float SmoothStep(float edge0, float edge1, float x) {
    if (edge1 <= edge0) return x < edge0 ? 0.0f : 1.0f;
    const float t = Saturate((x - edge0) / (edge1 - edge0));
    return t * t * (3.0f - 2.0f * t);
}

inline float DegToRad(float degrees) { return degrees * (kPi / 180.0f); }

// ---------------------------------------------------------------------------
// Vec3
// ---------------------------------------------------------------------------
struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    constexpr Vec3() = default;
    constexpr Vec3(float xv, float yv, float zv) : x(xv), y(yv), z(zv) {}
};

inline Vec3 operator+(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator-(const Vec3& a) { return {-a.x, -a.y, -a.z}; }
inline Vec3 operator*(const Vec3& a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec3 operator*(float s, const Vec3& a) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec3& operator+=(Vec3& a, const Vec3& b) {
    a = a + b;
    return a;
}

inline float Dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 Cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float Length(const Vec3& a) { return std::sqrt(Dot(a, a)); }
inline Vec3 Lerp(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }
inline bool IsFinite(const Vec3& a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }

// Unit vector of a, or `fallback` for zero, tiny or non-finite input.
inline Vec3 NormalizeOr(const Vec3& a, const Vec3& fallback) {
    const float len = Length(a);
    if (!IsFinite(a) || !std::isfinite(len) || !(len > kEpsilon)) return IsFinite(fallback) ? fallback : Vec3{};
    return a * (1.0f / len);
}

// Component of v perpendicular to the unit vector n.
inline Vec3 RejectFrom(const Vec3& v, const Vec3& n) { return v - n * Dot(v, n); }

// Some unit vector perpendicular to the unit vector n.
inline Vec3 AnyPerpendicular(const Vec3& n) {
    const Vec3 helper = std::fabs(n.x) < 0.9f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f};
    return NormalizeOr(Cross(n, helper), Vec3{0.0f, 0.0f, 1.0f});
}

// ---------------------------------------------------------------------------
// Quat
// ---------------------------------------------------------------------------
struct Quat {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;

    constexpr Quat() = default;
    constexpr Quat(float xv, float yv, float zv, float wv) : x(xv), y(yv), z(zv), w(wv) {}
    static constexpr Quat Identity() { return Quat(0.0f, 0.0f, 0.0f, 1.0f); }
};

inline Quat operator*(const Quat& a, const Quat& b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
            a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
            a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}

inline Quat Conjugate(const Quat& q) { return {-q.x, -q.y, -q.z, q.w}; }
inline float Dot(const Quat& a, const Quat& b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
inline bool IsFinite(const Quat& q) {
    return std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z) && std::isfinite(q.w);
}

// Unit quaternion of q, identity for zero, tiny or non-finite input.
inline Quat Normalize(const Quat& q) {
    const float len = std::sqrt(Dot(q, q));
    if (!IsFinite(q) || !std::isfinite(len) || !(len > kEpsilon)) return Quat::Identity();
    const float inv = 1.0f / len;
    return {q.x * inv, q.y * inv, q.z * inv, q.w * inv};
}

// Rotates v by the unit quaternion q.
inline Vec3 Rotate(const Quat& q, const Vec3& v) {
    const Vec3 u{q.x, q.y, q.z};
    const Vec3 t = 2.0f * Cross(u, v);
    return v + q.w * t + Cross(u, t);
}

inline Quat FromAxisAngle(const Vec3& unitAxis, float angle) {
    const float half = 0.5f * angle;
    const float s = std::sin(half);
    return {unitAxis.x * s, unitAxis.y * s, unitAxis.z * s, std::cos(half)};
}

// Shortest-arc rotation taking direction `from` onto direction `to`.
// Axis-angle form with atan2: accurate for tiny and near-180-degree angles.
inline Quat FromTo(const Vec3& from, const Vec3& to) {
    const Vec3 a = NormalizeOr(from, Vec3{0.0f, 0.0f, 1.0f});
    const Vec3 b = NormalizeOr(to, Vec3{0.0f, 0.0f, 1.0f});
    const Vec3 c = Cross(a, b);
    const float s = Length(c);
    const float d = Dot(a, b);
    if (!(s > 1e-7f)) {
        if (d > 0.0f) return Quat::Identity();  // parallel
        const Vec3 axis = AnyPerpendicular(a);  // anti-parallel: any perpendicular axis
        return {axis.x, axis.y, axis.z, 0.0f};
    }
    // Keep the axis exactly perpendicular to `a` (matters near 180 degrees).
    const Vec3 axis = NormalizeOr(RejectFrom(c * (1.0f / s), a), AnyPerpendicular(a));
    return FromAxisAngle(axis, std::atan2(s, d));
}

// Rotation angle in [0, pi]. Numerically stable for tiny angles.
inline float AngleOf(const Quat& q) {
    const float vlen = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z);
    return 2.0f * std::atan2(vlen, std::fabs(q.w));
}

// Limits the rotation angle of q to maxAngle (radians), keeping its axis.
inline Quat ClampAngle(const Quat& q, float maxAngle) {
    Quat n = Normalize(q);
    if (n.w < 0.0f) n = Quat{-n.x, -n.y, -n.z, -n.w};
    if (AngleOf(n) <= maxAngle) return n;
    const Vec3 axis = NormalizeOr(Vec3{n.x, n.y, n.z}, Vec3{0.0f, 0.0f, 1.0f});
    return FromAxisAngle(axis, (std::max)(maxAngle, 0.0f));
}

// Normalized lerp along the shortest path, t clamped to [0, 1].
inline Quat Nlerp(const Quat& a, const Quat& b, float t) {
    t = Saturate(t);
    const float sign = Dot(a, b) < 0.0f ? -1.0f : 1.0f;
    return Normalize(Quat{a.x + (b.x * sign - a.x) * t,
                          a.y + (b.y * sign - a.y) * t,
                          a.z + (b.z * sign - a.z) * t,
                          a.w + (b.w * sign - a.w) * t});
}

// Fades a rotation toward identity: weight 0 = identity, 1 = q.
inline Quat Weighted(const Quat& q, float weight) { return Nlerp(Quat::Identity(), q, weight); }

// Rotation from the columns of a 3x3 rotation matrix, i.e. the images of the
// local X, Y and Z axes. For a RenderWare RwMatrix pass (right, up, at).
inline Quat FromColumns(const Vec3& c0, const Vec3& c1, const Vec3& c2) {
    const float m00 = c0.x, m10 = c0.y, m20 = c0.z;
    const float m01 = c1.x, m11 = c1.y, m21 = c1.z;
    const float m02 = c2.x, m12 = c2.y, m22 = c2.z;
    const float trace = m00 + m11 + m22;
    Quat q;
    if (trace > 0.0f) {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        q = Quat{(m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, 0.25f * s};
    } else if (m00 > m11 && m00 > m22) {
        const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
        q = Quat{0.25f * s, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s};
    } else if (m11 > m22) {
        const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
        q = Quat{(m01 + m10) / s, 0.25f * s, (m12 + m21) / s, (m02 - m20) / s};
    } else {
        const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
        q = Quat{(m02 + m20) / s, (m12 + m21) / s, 0.25f * s, (m10 - m01) / s};
    }
    return Normalize(q);
}

// Columns (images of local X, Y, Z) of the rotation q.
inline void ToColumns(const Quat& q, Vec3& c0, Vec3& c1, Vec3& c2) {
    c0 = Rotate(q, Vec3{1.0f, 0.0f, 0.0f});
    c1 = Rotate(q, Vec3{0.0f, 1.0f, 0.0f});
    c2 = Rotate(q, Vec3{0.0f, 0.0f, 1.0f});
}

// ---------------------------------------------------------------------------
// Critically damped spring, exact integration (stable for any dt).
// halflife: seconds for the remaining distance to the goal to roughly halve.
// ---------------------------------------------------------------------------
struct Spring {
    float value = 0.0f;
    float velocity = 0.0f;

    void Reset(float v = 0.0f) {
        value = v;
        velocity = 0.0f;
    }

    float Update(float goal, float halflife, float dt) {
        if (!std::isfinite(value) || !std::isfinite(velocity)) Reset(std::isfinite(goal) ? goal : 0.0f);
        if (!std::isfinite(goal) || !std::isfinite(dt) || !(dt > 0.0f)) return value;
        if (!std::isfinite(halflife) || !(halflife > kEpsilon)) {
            value = goal;
            velocity = 0.0f;
            return value;
        }
        const float y = 2.0f * kLn2 / halflife;  // (4 ln2 / halflife) / 2
        const float ydt = y * dt;
        if (!std::isfinite(ydt) || ydt > 80.0f) {  // exp(-80) ~ 1e-35: converged
            value = goal;
            velocity = 0.0f;
            return value;
        }
        const float c0 = value - goal;
        const float c1 = velocity + c0 * y;
        const float eydt = std::exp(-ydt);
        value = eydt * (c0 + c1 * dt) + goal;
        velocity = eydt * (velocity - c1 * y * dt);
        return value;
    }
};

// ---------------------------------------------------------------------------
// Two-bone IK
// ---------------------------------------------------------------------------
struct TwoBoneIkInput {
    Vec3 root;    // first joint, e.g. hip (thigh)
    Vec3 mid;     // second joint, e.g. knee (calf)
    Vec3 end;     // end joint, e.g. ankle (foot)
    Vec3 target;  // desired end position
    Vec3 pole;    // optional bend hint (e.g. ped forward for knees); zero = none
    float poleWeight = 0.0f;      // 0 = keep the animated bend plane, 1 = follow pole
    float maxExtension = 0.999f;  // fraction of full chain length reachable
    float softness = 0.02f;       // soft-reach band as a fraction of full chain length (0 = hard clamp).
                                  // Targets beyond max(animated reach, maxExtension - softness) are
                                  // approached smoothly (C1), which prevents knee pops near full extension.
};

struct TwoBoneIkResult {
    Quat rootDelta;  // world delta: new root world rotation = rootDelta * old
    Quat midDelta;   // world delta: new mid world rotation  = midDelta * rootDelta * old
    Vec3 mid;        // solved mid joint position
    Vec3 end;        // solved end joint position
    bool reached = false;  // end == target (target was inside the reachable range)
};

// Analytic two-bone IK. Bone lengths are preserved exactly; the bend plane of
// the animated pose is kept unless the chain is (nearly) straight or
// poleWeight > 0, in which case the pole hint decides where the joint points.
// Rejected input (non-finite, overflowing or degenerate) returns identity
// deltas and echoes mid/end unchanged: always apply the deltas, not positions.
inline TwoBoneIkResult SolveTwoBoneIk(const TwoBoneIkInput& in) {
    TwoBoneIkResult out;
    out.mid = in.mid;
    out.end = in.end;
    if (!IsFinite(in.root) || !IsFinite(in.mid) || !IsFinite(in.end) || !IsFinite(in.target)) return out;

    // Finite inputs can still overflow in differences/lengths at extreme magnitudes.
    const Vec3 rootToMid = in.mid - in.root;
    const Vec3 midToEnd = in.end - in.mid;
    const Vec3 rootToEnd = in.end - in.root;
    const Vec3 toTarget = in.target - in.root;
    if (!IsFinite(rootToMid) || !IsFinite(midToEnd) || !IsFinite(rootToEnd) || !IsFinite(toTarget)) return out;
    const float upperLen = Length(rootToMid);
    const float lowerLen = Length(midToEnd);
    const float targetDist = Length(toTarget);
    if (!std::isfinite(upperLen) || !std::isfinite(lowerLen) || !std::isfinite(targetDist)) return out;
    if (!(upperLen > kEpsilon) || !(lowerLen > kEpsilon)) return out;  // degenerate chain
    if (!std::isfinite(upperLen + lowerLen)) return out;

    const Vec3 animatedDir = NormalizeOr(rootToEnd, NormalizeOr(rootToMid, Vec3{0.0f, 0.0f, -1.0f}));
    const Vec3 dir = NormalizeOr(toTarget, animatedDir);

    const float fullLen = upperLen + lowerLen;
    const float maxExtension = std::isfinite(in.maxExtension) ? std::clamp(in.maxExtension, 0.5f, 1.0f) : 0.999f;
    const float softness = std::isfinite(in.softness) ? std::clamp(in.softness, 0.0f, 0.25f) : 0.0f;
    const float minReach = (std::max)(std::fabs(upperLen - lowerLen) * 1.0001f + 1e-4f, 1e-4f);
    const float maxReach = (std::max)(fullLen * maxExtension, minReach);

    // Soft reach: identity up to max(animated reach, soft start), then an
    // exponential approach to maxReach that is continuous with slope 1.
    const float animatedReach = Length(rootToEnd);
    const float softStart =
        std::clamp((std::max)(fullLen * (maxExtension - softness), animatedReach), minReach, maxReach);
    const float band = maxReach - softStart;
    float dist = targetDist;
    if (dist > softStart) {
        dist = band > 1e-6f ? softStart + band * (1.0f - std::exp(-(targetDist - softStart) / band)) : softStart;
    }
    dist = std::clamp(dist, minReach, maxReach);
    out.reached = std::fabs(dist - targetDist) <= 1e-5f;

    // Bend direction: the knee direction of the animated pose (mid relative to the
    // animated root->end line), re-orthogonalized against the new direction.
    // The pole hint takes over when the animated chain is (nearly) straight or
    // when poleWeight asks for it.
    const Vec3 animatedBend = RejectFrom(rootToMid, animatedDir);
    const float bendAmount = Length(animatedBend) / upperLen;  // 0 = straight chain
    Vec3 bendDir = bendAmount > 1e-3f ? NormalizeOr(RejectFrom(animatedBend, dir), Vec3{}) : Vec3{};
    const Vec3 poleBend = IsFinite(in.pole) ? NormalizeOr(RejectFrom(in.pole, dir), Vec3{}) : Vec3{};
    if (Dot(poleBend, poleBend) > 0.25f) {
        const float autoWeight = 1.0f - SmoothStep(0.005f, 0.03f, bendAmount);
        const float w = (std::max)(Saturate(in.poleWeight), autoWeight);
        bendDir = NormalizeOr(Lerp(bendDir, poleBend, w), poleBend);
    }
    // Guarantee a unit vector exactly perpendicular to dir (bone lengths depend on it).
    bendDir = NormalizeOr(RejectFrom(bendDir, dir), AnyPerpendicular(dir));

    // Law of cosines: angle at the root between dir and root->mid.
    const float cosA = std::clamp(
        (upperLen * upperLen + dist * dist - lowerLen * lowerLen) / (2.0f * upperLen * dist), -1.0f, 1.0f);
    const float sinA = std::sqrt((std::max)(0.0f, 1.0f - cosA * cosA));

    const Vec3 newMid = in.root + dir * (upperLen * cosA) + bendDir * (upperLen * sinA);
    const Vec3 newEnd = in.root + dir * dist;

    if (!IsFinite(newMid) || !IsFinite(newEnd)) {
        out.reached = false;
        return out;
    }

    const Quat rootDelta = FromTo(rootToMid, newMid - in.root);
    const Vec3 endAfterRoot = in.root + Rotate(rootDelta, rootToEnd);
    const Quat midDelta = FromTo(endAfterRoot - newMid, newEnd - newMid);
    if (!IsFinite(rootDelta) || !IsFinite(midDelta)) {
        out.reached = false;
        return out;
    }
    out.rootDelta = rootDelta;
    out.midDelta = midDelta;
    out.mid = newMid;
    out.end = newEnd;
    return out;
}

// ---------------------------------------------------------------------------
// Foot placement
// ---------------------------------------------------------------------------
struct FootPlacementSettings {
    float maxStepUp = 0.45f;       // max upward ankle correction (m)
    float maxStepDown = 0.45f;     // max downward ankle correction (m)
    float maxPelvisDrop = 0.40f;   // max pelvis lowering (m)
    float maxPelvisRaise = 0.05f;  // max pelvis raising (m)
    float maxFootTilt = 35.0f * (kPi / 180.0f);  // max sole alignment to slopes (rad)
    float ankleHeight = 0.09f;     // ankle joint height above the sole on flat ground (m); calibrate per skeleton
    float swingLiftStart = 0.04f;  // foot lift (m) where slope alignment starts fading out
    float swingLiftEnd = 0.20f;    // foot lift (m) where slope alignment is fully off
    float footHalflife = 0.05f;    // smoothing of per-foot offsets (s)
    float pelvisHalflife = 0.08f;  // smoothing of the pelvis offset (s)
    float tiltHalflife = 0.06f;    // smoothing of sole alignment (s)
    float maxExtension = 0.999f;   // forwarded to SolveTwoBoneIk
    float reachSoftness = 0.02f;   // forwarded to SolveTwoBoneIk::softness
    float minGroundCos = 0.2f;     // ignore slope alignment for normals steeper than ~78 deg or facing down
};

// Replaces invalid settings (NaN, inf, negative limits) with the defaults so a
// broken config file can never produce NaN poses or inverted std::clamp bounds.
inline FootPlacementSettings SanitizeSettings(const FootPlacementSettings& s) {
    const FootPlacementSettings d{};
    const auto nonNegative = [](float v, float fallback) { return std::isfinite(v) && v >= 0.0f ? v : fallback; };
    const auto finite = [](float v, float fallback) { return std::isfinite(v) ? v : fallback; };
    FootPlacementSettings o;
    o.maxStepUp = nonNegative(s.maxStepUp, d.maxStepUp);
    o.maxStepDown = nonNegative(s.maxStepDown, d.maxStepDown);
    o.maxPelvisDrop = nonNegative(s.maxPelvisDrop, d.maxPelvisDrop);
    o.maxPelvisRaise = nonNegative(s.maxPelvisRaise, d.maxPelvisRaise);
    o.maxFootTilt = (std::min)(nonNegative(s.maxFootTilt, d.maxFootTilt), kPi);
    o.ankleHeight = nonNegative(s.ankleHeight, d.ankleHeight);
    o.swingLiftStart = finite(s.swingLiftStart, d.swingLiftStart);
    o.swingLiftEnd = finite(s.swingLiftEnd, d.swingLiftEnd);
    o.footHalflife = nonNegative(s.footHalflife, d.footHalflife);
    o.pelvisHalflife = nonNegative(s.pelvisHalflife, d.pelvisHalflife);
    o.tiltHalflife = nonNegative(s.tiltHalflife, d.tiltHalflife);
    o.maxExtension = finite(s.maxExtension, d.maxExtension);
    o.reachSoftness = finite(s.reachSoftness, d.reachSoftness);
    o.minGroundCos = std::clamp(finite(s.minGroundCos, d.minGroundCos), -1.0f, 1.0f);
    return o;
}

struct LegInput {
    Vec3 hip;    // thigh joint position (animated pose)
    Vec3 knee;   // calf joint position
    Vec3 ankle;  // foot joint position
    bool groundHit = false;  // a ground ray under this foot hit something
    Vec3 groundPoint;        // hit position
    Vec3 groundNormal{0.0f, 0.0f, 1.0f};  // hit normal
};

struct FootPlacementInput {
    LegInput left;
    LegInput right;
    float animGroundHeight = 0.0f;  // height (along up) of the flat ground the animation assumes
    Vec3 up{0.0f, 0.0f, 1.0f};      // world up; Z in GTA SA
    Vec3 kneeForward;               // preferred knee direction (ped forward); zero = none
    float weight = 1.0f;            // master weight: fade to 0 in air / vehicles / ragdoll
    float dt = 1.0f / 60.0f;        // seconds since the previous update
};

struct LegResult {
    TwoBoneIkResult ik;        // hip-knee-ankle solution with the pelvis offset applied
    Quat footDelta;            // world delta for the foot bone: new = footDelta * old
    float ankleOffset = 0.0f;  // smoothed vertical ankle correction (m)
};

struct FootPlacementResult {
    float pelvisOffset = 0.0f;  // smoothed pelvis translation along up (m); apply to the pelvis and everything below it
    LegResult left;
    LegResult right;
};

class FootPlacement {
public:
    explicit FootPlacement(const FootPlacementSettings& settings = FootPlacementSettings{})
        : m_settings(SanitizeSettings(settings)) {}

    const FootPlacementSettings& Settings() const { return m_settings; }
    void SetSettings(const FootPlacementSettings& settings) { m_settings = SanitizeSettings(settings); }

    // Call on spawn, teleport, vehicle exit, ragdoll recovery, etc.
    void Reset() {
        m_pelvis.Reset();
        m_leftOffset.Reset();
        m_rightOffset.Reset();
        m_leftTilt = Quat::Identity();
        m_rightTilt = Quat::Identity();
    }

    FootPlacementResult Update(const FootPlacementInput& in) {
        const Vec3 up = NormalizeOr(in.up, Vec3{0.0f, 0.0f, 1.0f});
        const float weight = std::isfinite(in.weight) ? Saturate(in.weight) : 0.0f;
        const float dt = std::isfinite(in.dt) ? (std::max)(in.dt, 0.0f) : 0.0f;

        const float leftGoal = GroundDelta(in.left, in.animGroundHeight, up) * weight;
        const float rightGoal = GroundDelta(in.right, in.animGroundHeight, up) * weight;
        const float pelvisGoal =
            std::clamp((std::min)(leftGoal, rightGoal), -m_settings.maxPelvisDrop, m_settings.maxPelvisRaise);

        FootPlacementResult out;
        out.pelvisOffset = m_pelvis.Update(pelvisGoal, m_settings.pelvisHalflife, dt);
        const float leftOffset = m_leftOffset.Update(leftGoal, m_settings.footHalflife, dt);
        const float rightOffset = m_rightOffset.Update(rightGoal, m_settings.footHalflife, dt);
        out.left = SolveLeg(in, in.left, up, out.pelvisOffset, leftOffset, weight, dt, m_leftTilt);
        out.right = SolveLeg(in, in.right, up, out.pelvisOffset, rightOffset, weight, dt, m_rightTilt);
        return out;
    }

private:
    float GroundDelta(const LegInput& leg, float animGroundHeight, const Vec3& up) const {
        if (!leg.groundHit || !IsFinite(leg.groundPoint) || !std::isfinite(animGroundHeight)) return 0.0f;
        const float delta = Dot(leg.groundPoint, up) - animGroundHeight;
        return std::clamp(delta, -m_settings.maxStepDown, m_settings.maxStepUp);
    }

    LegResult SolveLeg(const FootPlacementInput& in, const LegInput& leg, const Vec3& up, float pelvisOffset,
                       float ankleOffset, float weight, float dt, Quat& tiltState) const {
        LegResult r;
        r.ankleOffset = ankleOffset;
        const Vec3 pelvisShift = up * pelvisOffset;

        TwoBoneIkInput ik;
        ik.root = leg.hip + pelvisShift;
        ik.mid = leg.knee + pelvisShift;
        ik.end = leg.ankle + pelvisShift;
        ik.target = leg.ankle + up * ankleOffset;
        ik.pole = in.kneeForward;
        ik.poleWeight = 0.0f;
        ik.maxExtension = m_settings.maxExtension;
        ik.softness = m_settings.reachSoftness;
        r.ik = SolveTwoBoneIk(ik);

        // Slope alignment while the foot is planted. The rotation from flat
        // ground (up) to the hit normal is applied ON TOP of the animated foot:
        // the animation's own heel/toe pitch is kept relative to the slope
        // instead of being flattened onto it.
        Quat tiltGoal = Quat::Identity();
        if (leg.groundHit && IsFinite(leg.groundNormal)) {
            const Vec3 normal = NormalizeOr(leg.groundNormal, up);
            const float lift = Dot(leg.ankle, up) - in.animGroundHeight - m_settings.ankleHeight;
            const float stance = std::isfinite(lift)
                                     ? 1.0f - SmoothStep(m_settings.swingLiftStart, m_settings.swingLiftEnd, lift)
                                     : 0.0f;
            if (Dot(normal, up) > m_settings.minGroundCos) {
                tiltGoal = Weighted(ClampAngle(FromTo(up, normal), m_settings.maxFootTilt), stance * weight);
            }
        }
        const float blend =
            m_settings.tiltHalflife > kEpsilon ? 1.0f - std::exp(-kLn2 * dt / m_settings.tiltHalflife) : 1.0f;
        tiltState = Nlerp(tiltState, tiltGoal, blend);
        r.footDelta = tiltState;
        return r;
    }

    FootPlacementSettings m_settings;
    Spring m_pelvis;
    Spring m_leftOffset;
    Spring m_rightOffset;
    Quat m_leftTilt;
    Quat m_rightTilt;
};

// ---------------------------------------------------------------------------
// Writing results back into a skeleton
// ---------------------------------------------------------------------------
struct LegWorldRotations {
    Quat parent;  // world rotation of the thigh's parent bone (pelvis); unchanged by the pelvis offset
    Quat thigh;   // animated world rotations
    Quat calf;
    Quat foot;
};

struct LegLocalRotations {
    Quat thigh;
    Quat calf;
    Quat foot;
};

// New world rotations of a hip-knee-ankle chain after applying a LegResult.
inline LegWorldRotations ApplyToWorld(const LegWorldRotations& pose, const LegResult& leg) {
    LegWorldRotations out;
    out.parent = pose.parent;
    out.thigh = Normalize(leg.ik.rootDelta * pose.thigh);
    out.calf = Normalize(leg.ik.midDelta * leg.ik.rootDelta * pose.calf);
    out.foot = Normalize(leg.footDelta * pose.foot);
    return out;
}

// New LOCAL (parent-relative) rotations after applying a LegResult.
inline LegLocalRotations ToLocal(const LegWorldRotations& pose, const LegResult& leg) {
    const LegWorldRotations world = ApplyToWorld(pose, leg);
    LegLocalRotations out;
    out.thigh = Normalize(Conjugate(Normalize(world.parent)) * world.thigh);
    out.calf = Normalize(Conjugate(world.thigh) * world.calf);
    out.foot = Normalize(Conjugate(world.calf) * world.foot);
    return out;
}

}  // namespace saik
