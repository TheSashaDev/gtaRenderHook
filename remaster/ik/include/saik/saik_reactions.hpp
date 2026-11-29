// saik_reactions.hpp - environment-aware animation helpers for GTA SA.
// Header-only, C++17, allocation-free in solver/update paths.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "saik/saik.hpp"

namespace saik {

inline bool ReactionFinite(float v) { return std::isfinite(v); }
inline float ReactionSafe(float v, float fallback = 0.0f) { return ReactionFinite(v) ? v : fallback; }

// ---------------------------------------------------------------------------
// Look-at
// ---------------------------------------------------------------------------
struct LookAtSettings {
    float deadZone = DegToRad(3.0f);
    float headLimit = DegToRad(70.0f);
    float neckLimit = DegToRad(45.0f);
    float spineLimit = DegToRad(20.0f);
    float headWeight = 1.0f;
    float neckWeight = 0.65f;
    float spineWeight = 0.25f;
    float halfLife = 0.12f;
    Vec3 aimAxis{0.0f, 1.0f, 0.0f};
};

inline LookAtSettings SanitizeLookAtSettings(const LookAtSettings& in) {
    LookAtSettings d;
    LookAtSettings o;
    const auto positive = [](float v, float fallback) { return std::isfinite(v) && v > 0.0f ? v : fallback; };
    o.deadZone = (std::min)(positive(in.deadZone, d.deadZone), kPi);
    o.headLimit = (std::min)(positive(in.headLimit, d.headLimit), kPi);
    o.neckLimit = (std::min)(positive(in.neckLimit, d.neckLimit), kPi);
    o.spineLimit = (std::min)(positive(in.spineLimit, d.spineLimit), kPi);
    o.headWeight = Saturate(in.headWeight);
    o.neckWeight = Saturate(in.neckWeight);
    o.spineWeight = Saturate(in.spineWeight);
    o.halfLife = positive(in.halfLife, d.halfLife);
    o.aimAxis = NormalizeOr(in.aimAxis, d.aimAxis);
    return o;
}

struct LookAtInput {
    bool targetValid = false;
    Vec3 target{};
    Vec3 spine1Position{};
    Vec3 neckPosition{};
    Vec3 headPosition{};
    Quat spine1Rotation{};
    Quat neckRotation{};
    Quat headRotation{};
    float dt = 1.0f / 60.0f;
};

struct LookAtResult {
    Quat spine1Delta = Quat::Identity();
    Quat neckDelta = Quat::Identity();
    Quat headDelta = Quat::Identity();
    Vec3 filteredTarget{};
    float weight = 0.0f;
    float headAngle = 0.0f;
    float neckAngle = 0.0f;
    float spineAngle = 0.0f;
};

class LookAtSolver {
public:
    explicit LookAtSolver(const LookAtSettings& settings = LookAtSettings{}) : m_settings(SanitizeLookAtSettings(settings)) {}

    void SetSettings(const LookAtSettings& settings) { m_settings = SanitizeLookAtSettings(settings); }
    const LookAtSettings& Settings() const { return m_settings; }
    void Reset() {
        m_targetX.Reset();
        m_targetY.Reset();
        m_targetZ.Reset();
        m_weight.Reset();
        m_started = false;
    }

