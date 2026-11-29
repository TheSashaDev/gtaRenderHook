#include "samm/samm.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <random>
#include <string>

using namespace samm;
static bool Near(float a, float b, float e = 1.0e-4f) { return std::fabs(a - b) <= e; }
static void Require(bool value, const char* message) { if (!value) { std::cerr << message << "\n"; std::abort(); } }

static Clip MakeCycle(std::size_t count, MotionTag tag, bool wet, float phase) {
    Clip clip; clip.name = "cycle"; clip.tags = tag; clip.wetGroundVariant = wet; clip.frames.resize(count);
    for (std::size_t index = 0U; index < count; ++index) {
        const float t = phase + static_cast<float>(index) * 0.1f; ClipFrame& frame = clip.frames[index]; frame.hasFeature = true;
        frame.feature.leftFootPosition = Vec3{std::sin(t), std::cos(t), 0.0f}; frame.feature.rightFootPosition = Vec3{-std::sin(t), std::cos(t), 0.0f};
        frame.feature.leftFootVelocity = Vec3{std::cos(t), -std::sin(t), 0.0f}; frame.feature.rightFootVelocity = Vec3{-std::cos(t), std::sin(t), 0.0f};
        frame.feature.hipVelocity = Vec3{0.1f * std::cos(t), 0.1f * std::sin(t), 0.0f};
        for (std::size_t point = 0U; point < kTrajectorySamples; ++point) { frame.feature.futurePositions[point] = Vec3{static_cast<float>(point) + std::sin(t), 0.0f, 0.0f}; frame.feature.futureFacing[point] = Vec3{std::cos(t), std::sin(t), 0.0f}; }
    }
    return clip;
}

static void SearchTests() {
    Database database; database.Build({MakeCycle(250U, MotionTag::Walk, false, 0.0f), MakeCycle(250U, MotionTag::Run, true, 0.4f)});
    std::uniform_real_distribution<float> distribution(-2.0f, 2.0f);
    for (std::uint32_t seed = 0U; seed < 32U; ++seed) {
        std::mt19937 generator(0xC0FFEEU + seed);
        for (std::size_t queryIndex = 0U; queryIndex < 1000U; ++queryIndex) {
            SearchQuery query; for (float& value : query.feature.values) value = distribution(generator); query.filter.currentFrame = queryIndex % 500U; query.filter.currentFrameBias = 0.03f;
            if (queryIndex % 3U == 0U) query.filter.requiredTags = MotionTag::Walk;
            if (queryIndex % 5U == 0U) query.filter.wetGroundVariant = false;
            if (queryIndex % 7U == 0U) query.filter.skipFramesNearClipEnds = 2U;
            const SearchResult brute = database.BruteForce(query); const SearchResult accelerated = database.Search(query);
            Require(brute.frame == accelerated.frame && brute.found == accelerated.found, "accelerated search differs from brute force");
                if (brute.found) Require(Near(brute.cost, accelerated.cost, 1.0e-5f), "search costs differ");
            }
    }
    SearchQuery impossible; impossible.filter.requiredTags = MotionTag::Sprint; Require(!database.Search(impossible).found, "tag filter accepted impossible result");
}

static void SpringTests() {
    SpringVec3 spring; spring.Reset(Vec3{0.0f, 0.0f, 0.0f}); for (int iteration = 0; iteration < 300; ++iteration) (void)spring.Update(Vec3{1.0f, -2.0f, 0.5f}, 0.15f, 1.0f / 60.0f);
    Require(saik::Length(spring.Value() - Vec3{1.0f, -2.0f, 0.5f}) < 0.01f, "spring did not converge");
    Require(std::isfinite(DecaySpringDamperExact(0.0f, 1.0f, 0.1f, std::numeric_limits<float>::quiet_NaN())), "NaN dt escaped spring");
    Pose old; old.rootTranslation = Vec3{2.0f, 0.0f, 0.0f}; old.rootRotation = saik::FromAxisAngle(Vec3{0.0f, 0.0f, 1.0f}, 0.3f); old.localRotations = {saik::FromAxisAngle(Vec3{0.0f, 0.0f, 1.0f}, 0.4f)}; old.localTranslations = {Vec3{1.0f, 0.0f, 0.0f}};
    Pose next; next.rootTranslation = Vec3{}; next.rootRotation = Quat::Identity(); next.localRotations = {Quat::Identity()}; next.localTranslations = {Vec3{}};
    Inertializer inertializer(0.12f); inertializer.BeginTransition(old, next); const Pose atZero = inertializer.Update(next, 0.0f);
    Require(Near(atZero.rootTranslation.x, old.rootTranslation.x) && Near(atZero.localTranslations[0].x, old.localTranslations[0].x) && Near(saik::AngleOf(atZero.rootRotation), saik::AngleOf(old.rootRotation)), "inertializer is not C0");
    for (int iteration = 0; iteration < 300; ++iteration) { (void)inertializer.Update(next, 1.0f / 60.0f); } const Pose settled = inertializer.Update(next, 1.0f / 60.0f);
    Require(saik::Length(settled.rootTranslation) < 0.01f && saik::Length(settled.localTranslations[0]) < 0.01f, "inertializer did not decay");
    TrajectoryController trajectory; for (int iteration = 0; iteration < 300; ++iteration) { const TrajectoryState state = trajectory.Update(Vec3{1.0f, 0.0f, 0.0f}, Vec3{1.0f, 0.0f, 0.0f}, 1.0f / 60.0f); Require(saik::IsFinite(state.velocity) && saik::IsFinite(state.facing), "trajectory produced invalid value"); }
}

static void BvhAndRetargetTests() {
    const std::string text = "HIERARCHY\nROOT Hips\n{\nOFFSET 0 0 0\nCHANNELS 6 Xposition Yposition Zposition Zrotation Xrotation Yrotation\nJOINT Knee\n{\nOFFSET 0 1 0\nCHANNELS 3 Zrotation Xrotation Yrotation\nEnd Site\n{\nOFFSET 0 1 0\n}\n}\n}\nMOTION\nFrames 2\nFrame Time 0.0166667\n0 0 0 10 0 0 20 0 0\n0 0 0 0 0 0 0 0 0\n";
    BvhClip clip; std::string error; Require(BvhLoader{}.Load(text, clip, &error), "BVH parse failed"); Require(clip.frames.size() == 2U && clip.skeleton.nodes.size() == 2U, "BVH size mismatch");
    Skeleton target; target.names = {"Hips", "Knee"}; target.parents = {-1, 0}; target.saBoneIds = {0, 1}; target.restLocalRotations = {Quat::Identity(), Quat::Identity()}; target.restLocalTranslations = {Vec3{}, Vec3{0.0f, 1.0f, 0.0f}};
    RetargetMap map = BuildRetargetMap(clip.skeleton, target); Pose pose = RetargetPose(map, clip.frames[0], target); Require(pose.localRotations.size() == 2U, "retarget size mismatch");
    Require(Near(saik::AngleOf(pose.localRotations[0]), saik::AngleOf(clip.frames[0].localRotations[0]), 1.0e-4f), "identical retarget changed pose");
    const Clip converted = BvhToClip(clip); Require(converted.frames.size() == clip.frames.size() && Near(converted.fps, 1.0f / clip.frameTime), "BVH conversion mismatch");
}

int main() { SearchTests(); SpringTests(); BvhAndRetargetTests(); std::cout << "samm tests: PASS\n"; }
