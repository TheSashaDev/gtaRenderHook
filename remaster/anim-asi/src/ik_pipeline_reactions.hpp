// Drop-in reaction pass for the reviewed ik_pipeline.hpp.
// Include ik_pipeline.hpp first, then this file. It only adds declarations and
// inline functions; no game ABI or allocator is required.
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "ik_pipeline.hpp"
#include "saik/saik_reactions.hpp"

namespace ik_pipeline {

struct ReactionBones {
    Mat34* spine1 = nullptr; // eBoneTag::BONE_SPINE1 (3)
    Mat34* neck = nullptr;   // eBoneTag::BONE_NECK (4)
    Mat34* head = nullptr;   // eBoneTag::BONE_HEAD (5)
    Mat34* leftShoulder = nullptr;
    Mat34* leftElbow = nullptr;
    Mat34* leftHand = nullptr;
    Mat34* rightShoulder = nullptr;
    Mat34* rightElbow = nullptr;
    Mat34* rightHand = nullptr;
    // Optional pelvis write-back target. It is last to preserve source
    // compatibility with the original nine-pointer aggregate initializer.
    Mat34* pelvis = nullptr;
};

inline bool Finite(const ReactionBones& b) {
    const Mat34* all[] = {b.spine1, b.neck, b.head, b.leftShoulder, b.leftElbow, b.leftHand,
                          b.rightShoulder, b.rightElbow, b.rightHand};
    for (const Mat34* m : all) if (m != nullptr && !Finite(*m)) return false;
    return true;
}

struct ReactionRayPlan {
    Ray left;
    Ray right;
    bool shouldTrace = false;
};

struct ReactionRayCache {
    saik::WallHit left{};
    saik::WallHit right{};
    bool hasHits = false;
    float lastTrace = -1.0e30f;
};

struct ReactionRayBudget {
    std::uint64_t frame = 0U;
    std::uint32_t used = 0U;
    std::uint32_t limit = 8U;
    void Begin(std::uint64_t frameNumber, std::uint32_t newLimit) noexcept {
        if (frame != frameNumber) { frame = frameNumber; used = 0U; }
        limit = newLimit;
    }
    bool Reserve() noexcept {
        if (used >= limit) return false;
        ++used;
        return true;
    }
};

struct HealthFlinchState {
    void* key = nullptr;
    void* identity = nullptr;
    float previousHealth = 0.0f;
    float lastEvent = -1.0e30f;
    bool initialized = false;
};

struct HealthFlinchPoll {
    bool triggered = false;
    saik::FlinchEvent event{};
};

inline HealthFlinchPoll PollHealthFlinch(HealthFlinchState& state, void* key, void* identity,
                                         float health, float now, float threshold = 0.01f,
                                         float debounce = 0.10f, Vec3 direction = Vec3{},
                                         void* source = nullptr) noexcept {
    HealthFlinchPoll out;
    if (key == nullptr || !std::isfinite(health) || !std::isfinite(now)) return out;
    if (state.key != key || state.identity != identity || !state.initialized || health > state.previousHealth + 0.01f) {
        state = HealthFlinchState{key, identity, health, -1.0e30f, true};
        return out;
    }
    const float loss = state.previousHealth - health;
    state.previousHealth = health;
    if (!std::isfinite(loss) || !(loss > threshold) || now - state.lastEvent < debounce) return out;
    state.lastEvent = now;
    out.triggered = true;
    // No verified direction vector is required: source is retained for future
    // diagnostics, while the neutral impulse keeps the flinch deterministic.
    out.event = saik::FlinchEvent{saik::IsFinite(direction) ? direction : Vec3{}, true, source};
    return out;
}

// One horizontal ray per side, at most 30 Hz. The existing foot rays remain
// the source for slope and surface data; no extra vertical rays are needed.
inline ReactionRayPlan PlanReactionWallRays(const Mat34& leftHand, const Mat34& rightHand, const Vec3& up,
                                            const Vec3& side, float now, ReactionRayCache& cache,
                                            float rateHz = 30.0f, float length = 0.80f) {
    ReactionRayPlan out;
    if (!Finite(leftHand) || !Finite(rightHand) || !saik::IsFinite(up) || !saik::IsFinite(side) || !std::isfinite(now)) return out;
    const Vec3 unitUp = saik::NormalizeOr(up, Vec3{0, 0, 1});
    const Vec3 unitSide = saik::NormalizeOr(side, Vec3{1, 0, 0});
    const float hz = std::isfinite(rateHz) && rateHz > saik::kEpsilon ? rateHz : 30.0f;
    const float rayLength = std::isfinite(length) && length > 0.0f ? length : 0.80f;
    out.shouldTrace = now - cache.lastTrace >= 1.0f / hz;
    if (out.shouldTrace) cache.lastTrace = now;
    out.left = Ray{leftHand.pos + unitUp * 0.03f, -unitSide, rayLength, out.shouldTrace};
    out.right = Ray{rightHand.pos + unitUp * 0.03f, unitSide, rayLength, out.shouldTrace};
    return out;
}

inline void StoreReactionWallHits(ReactionRayCache& cache, const saik::WallHit& left, const saik::WallHit& right) {
    if (!saik::IsFinite(left.point) || !saik::IsFinite(left.normal) || !saik::IsFinite(right.point) ||
        !saik::IsFinite(right.normal)) return;
    cache.left = left;
    cache.right = right;
    cache.hasHits = true;
}

inline bool CachedReactionWallHits(const ReactionRayCache& cache, saik::WallHit& left, saik::WallHit& right) {
    if (!cache.hasHits || !saik::IsFinite(cache.left.point) || !saik::IsFinite(cache.left.normal) ||
        !saik::IsFinite(cache.right.point) || !saik::IsFinite(cache.right.normal)) return false;
    left = cache.left;
    right = cache.right;
    return true;
}

struct ReactionTargetCandidate {
    enum class Kind : std::uint8_t { OtherPed, Player, Vehicle };
    Kind kind = Kind::OtherPed;
    Vec3 position{};
    Vec3 velocity{};
    bool valid = false;
};

struct ReactionTargetSelection {
    bool valid = false;
    Vec3 position{};
    ReactionTargetCandidate::Kind kind = ReactionTargetCandidate::Kind::OtherPed;
};

// The adapter supplies candidates from its ped/vehicle pools. Peds and the
// player are always eligible; vehicles are eligible only while approaching at
// speed. Selection itself is engine-agnostic and allocation-free.
inline ReactionTargetSelection ChooseReactionTarget(const Vec3& selfPosition, const Vec3& selfVelocity,
                                                    const ReactionTargetCandidate* candidates, std::size_t count,
                                                    float vehicleApproachSpeed = 4.0f) {
    ReactionTargetSelection out;
    if (!saik::IsFinite(selfPosition) || !saik::IsFinite(selfVelocity) || candidates == nullptr) return out;
    float bestDistance2 = 1.0e30f;
    for (std::size_t i = 0; i < count; ++i) {
        const ReactionTargetCandidate& candidate = candidates[i];
        if (!candidate.valid || !saik::IsFinite(candidate.position) || !saik::IsFinite(candidate.velocity)) continue;
        const Vec3 toSelf = selfPosition - candidate.position;
        const float distance2 = saik::Dot(toSelf, toSelf);
        if (!std::isfinite(distance2) || !(distance2 > 1.0e-8f)) continue;
        bool eligible = candidate.kind != ReactionTargetCandidate::Kind::Vehicle;
        if (!eligible) {
            const Vec3 direction = saik::NormalizeOr(toSelf, Vec3{});
            const float approach = saik::Dot(candidate.velocity - selfVelocity, direction);
            eligible = std::isfinite(approach) && approach >= vehicleApproachSpeed;
        }
        if (eligible && distance2 < bestDistance2) {
            bestDistance2 = distance2;
            out.valid = true;
            out.position = candidate.position;
            out.kind = candidate.kind;
        }
    }
    return out;
}

struct ReactionOptions {
    bool lookAt = true;
    bool wallBrace = true;
    bool slopeLean = true;
    bool stairDamping = true;
    bool flinch = true;
    bool gait = true;
    float lookAtStrength = 1.0f;
    float wallBraceStrength = 1.0f;
    float slopeLeanStrength = 1.0f;
    float stairDampingStrength = 1.0f;
    float flinchStrength = 1.0f;
    float gaitStrength = 1.0f;
};

inline ReactionOptions SanitizeReactionOptions(const ReactionOptions& in) {
    ReactionOptions out = in;
    const auto strength = [](float value) {
        return std::isfinite(value) ? saik::Saturate(value) : 0.0f;
    };
    out.lookAtStrength = strength(in.lookAtStrength);
    out.wallBraceStrength = strength(in.wallBraceStrength);
    out.slopeLeanStrength = strength(in.slopeLeanStrength);
    out.stairDampingStrength = strength(in.stairDampingStrength);
    out.flinchStrength = strength(in.flinchStrength);
    out.gaitStrength = strength(in.gaitStrength);
    return out;
}

struct ReactionInput {
    bool targetValid = false;
    Vec3 target{};
    Vec3 up{0, 0, 1};
    Vec3 forward{0, 1, 0};
    Vec3 velocity{};
    Vec3 slopeNormal{0, 0, 1};
    float dt = 1.0f / 60.0f;
    float weight = 1.0f;
    saik::WallHit leftWall{};
    saik::WallHit rightWall{};
    saik::FlinchEvent flinch{};
    bool flinchEvent = false;
    saik::WeatherSurfaceInput weather{};
    saik::FootPlacementResult footPlacement{};
    bool footPlacementValid = false;
    ReactionOptions options{};
};

struct ReactionState {
    saik::LookAtSolver look;
    saik::HandBraceSolver leftBrace;
    saik::HandBraceSolver rightBrace;
    saik::SlopeLeanSolver lean;
    saik::StairPelvisDamping stairs;
    saik::CollisionFlinch flinch;
    ReactionRayCache wallRays;
};

struct ReactionResult {
    bool applied = false;
    bool bracedLeft = false;
    bool bracedRight = false;
    saik::LookAtResult look{};
    saik::HandBraceResult leftBrace{};
    saik::HandBraceResult rightBrace{};
    saik::SlopeLeanResult lean{};
    saik::FlinchResult flinch{};
    saik::GaitParameters gait{};
    // World-space translation requested by StairPelvisDamping. The adapter
    // applies it to the pelvis/leg chain in its existing foot pass.
    float pelvisOffset = 0.0f;
};

inline void RotateWorld(Mat34& matrix, const saik::Quat& delta) {
    const saik::Quat old = saik::FromColumns(matrix.right, matrix.up, matrix.at);
    const saik::Quat next = saik::Normalize(delta * old);
    matrix = MakeMatrix(next, matrix.pos);
}

inline saik::Quat MatrixRotation(const Mat34& matrix) {
    return saik::FromColumns(matrix.right, matrix.up, matrix.at);
}

// HAnim matrices are world/model-space when the reviewed adapter accepts them.
// A spine world rotation must carry positions and orientations of descendants
// before their own local reaction deltas are applied.
inline void PropagateWorld(Mat34& child, const Vec3& pivot, const saik::Quat& delta) {
    if (!Finite(child) || !saik::IsFinite(pivot) || !saik::IsFinite(delta)) return;
    child.pos = pivot + saik::Rotate(saik::Normalize(delta), child.pos - pivot);
    const saik::Quat rotation = saik::Normalize(delta) * MatrixRotation(child);
    child = MakeMatrix(rotation, child.pos);
}

inline void ApplyArmWorld(const Mat34& oldShoulder, const Mat34& oldElbow, const Mat34& oldHand,
                          Mat34& shoulder, Mat34& elbow, Mat34& hand, const saik::HandBraceResult& brace,
                          float amount) {
    const Vec3 target = saik::Lerp(oldHand.pos, brace.target, saik::Saturate(amount));
    saik::TwoBoneIkInput input;
    input.root = oldShoulder.pos;
    input.mid = oldElbow.pos;
    input.end = oldHand.pos;
    input.target = target;
    input.pole = brace.pole;
    input.poleWeight = 1.0f;
    const saik::TwoBoneIkResult solved = saik::SolveTwoBoneIk(input);
    if (!saik::IsFinite(solved.mid) || !saik::IsFinite(solved.end)) return;
    shoulder = MakeMatrix(solved.rootDelta * MatrixRotation(oldShoulder), oldShoulder.pos);
    elbow = MakeMatrix(solved.midDelta * solved.rootDelta * MatrixRotation(oldElbow), solved.mid);
    hand = MakeMatrix(brace.handDelta * MatrixRotation(oldHand), solved.end);
}

// Call after ik_pipeline::Apply (foot IK first). World matrices are read before
// this function and written after all deltas are composed.
inline ReactionResult ApplyReactions(ReactionBones& bones, ReactionState& state, const ReactionInput& in) {
    ReactionResult out;
    const ReactionOptions options = SanitizeReactionOptions(in.options);
    if (!options.lookAt && !options.wallBrace && !options.slopeLean && !options.stairDamping && !options.flinch && !options.gait) return out;
    if (!Finite(bones) || !saik::IsFinite(in.up) || !saik::IsFinite(in.forward) || !saik::IsFinite(in.velocity)) return out;
    const Vec3 up = saik::NormalizeOr(in.up, Vec3{0, 0, 1});
    const Vec3 forward = saik::NormalizeOr(in.forward, Vec3{0, 1, 0});
    const float dt = std::isfinite(in.dt) ? (std::max)(in.dt, 0.0f) : 0.0f;
    const float weight = saik::Saturate(in.weight);
    if (bones.spine1 != nullptr && bones.neck != nullptr && bones.head != nullptr) {
        saik::LookAtInput lookInput;
        lookInput.targetValid = in.targetValid && options.lookAt;
        lookInput.target = in.target;
        lookInput.spine1Position = bones.spine1->pos;
        lookInput.neckPosition = bones.neck->pos;
        lookInput.headPosition = bones.head->pos;
        lookInput.spine1Rotation = MatrixRotation(*bones.spine1);
        lookInput.neckRotation = MatrixRotation(*bones.neck);
        lookInput.headRotation = MatrixRotation(*bones.head);
        lookInput.dt = dt;
        out.look = state.look.Update(lookInput);
        out.look.spine1Delta = saik::Weighted(out.look.spine1Delta, options.lookAtStrength);
        out.look.neckDelta = saik::Weighted(out.look.neckDelta, options.lookAtStrength);
        out.look.headDelta = saik::Weighted(out.look.headDelta, options.lookAtStrength);
    }
    saik::SlopeLeanInput leanInput;
    leanInput.groundNormal = in.slopeNormal;
    leanInput.movementDirection = forward;
    leanInput.up = up;
    leanInput.dt = dt;
    leanInput.weight = weight * options.slopeLeanStrength;
    if (options.slopeLean) out.lean = state.lean.Update(leanInput);
    else out.lean = saik::SlopeLeanResult{};
    out.lean.spineDelta = saik::Weighted(out.lean.spineDelta, options.slopeLeanStrength);
    if (options.flinch && in.flinchEvent) out.flinch = state.flinch.Update(&in.flinch, dt);
    else if (options.flinch) out.flinch = state.flinch.Update(nullptr, dt);
    else out.flinch = saik::FlinchResult{};
    out.flinch.spineDelta = saik::Weighted(out.flinch.spineDelta, options.flinchStrength);
    out.flinch.headDelta = saik::Weighted(out.flinch.headDelta, options.flinchStrength);
    out.gait = options.gait ? saik::MapWeatherSurface(in.weather) : saik::GaitParameters{};
    if (options.gait && options.gaitStrength < 1.0f) {
        const float gaitAmount = options.gaitStrength;
        out.gait.strideScale = 1.0f + (out.gait.strideScale - 1.0f) * gaitAmount;
        out.gait.caution *= gaitAmount;
        out.gait.massScale = 1.0f + (out.gait.massScale - 1.0f) * gaitAmount;
        out.gait.armHunch *= gaitAmount;
        if (gaitAmount <= 0.0f) out.gait.tags = saik::TagNone;
    }

    const float velocityLength = saik::Length(in.velocity);
    const float armSpeed = std::isfinite(velocityLength) ? velocityLength : 1.0e30f;
    if (bones.leftShoulder != nullptr && bones.leftElbow != nullptr && bones.leftHand != nullptr) {
        saik::HandBraceInput braceInput;
        braceInput.wallHit = options.wallBrace && in.leftWall.hit;
        braceInput.wall = in.leftWall;
        braceInput.shoulder = bones.leftShoulder->pos;
        braceInput.elbow = bones.leftElbow->pos;
        braceInput.wrist = bones.leftHand->pos;
        braceInput.handRotation = MatrixRotation(*bones.leftHand);
        braceInput.up = up;
        braceInput.pole = -saik::NormalizeOr(saik::Cross(up, forward), Vec3{1, 0, 0});
        braceInput.speed = armSpeed;
        braceInput.dt = dt;
        out.leftBrace = state.leftBrace.Update(braceInput);
    }
    if (bones.rightShoulder != nullptr && bones.rightElbow != nullptr && bones.rightHand != nullptr) {
        saik::HandBraceInput braceInput;
        braceInput.wallHit = options.wallBrace && in.rightWall.hit;
        braceInput.wall = in.rightWall;
        braceInput.shoulder = bones.rightShoulder->pos;
        braceInput.elbow = bones.rightElbow->pos;
        braceInput.wrist = bones.rightHand->pos;
        braceInput.handRotation = MatrixRotation(*bones.rightHand);
        braceInput.up = up;
        braceInput.pole = saik::NormalizeOr(saik::Cross(up, forward), Vec3{1, 0, 0});
        braceInput.speed = armSpeed;
        braceInput.dt = dt;
        out.rightBrace = state.rightBrace.Update(braceInput);
    }

    if (in.footPlacementValid) {
        out.pelvisOffset = options.stairDamping ? state.stairs.Update(in.footPlacement, dt) * options.stairDampingStrength : 0.0f;
        if (bones.pelvis != nullptr && std::isfinite(out.pelvisOffset)) {
            const Vec3 shift = up * out.pelvisOffset;
            auto translate = [shift](Mat34* bone) { if (bone != nullptr) bone->pos += shift; };
            translate(bones.pelvis);
            translate(bones.spine1); translate(bones.neck); translate(bones.head);
            translate(bones.leftShoulder); translate(bones.leftElbow); translate(bones.leftHand);
            translate(bones.rightShoulder); translate(bones.rightElbow); translate(bones.rightHand);
        }
    }
    const saik::Quat spineDelta = out.flinch.spineDelta * out.lean.spineDelta * out.look.spine1Delta;
    if (bones.spine1 != nullptr) {
        const Vec3 spinePivot = bones.spine1->pos;
        RotateWorld(*bones.spine1, spineDelta);
        if (bones.neck != nullptr) PropagateWorld(*bones.neck, spinePivot, spineDelta);
        if (bones.head != nullptr) PropagateWorld(*bones.head, spinePivot, spineDelta);
        if (bones.leftShoulder != nullptr) PropagateWorld(*bones.leftShoulder, spinePivot, spineDelta);
        if (bones.leftElbow != nullptr) PropagateWorld(*bones.leftElbow, spinePivot, spineDelta);
        if (bones.leftHand != nullptr) PropagateWorld(*bones.leftHand, spinePivot, spineDelta);
        if (bones.rightShoulder != nullptr) PropagateWorld(*bones.rightShoulder, spinePivot, spineDelta);
        if (bones.rightElbow != nullptr) PropagateWorld(*bones.rightElbow, spinePivot, spineDelta);
        if (bones.rightHand != nullptr) PropagateWorld(*bones.rightHand, spinePivot, spineDelta);
    }
    if (bones.neck != nullptr) RotateWorld(*bones.neck, out.look.neckDelta);
    if (bones.head != nullptr) RotateWorld(*bones.head, out.flinch.headDelta * out.look.headDelta);
    if (options.wallBrace && out.leftBrace.active && options.wallBraceStrength > 0.0f) {
        const Mat34 oldShoulder = *bones.leftShoulder;
        const Mat34 oldElbow = *bones.leftElbow;
        const Mat34 oldHand = *bones.leftHand;
        ApplyArmWorld(oldShoulder, oldElbow, oldHand, *bones.leftShoulder, *bones.leftElbow, *bones.leftHand,
                      out.leftBrace, out.leftBrace.weight * options.wallBraceStrength);
        out.bracedLeft = true;
    }
    if (options.wallBrace && out.rightBrace.active && options.wallBraceStrength > 0.0f) {
        const Mat34 oldShoulder = *bones.rightShoulder;
        const Mat34 oldElbow = *bones.rightElbow;
        const Mat34 oldHand = *bones.rightHand;
        ApplyArmWorld(oldShoulder, oldElbow, oldHand, *bones.rightShoulder, *bones.rightElbow, *bones.rightHand,
                      out.rightBrace, out.rightBrace.weight * options.wallBraceStrength);
        out.bracedRight = true;
    }
    out.applied = true;
    return out;
}

}  // namespace ik_pipeline