    LookAtResult Update(const LookAtInput& in) {
        LookAtResult out;
        const float dt = ReactionFinite(in.dt) ? (std::max)(in.dt, 0.0f) : 0.0f;
        const bool valid = in.targetValid && IsFinite(in.target) && IsFinite(in.spine1Position) &&
                           IsFinite(in.neckPosition) && IsFinite(in.headPosition) && IsFinite(in.spine1Rotation) &&
                           IsFinite(in.neckRotation) && IsFinite(in.headRotation);
        if (valid && !m_started) {
            m_targetX.Reset(in.target.x);
            m_targetY.Reset(in.target.y);
            m_targetZ.Reset(in.target.z);
            m_started = true;
        }
        const Vec3 previous = m_started ? Vec3{m_targetX.value, m_targetY.value, m_targetZ.value} : in.target;
        const Vec3 goal = valid ? in.target : previous;
        if (!m_started && IsFinite(goal)) {
            m_targetX.Reset(goal.x);
            m_targetY.Reset(goal.y);
            m_targetZ.Reset(goal.z);
            m_started = true;
        }
        if (m_started) {
            m_targetX.Update(goal.x, m_settings.halfLife, dt);
            m_targetY.Update(goal.y, m_settings.halfLife, dt);
            m_targetZ.Update(goal.z, m_settings.halfLife, dt);
        }
        out.filteredTarget = m_started ? Vec3{m_targetX.value, m_targetY.value, m_targetZ.value} : Vec3{};
        const bool usable = m_started && IsFinite(out.filteredTarget) && IsFinite(in.headPosition) &&
                            IsFinite(in.neckPosition) && IsFinite(in.spine1Position);
        const Vec3 headAim = usable ? NormalizeOr(out.filteredTarget - in.headPosition, Vec3{}) : Vec3{};
        const Vec3 neckAim = usable ? NormalizeOr(out.filteredTarget - in.neckPosition, Vec3{}) : Vec3{};
        const Vec3 spineAim = usable ? NormalizeOr(out.filteredTarget - in.spine1Position, Vec3{}) : Vec3{};
        const bool hasAim = usable && Dot(headAim, headAim) > 0.25f && Dot(neckAim, neckAim) > 0.25f &&
                            Dot(spineAim, spineAim) > 0.25f;
        const Vec3 axis = m_settings.aimAxis;
        const float dead = m_settings.deadZone;
        const float headRaw = hasAim ? AngleOf(FromTo(Rotate(Normalize(in.headRotation), axis), headAim)) : 0.0f;
        const float neckRaw = hasAim ? AngleOf(FromTo(Rotate(Normalize(in.neckRotation), axis), neckAim)) : 0.0f;
        const float spineRaw = hasAim ? AngleOf(FromTo(Rotate(Normalize(in.spine1Rotation), axis), spineAim)) : 0.0f;
        const float angle = (std::max)(headRaw, (std::max)(neckRaw, spineRaw));
        const float goalWeight = hasAim && angle > dead ? 1.0f : 0.0f;
        out.weight = m_weight.Update(goalWeight, m_settings.halfLife, dt);
        if (!std::isfinite(out.weight)) out.weight = 0.0f;
        const auto Solve = [&](const Quat& rotation, const Vec3& direction, float limit, float jointWeight,
                               float& measured) {
            const Quat raw = hasAim ? FromTo(Rotate(Normalize(rotation), axis), direction) : Quat::Identity();
            const Quat limited = ClampAngle(raw, limit);
            measured = AngleOf(limited);
            const float active = out.weight * jointWeight * (angle > dead ? 1.0f : 0.0f);
            return Weighted(limited, active);
        };
        out.headDelta = Solve(in.headRotation, headAim, m_settings.headLimit, m_settings.headWeight, out.headAngle);
        out.neckDelta = Solve(in.neckRotation, neckAim, m_settings.neckLimit, m_settings.neckWeight, out.neckAngle);
        out.spine1Delta = Solve(in.spine1Rotation, spineAim, m_settings.spineLimit, m_settings.spineWeight, out.spineAngle);
        if (!IsFinite(out.spine1Delta) || !IsFinite(out.neckDelta) || !IsFinite(out.headDelta)) {
            out = LookAtResult{};
        }
        return out;
    }

private:
    LookAtSettings m_settings;
    Spring m_targetX;
    Spring m_targetY;
    Spring m_targetZ;
    Spring m_weight;
    bool m_started = false;
};

// ---------------------------------------------------------------------------
// Wall brace
// ---------------------------------------------------------------------------
struct WallHit {
    bool hit = false;
    Vec3 point{};
    Vec3 normal{0.0f, 0.0f, 1.0f};
};

struct HandBraceSettings {
    float enterDistance = 0.60f;
    float leaveDistance = 0.72f;
    float speedLimit = 0.80f;
    float wallUpDotLimit = 0.25f;
    float handOffset = 0.0f;
    float halfLife = 0.10f;
    float maxExtension = 0.999f;
    float softness = 0.02f;
};

inline HandBraceSettings SanitizeHandBraceSettings(const HandBraceSettings& in) {
    HandBraceSettings d;
    HandBraceSettings o;
    const auto positive = [](float v, float fallback) { return std::isfinite(v) && v > 0.0f ? v : fallback; };
    o.enterDistance = positive(in.enterDistance, d.enterDistance);
    o.leaveDistance = (std::max)(positive(in.leaveDistance, d.leaveDistance), o.enterDistance);
    o.speedLimit = positive(in.speedLimit, d.speedLimit);
    o.wallUpDotLimit = Saturate(in.wallUpDotLimit);
    o.handOffset = ReactionFinite(in.handOffset) ? in.handOffset : d.handOffset;
    o.halfLife = positive(in.halfLife, d.halfLife);
    o.maxExtension = std::clamp(ReactionSafe(in.maxExtension, d.maxExtension), 0.5f, 1.0f);
    o.softness = std::clamp(ReactionSafe(in.softness, d.softness), 0.0f, 0.25f);
    return o;
}

struct HandBraceInput {
    bool wallHit = false;
    WallHit wall{};
    Vec3 shoulder{};
    Vec3 elbow{};
    Vec3 wrist{};
    Quat handRotation{};
    Vec3 up{0.0f, 0.0f, 1.0f};
    Vec3 pole{0.0f, 1.0f, 0.0f};
    float speed = 0.0f;
    float dt = 1.0f / 60.0f;
};

struct HandBraceResult {
    bool active = false;
    float weight = 0.0f;
    Vec3 target{};
    Vec3 wallNormal{0.0f, 0.0f, 1.0f};
    Vec3 pole{};
    TwoBoneIkResult ik{};
    Quat handDelta = Quat::Identity();
};

class HandBraceSolver {
public:
    explicit HandBraceSolver(const HandBraceSettings& settings = HandBraceSettings{})
        : m_settings(SanitizeHandBraceSettings(settings)) {}

