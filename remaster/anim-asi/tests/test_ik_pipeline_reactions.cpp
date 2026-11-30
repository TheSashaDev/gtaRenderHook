#include <cassert>
#include <cmath>
#include <iostream>

#include "ik_pipeline_reactions.hpp"

using ik_pipeline::Mat34;
using ik_pipeline::Vec3;

static Mat34 Bone(const Vec3& p) { return Mat34{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, p}; }
struct Rig {
    Mat34 spine1 = Bone({0, 0, 1.35f});
    Mat34 neck = Bone({0, 0, 1.65f});
    Mat34 head = Bone({0, 0, 1.85f});
    Mat34 ls = Bone({-0.25f, 0, 1.55f});
    Mat34 le = Bone({-0.25f, 0.3f, 1.45f});
    Mat34 lh = Bone({-0.25f, 0.6f, 1.45f});
    Mat34 rs = Bone({0.25f, 0, 1.55f});
    Mat34 re = Bone({0.25f, 0.3f, 1.45f});
    Mat34 rh = Bone({0.25f, 0.6f, 1.45f});
    ik_pipeline::ReactionBones Bones() { return {&spine1, &neck, &head, &ls, &le, &lh, &rs, &re, &rh}; }
};

int main() {
    Rig rig;
    ik_pipeline::ReactionState state;
    ik_pipeline::ReactionInput in;
    in.targetValid = true;
    in.target = {2, 4, 1.8f};
    in.leftWall = {true, {0, 0.45f, 1.45f}, {0, -1, 0}};
    in.velocity = {0.1f, 0, 0};
    in.dt = 0.2f;
    in.footPlacementValid = true;
    in.footPlacement.pelvisOffset = -0.2f;
    in.footPlacement.left.ankleOffset = 0.2f;
    in.footPlacement.right.ankleOffset = -0.2f;
    auto bones = rig.Bones();
    const Vec3 oldShoulder = rig.ls.pos;
    auto result = ik_pipeline::ApplyReactions(bones, state, in);
    assert(result.pelvisOffset < 0.0f);
    // Spine rotation must carry world positions of arm descendants before IK.
    assert(std::fabs(rig.ls.pos.x - oldShoulder.x) > 1.0e-5f ||
           std::fabs(rig.ls.pos.y - oldShoulder.y) > 1.0e-5f ||
           std::fabs(rig.ls.pos.z - oldShoulder.z) > 1.0e-5f);
    for (int i = 0; i < 8; ++i) result = ik_pipeline::ApplyReactions(bones, state, in);
    assert(result.applied);
    assert(ik_pipeline::Finite(bones));
    assert(std::fabs(saik::Dot(rig.lh.pos - in.leftWall.point, in.leftWall.normal)) < 0.005f);
    assert(std::fabs(saik::Length(rig.le.pos - rig.ls.pos) - 0.316f) < 0.01f);
    ik_pipeline::ReactionTargetCandidate candidates[3] = {
        {ik_pipeline::ReactionTargetCandidate::Kind::OtherPed, {3, 0, 0}, {}, true},
        {ik_pipeline::ReactionTargetCandidate::Kind::Vehicle, {1, 0, 0}, {0, 0, 0}, true},
        {ik_pipeline::ReactionTargetCandidate::Kind::Player, {2, 0, 0}, {}, true},
    };
    const auto targetChoice = ik_pipeline::ChooseReactionTarget({0, 0, 0}, {}, candidates, 3);
    assert(targetChoice.valid && targetChoice.kind == ik_pipeline::ReactionTargetCandidate::Kind::Player);

    const auto plan = ik_pipeline::PlanReactionWallRays(rig.lh, rig.rh, {0, 0, 1}, {1, 0, 0}, 1.0f, state.wallRays);
    assert(plan.shouldTrace && plan.left.enabled && plan.right.enabled);
    const auto cached = ik_pipeline::CachedReactionWallHits(state.wallRays, in.leftWall, in.rightWall);
    assert(!cached);
    std::cout << "adapter reaction tests passed\n";
}
