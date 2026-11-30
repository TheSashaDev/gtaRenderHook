#include <cassert>
#include <cstdint>
#include <cstring>
#include <limits>
#include <iostream>

#include "ik_pipeline.hpp"
#include "ik_pipeline_reactions.hpp"

using ik_pipeline::Mat34;
using ik_pipeline::Vec3;

static Mat34 Bone(Vec3 p) { return Mat34{{1,0,0},{0,1,0},{0,0,1},p}; }
static bool Same(const Mat34& a, const Mat34& b) { return std::memcmp(&a, &b, sizeof(Mat34)) == 0; }

int main() {
    Mat34 pelvis = Bone({0,0,1.0f});
    Mat34 spine = Bone({0,0,1.3f});
    Mat34 neck = Bone({0,0,1.6f});
    Mat34 head = Bone({0,0,1.8f});
    Mat34 leftShoulder = Bone({-0.25f,0,1.5f});
    Mat34 leftElbow = Bone({-0.25f,0.3f,1.4f});
    Mat34 leftHand = Bone({-0.25f,0.6f,1.4f});
    Mat34 rightShoulder = Bone({0.25f,0,1.5f});
    Mat34 rightElbow = Bone({0.25f,0.3f,1.4f});
    Mat34 rightHand = Bone({0.25f,0.6f,1.4f});
    Mat34 leftThigh = Bone({-0.2f,0,0.9f});
    Mat34 leftCalf = Bone({-0.2f,0,0.45f});
    Mat34 leftFoot = Bone({-0.2f,0,0.1f});
    Mat34 leftToe = Bone({-0.2f,0.15f,0.1f});
    Mat34 rightThigh = Bone({0.2f,0,0.9f});
    Mat34 rightCalf = Bone({0.2f,0,0.45f});
    Mat34 rightFoot = Bone({0.2f,0,0.1f});
    Mat34 rightToe = Bone({0.2f,0.15f,0.1f});
    Mat34* extra[] = {&spine,&neck,&head,&leftShoulder,&leftElbow,&leftHand,&rightShoulder,&rightElbow,&rightHand};
    int cacheKey = 0;
    ik_pipeline::Skeleton footSkeleton{&pelvis,&leftThigh,&leftCalf,&leftFoot,&leftToe,
        &rightThigh,&rightCalf,&rightFoot,&rightToe,extra,9};
    ik_pipeline::StateCache cache;
    const auto plan = cache.Plan(&cacheKey,leftFoot,rightFoot,{0,0,1},0.0f,0.0f);
    assert(plan.shouldTrace);
    cache.StoreHits(&cacheKey, {false,{},{}}, {false,{},{}}, 0.0f);
    ik_pipeline::PedState footState;
    footState.key = &cacheKey;
    footState.now = 0.0f;
    footState.dt = 1.0f / 60.0f;
    footState.animGroundHeight = 0.0f;
    const auto footResult = ik_pipeline::Apply(footSkeleton, {false,{},{}}, {false,{},{}}, footState, cache);
    assert(ik_pipeline::Finite(footSkeleton));
    ik_pipeline::ReactionBones bones{&spine,&neck,&head,&leftShoulder,&leftElbow,&leftHand,
                                    &rightShoulder,&rightElbow,&rightHand,&pelvis};
    const Mat34 beforeSpine = spine;
    ik_pipeline::ReactionState state;
    ik_pipeline::ReactionInput off;
    off.options.lookAt = false; off.options.wallBrace = false; off.options.slopeLean = false;
    off.options.stairDamping = false; off.options.flinch = false; off.options.gait = false;
    off.targetValid = true;
    off.target = {4, 2, 2};
    off.footPlacementValid = true;
    off.footPlacement = footResult.placement;
    off.footPlacement.pelvisOffset = -0.2f;
    const auto offResult = ik_pipeline::ApplyReactions(bones, state, off);
    assert(!offResult.applied);
    assert(Same(spine, beforeSpine));
    assert(Same(pelvis, Bone({0,0,1.0f})));

    ik_pipeline::ReactionInput active = off;
    active.options.lookAt = true;
    active.options.slopeLean = true;
    active.options.stairDamping = true;
    active.slopeNormal = {0,-0.5f,1};
    active.footPlacement.left.ankleOffset = 0.2f;
    active.footPlacement.right.ankleOffset = -0.2f;
    active.dt = 0.2f;
    const auto result = ik_pipeline::ApplyReactions(bones, state, active);
    assert(result.applied && result.pelvisOffset < 0.0f);
    assert(!Same(spine, beforeSpine));
    assert(ik_pipeline::Finite(bones));

    active.target = {std::numeric_limits<float>::quiet_NaN(), 0, 0};
    active.slopeNormal = {std::numeric_limits<float>::quiet_NaN(), 0, 1};
    active.dt = std::numeric_limits<float>::quiet_NaN();
    const auto safe = ik_pipeline::ApplyReactions(bones, state, active);
    (void)safe;
    assert(ik_pipeline::Finite(bones));
    std::cout << "integrated pipeline tests passed\n";
}