    void Reset() { m_weight.Reset(); m_active = false; }
    void SetSettings(const HandBraceSettings& settings) { m_settings = SanitizeHandBraceSettings(settings); }
    const HandBraceSettings& Settings() const { return m_settings; }

    HandBraceResult Update(const HandBraceInput& in) {
        HandBraceResult out;
        const float dt = ReactionFinite(in.dt) ? (std::max)(in.dt, 0.0f) : 0.0f;
        const Vec3 up = NormalizeOr(in.up, Vec3{0.0f, 0.0f, 1.0f});
        const bool finiteInput = IsFinite(in.shoulder) && IsFinite(in.elbow) && IsFinite(in.wrist) &&
                                 IsFinite(in.handRotation) && IsFinite(in.wall.point) && IsFinite(in.wall.normal);
        const Vec3 normal = NormalizeOr(in.wall.normal, up);
        const float distance = finiteInput ? Length(in.wall.point - in.wrist) : 1.0e30f;
        const float speed = ReactionFinite(in.speed) ? (std::max)(in.speed, 0.0f) : 1.0e30f;
        const bool wallNormalOk = std::fabs(Dot(normal, up)) <= m_settings.wallUpDotLimit;
        const bool enter = in.wallHit && finiteInput && wallNormalOk && speed <= m_settings.speedLimit &&
                           distance <= m_settings.enterDistance;
        const bool leave = !in.wallHit || !finiteInput || !wallNormalOk || speed > m_settings.speedLimit * 1.25f ||
                           distance > m_settings.leaveDistance;
        if (!m_active && enter) m_active = true;
        if (m_active && leave) m_active = false;
        const float goal = m_active ? 1.0f : 0.0f;
        out.weight = m_weight.Update(goal, m_settings.halfLife, dt);
        out.active = m_active && out.weight > 1.0e-4f;
        out.wallNormal = normal;
        out.pole = in.pole;
        out.target = in.wall.point + normal * m_settings.handOffset;
        if (finiteInput && IsFinite(out.target)) {
            TwoBoneIkInput ikInput;
            ikInput.root = in.shoulder;
            ikInput.mid = in.elbow;
            ikInput.end = in.wrist;
            ikInput.target = out.target;
            ikInput.pole = in.pole;
            ikInput.poleWeight = 1.0f;
            ikInput.maxExtension = m_settings.maxExtension;
            ikInput.softness = m_settings.softness;
            out.ik = SolveTwoBoneIk(ikInput);
            const Vec3 palmDirection = -normal;
            out.handDelta = Weighted(FromTo(Rotate(Normalize(in.handRotation), Vec3{0.0f, 1.0f, 0.0f}), palmDirection), out.weight);
        }
        if (!IsFinite(out.ik.mid) || !IsFinite(out.ik.end) || !IsFinite(out.handDelta)) return HandBraceResult{};
        return out;
    }

private:
    HandBraceSettings m_settings;
    Spring m_weight;
    bool m_active = false;
};

// ---------------------------------------------------------------------------
// Slope lean and stair damping
// ---------------------------------------------------------------------------
struct SlopeLeanSettings {
    float response = 0.65f;
    float maxAngle = DegToRad(18.0f);
    float halfLife = 0.10f;
};

struct SlopeLeanInput {
    Vec3 groundNormal{0.0f, 0.0f, 1.0f};
    Vec3 movementDirection{0.0f, 1.0f, 0.0f};
    Vec3 up{0.0f, 0.0f, 1.0f};
    float dt = 1.0f / 60.0f;
    float weight = 1.0f;
};

struct SlopeLeanResult {
    float signedSlope = 0.0f;
    float angle = 0.0f;
    Quat spineDelta = Quat::Identity();
};

class SlopeLeanSolver {
public:
    explicit SlopeLeanSolver(const SlopeLeanSettings& settings = SlopeLeanSettings{}) : m_settings(settings) {
        if (!std::isfinite(m_settings.response)) m_settings.response = 0.65f;
        // A negative response reverses the intended lean and makes the clamp
        // denominator rely on an accidental floor. Keep the configured gain
        // in a bounded, non-negative range.
        m_settings.response = (std::max)(0.0f, (std::min)(m_settings.response, 4.0f));
        if (!std::isfinite(m_settings.maxAngle) || m_settings.maxAngle < 0.0f) m_settings.maxAngle = DegToRad(18.0f);
        m_settings.maxAngle = (std::min)(m_settings.maxAngle, kPi);
        if (!std::isfinite(m_settings.halfLife) || !(m_settings.halfLife > kEpsilon)) m_settings.halfLife = 0.10f;
    }
    void Reset() { m_angle.Reset(); }
    SlopeLeanResult Update(const SlopeLeanInput& in) {
        SlopeLeanResult out;
        const Vec3 up = NormalizeOr(in.up, Vec3{0.0f, 0.0f, 1.0f});
        const Vec3 move = NormalizeOr(in.movementDirection, Vec3{});
        const Vec3 normal = NormalizeOr(in.groundNormal, up);
        if (Dot(move, move) > 0.25f && IsFinite(normal)) {
            out.signedSlope = std::atan2(-Dot(normal, move), (std::max)(Dot(normal, up), 1.0e-4f));
            out.signedSlope = std::clamp(out.signedSlope, -m_settings.maxAngle / (std::max)(m_settings.response, 0.05f),
                                         m_settings.maxAngle / (std::max)(m_settings.response, 0.05f));
        }
        const float weight = Saturate(in.weight);
        const float goal = std::clamp(out.signedSlope * m_settings.response * weight, -m_settings.maxAngle, m_settings.maxAngle);
        const float dt = ReactionFinite(in.dt) ? (std::max)(in.dt, 0.0f) : 0.0f;
        out.angle = m_angle.Update(goal, m_settings.halfLife, dt);
        const Vec3 axis = NormalizeOr(Cross(move, up), Vec3{1.0f, 0.0f, 0.0f});
        out.spineDelta = FromAxisAngle(axis, -out.angle);
        if (!IsFinite(out.spineDelta)) out = SlopeLeanResult{};
        return out;
    }
private:
    SlopeLeanSettings m_settings;
    Spring m_angle;
};

struct StairDampingSettings {
    float stepThreshold = 0.07f;
    float damping = 0.45f;
    float halfLife = 0.07f;
};

class StairPelvisDamping {
public:
    explicit StairPelvisDamping(const StairDampingSettings& settings = StairDampingSettings{}) : m_settings(settings) {
        if (!std::isfinite(m_settings.stepThreshold) || m_settings.stepThreshold < 0.0f) m_settings.stepThreshold = 0.07f;
        m_settings.damping = std::clamp(ReactionSafe(m_settings.damping, 0.45f), 0.0f, 1.0f);
        if (!std::isfinite(m_settings.halfLife) || !(m_settings.halfLife > kEpsilon)) m_settings.halfLife = 0.07f;
    }
    void Reset() { m_output.Reset(); }
    float Update(const FootPlacementResult& placement, float dt) {
        const float left = ReactionSafe(placement.left.ankleOffset);
        const float right = ReactionSafe(placement.right.ankleOffset);
        const float stagger = std::fabs(left - right);
        const float stair = SmoothStep(m_settings.stepThreshold, m_settings.stepThreshold * 2.5f, stagger);
        const float goal = ReactionSafe(placement.pelvisOffset) * (1.0f - m_settings.damping * stair);
        return m_output.Update(goal, m_settings.halfLife, ReactionFinite(dt) ? (std::max)(dt, 0.0f) : 0.0f);
    }
private:
    StairDampingSettings m_settings;
    Spring m_output;
};

// ---------------------------------------------------------------------------
// Collision flinch
// ---------------------------------------------------------------------------
struct FlinchSettings {
    float velocityThreshold = 1.25f;
    float anglePerVelocity = DegToRad(8.0f);
    float maxAngle = DegToRad(22.0f);
    float halfLife = 0.10f;
};

struct FlinchEvent {
    Vec3 deltaVelocity{};
    bool hit = false;
    void* source = nullptr;
};

struct FlinchResult {
    bool triggered = false;
    float amplitude = 0.0f;
    Vec3 axis{1.0f, 0.0f, 0.0f};
    Quat spineDelta = Quat::Identity();
    Quat headDelta = Quat::Identity();
};

using RagdollHook = void (*)(void*, const FlinchEvent&);

class CollisionFlinch {
public:
    explicit CollisionFlinch(const FlinchSettings& settings = FlinchSettings{}) : m_settings(settings) {
        if (!std::isfinite(m_settings.velocityThreshold) || m_settings.velocityThreshold < 0.0f) m_settings.velocityThreshold = 1.25f;
        if (!std::isfinite(m_settings.anglePerVelocity) || m_settings.anglePerVelocity < 0.0f) m_settings.anglePerVelocity = DegToRad(8.0f);
        if (!std::isfinite(m_settings.maxAngle) || m_settings.maxAngle < 0.0f) m_settings.maxAngle = DegToRad(22.0f);
        m_settings.maxAngle = (std::min)(m_settings.maxAngle, kPi);
        if (!std::isfinite(m_settings.halfLife) || !(m_settings.halfLife > kEpsilon)) m_settings.halfLife = 0.10f;
    }
    void SetHook(RagdollHook hook, void* user) { m_hook = hook; m_user = user; }
    void Reset() { m_impulse.Reset(); m_axis = Vec3{1.0f, 0.0f, 0.0f}; }
    bool Trigger(const FlinchEvent& event) {
        const float speed = IsFinite(event.deltaVelocity) ? Length(event.deltaVelocity) : 0.0f;
        if (!event.hit && !(speed >= m_settings.velocityThreshold)) return false;
        const Vec3 direction = NormalizeOr(event.deltaVelocity, Vec3{0.0f, 1.0f, 0.0f});
        m_axis = NormalizeOr(Cross(Vec3{0.0f, 0.0f, 1.0f}, direction), Vec3{1.0f, 0.0f, 0.0f});
        const float amount = event.hit && !(speed >= m_settings.velocityThreshold) ? m_settings.maxAngle * 0.5f
                                                                                       : speed * m_settings.anglePerVelocity;
        m_impulse.value = std::clamp(amount, 0.0f, m_settings.maxAngle);
        m_impulse.velocity = 0.0f;
        if (m_hook != nullptr) m_hook(m_user, event);
        return true;
    }
    FlinchResult Update(const FlinchEvent* event, float dt) {
        FlinchResult out;
        if (event != nullptr) out.triggered = Trigger(*event);
        out.amplitude = m_impulse.Update(0.0f, m_settings.halfLife, ReactionFinite(dt) ? (std::max)(dt, 0.0f) : 0.0f);
        out.axis = NormalizeOr(m_axis, Vec3{1.0f, 0.0f, 0.0f});
        out.spineDelta = FromAxisAngle(out.axis, out.amplitude);
        out.headDelta = FromAxisAngle(out.axis, out.amplitude * 0.55f);
        if (!IsFinite(out.spineDelta) || !IsFinite(out.headDelta)) return FlinchResult{};
        return out;
    }
private:
    FlinchSettings m_settings;
    Spring m_impulse;
    Vec3 m_axis{1.0f, 0.0f, 0.0f};
    RagdollHook m_hook = nullptr;
    void* m_user = nullptr;
};

// ---------------------------------------------------------------------------
// Weather and surfaces
// ---------------------------------------------------------------------------
enum class ReactionSurface : std::uint8_t { Unknown = 0, Dry = 1, Wet = 2, Mud = 3, Sand = 4 };
enum ReactionTag : std::uint32_t { TagNone = 0u, TagWet = 1u, TagMud = 2u, TagSand = 4u };

struct GaitParameters {
    float strideScale = 1.0f;
    float caution = 0.0f;
    float massScale = 1.0f;
    float armHunch = 0.0f;
    std::uint32_t tags = TagNone;
    ReactionSurface leftSurface = ReactionSurface::Unknown;
    ReactionSurface rightSurface = ReactionSurface::Unknown;
};

inline bool IsSandSurface(std::uint8_t id) {
    return (id >= 28u && id <= 33u) || (id >= 74u && id <= 79u);
}
inline bool IsMudSurface(std::uint8_t id) { return id == 24u || id == 25u || id == 110u; }
inline bool IsWetSurface(std::uint8_t id) { return id == 36u || id == 39u || id == 100u || id == 155u; }
inline ReactionSurface ClassifySurface(std::uint8_t id) {
    if (IsSandSurface(id)) return ReactionSurface::Sand;
    if (IsMudSurface(id)) return ReactionSurface::Mud;
    if (IsWetSurface(id)) return ReactionSurface::Wet;
    return ReactionSurface::Dry;
}

struct WeatherSurfaceInput {
    float rain = 0.0f;
    float wetRoads = 0.0f;
    std::uint8_t leftSurface = 0u;
    std::uint8_t rightSurface = 0u;
};

inline GaitParameters MapWeatherSurface(const WeatherSurfaceInput& in) {
    GaitParameters out;
    const float rain = Saturate(in.rain);
    const float wetRoads = Saturate(in.wetRoads);
    out.leftSurface = ClassifySurface(in.leftSurface);
    out.rightSurface = ClassifySurface(in.rightSurface);
    const bool rainWet = rain > 0.05f || wetRoads > 0.05f;
    const bool wet = rainWet || out.leftSurface == ReactionSurface::Wet || out.rightSurface == ReactionSurface::Wet;
    const bool mud = out.leftSurface == ReactionSurface::Mud || out.rightSurface == ReactionSurface::Mud;
    const bool sand = out.leftSurface == ReactionSurface::Sand || out.rightSurface == ReactionSurface::Sand;
    if (wet) {
        out.strideScale *= 1.0f - 0.15f * (std::max)(rain, wetRoads);
        out.caution = (std::max)(out.caution, 0.45f);
        out.armHunch = 0.12f * (std::max)(rain, wetRoads);
        out.tags |= TagWet;
    }
    if (mud) {
        out.strideScale *= 0.82f;
        out.caution = (std::max)(out.caution, 0.65f);
        out.massScale = (std::max)(out.massScale, 1.18f);
        out.tags |= TagMud;
    }
    if (sand) {
        out.strideScale *= 0.88f;
        out.caution = (std::max)(out.caution, 0.55f);
        out.massScale = (std::max)(out.massScale, 1.12f);
        out.tags |= TagSand;
    }
    if (!std::isfinite(out.strideScale) || !std::isfinite(out.caution) || !std::isfinite(out.massScale) ||
        !std::isfinite(out.armHunch)) return GaitParameters{};
    return out;
}

}  // namespace saik
