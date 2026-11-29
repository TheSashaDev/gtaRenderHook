#include "samm/samm.hpp"
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <new>
#include <random>
#include <string>

static std::atomic<std::size_t> g_allocations{0U};
void* operator new(std::size_t size) {
    void* result = std::malloc(size == 0U ? 1U : size);
    if (result == nullptr) throw std::bad_alloc();
    ++g_allocations;
    return result;
}
void* operator new[](std::size_t size) {
    void* result = std::malloc(size == 0U ? 1U : size);
    if (result == nullptr) throw std::bad_alloc();
    ++g_allocations;
    return result;
}
void operator delete(void* value) noexcept { std::free(value); }
void operator delete[](void* value) noexcept { std::free(value); }
void operator delete(void* value, std::size_t) noexcept { std::free(value); }
void operator delete[](void* value, std::size_t) noexcept { std::free(value); }

using namespace samm;
static Clip MakeClip(std::size_t count, MotionTag tags, bool wet, float phase) {
    Clip clip; clip.tags = tags; clip.wetGroundVariant = wet; clip.frames.resize(count);
    for (std::size_t frame = 0U; frame < count; ++frame) {
        ClipFrame& sample = clip.frames[frame]; sample.hasFeature = true;
        const float t = phase + static_cast<float>(frame) * 0.071f;
        for (std::size_t dim = 0U; dim < kFeatureDimensions; ++dim) sample.feature.leftFootPosition.x = t + static_cast<float>(dim) * 0.001f;
        sample.feature.leftFootPosition = Vec3{std::sin(t), std::cos(t), 0.1f};
        sample.feature.rightFootPosition = Vec3{-std::sin(t), std::cos(t), 0.2f};
        sample.feature.leftFootVelocity = Vec3{std::cos(t), -std::sin(t), 0.0f};
        sample.feature.rightFootVelocity = Vec3{-std::cos(t), std::sin(t), 0.0f};
        sample.feature.hipVelocity = Vec3{0.1f * std::cos(t), 0.1f * std::sin(t), 0.0f};
        for (std::size_t point = 0U; point < kTrajectorySamples; ++point) {
            sample.feature.futurePositions[point] = Vec3{std::sin(t + static_cast<float>(point)), std::cos(t), 9.0f};
            sample.feature.futureFacing[point] = Vec3{std::cos(t), std::sin(t), 7.0f};
        }
    }
    return clip;
}

static void SearchRandomized() {
    Database database;
    database.Build({MakeClip(97U, MotionTag::Walk, false, 0.0f), MakeClip(131U, MotionTag::Run, true, 0.3f), MakeClip(53U, MotionTag::Walk | MotionTag::Turn, false, 1.1f)});
    std::mt19937 random(0x1234U);
    std::uniform_real_distribution<float> values(-4.0f, 4.0f);
    for (std::size_t run = 0U; run < 5000U; ++run) {
        SearchQuery query;
        for (float& value : query.feature.values) value = values(random);
        query.filter.currentFrame = run % database.frames.size();
        query.filter.currentFrameBias = run % 4U == 0U ? 0.03f : 0.0f;
        query.filter.requiredTags = run % 5U == 0U ? MotionTag::Walk : MotionTag::None;
        query.filter.forbiddenTags = run % 7U == 0U ? MotionTag::Run : MotionTag::None;
        query.filter.wetGroundVariant = run % 11U == 0U ? std::optional<bool>(false) : std::nullopt;
        query.filter.skipFramesNearClipEnds = run % 13U == 0U ? 5U : 0U;
        const SearchResult brute = database.BruteForce(query);
        const SearchResult accelerated = database.Search(query);
        assert(brute.frame == accelerated.frame && brute.found == accelerated.found);
        if (brute.found) assert(brute.cost == accelerated.cost);
    }
}

static void BvhConversion() {
    const std::string text = "HIERARCHY\nROOT Hips\n{\nOFFSET 1 2 3\nCHANNELS 6 Xposition Yposition Zposition Zrotation Xrotation Yrotation\nEnd Site\n{\nOFFSET 0 1 0\n}\n}\nMOTION\nFrames 1\nFrame Time 0.01\n4 5 6 0 0 0\n";
    BvhClip bvh; std::string error;
    assert(BvhLoader{}.Load(text, bvh, &error));
    const Clip converted = BvhToClip(bvh, "cm", 0.01f);
    assert(converted.frames.size() == 1U);
    assert(std::fabs(converted.frames[0].rootTranslation.x - 0.04f) < 1.0e-6f);
    assert(std::fabs(converted.frames[0].rootTranslation.y + 0.06f) < 1.0e-6f);
    assert(std::fabs(converted.frames[0].rootTranslation.z - 0.05f) < 1.0e-6f);
    assert(std::fabs(converted.frames[0].localTranslations[0].y + 0.03f) < 1.0e-6f);
    const std::string malformed = "HIERARCHY ROOT H { OFFSET 0 0 0 CHANNELS 1 Qrotation } MOTION Frames 0 Frame Time 0.1";
    assert(!BvhLoader{}.Load(malformed, bvh, &error));
}

static void AllocationFree() {
    Database database; database.Build({MakeClip(4096U, MotionTag::Run, false, 0.0f)});
    SearchQuery query; query.feature = database.frames[100U].feature;
    g_allocations.store(0U);
    for (std::size_t run = 0U; run < 100U; ++run) (void)database.Search(query);
    assert(g_allocations.load() == 0U);
    Pose oldPose; oldPose.localRotations.assign(8U, Quat::Identity()); oldPose.localTranslations.assign(8U, Vec3{});
    Pose newPose = oldPose; Inertializer inertializer; inertializer.BeginTransition(oldPose, newPose);
    g_allocations.store(0U);
    for (std::size_t run = 0U; run < 100U; ++run) (void)inertializer.UpdateInto(newPose, 1.0f / 60.0f);
    assert(g_allocations.load() == 0U);
}



static void FeatureExtractionTests() {
    Skeleton skeleton;
    skeleton.parents = {-1, 0, 0, 0};
    skeleton.names = {"Root", "LFoot", "RFoot", "Hip"};
    skeleton.saBoneIds = {0, 43, 53, 1};
    skeleton.restLocalRotations.assign(4U, Quat::Identity());
    skeleton.restLocalTranslations.assign(4U, Vec3{});
    Clip clip; clip.fps = 60.0f; clip.frames.resize(61U);
    for (std::size_t frame = 0U; frame < clip.frames.size(); ++frame) {
        ClipFrame& pose = clip.frames[frame];
        pose.localRotations.assign(4U, Quat::Identity());
        pose.localTranslations = {Vec3{}, Vec3{1.0f, 0.0f, 0.0f}, Vec3{-1.0f, 0.0f, 0.0f}, Vec3{0.0f, 0.0f, 1.0f}};
        pose.rootTranslation = Vec3{0.0f, static_cast<float>(frame), 0.0f};
    }
    const FeatureExtractionConfig bones{1U, 2U, 3U};
    const FeatureSample sample = ExtractFeatureSample(skeleton, clip, 0U, bones);
    assert(std::fabs(sample.rightFootPosition.x + 1.0f) < 1.0e-5f);
    assert(std::fabs(sample.leftFootVelocity.y - 60.0f) < 1.0e-5f);
    assert(std::fabs(sample.hipVelocity.y - 60.0f) < 1.0e-5f);
    assert(std::fabs(sample.futurePositions[0U].y - 20.0f) < 1.0e-5f);
    assert(std::fabs(sample.futurePositions[1U].y - 40.0f) < 1.0e-5f);
    assert(std::fabs(sample.futurePositions[2U].y - 60.0f) < 1.0e-5f);
    assert(std::fabs(sample.futureFacing[0U].y - 1.0f) < 1.0e-5f);
    const FeatureSample end = ExtractFeatureSample(skeleton, clip, 60U, bones);
    assert(saik::Length(end.futurePositions[0U]) < 1.0e-5f);
    Database database;
    assert(database.BuildFromClips({clip}, skeleton, bones));
    assert(database.frames.size() == clip.frames.size());
    assert(database.featureConfig.standardDeviation[0U] > 0.0f);
}

static void FitMatchesGroupStd() {
    std::vector<FeatureSample> samples(2U);
    samples[0].leftFootPosition = Vec3{0.0f, 0.0f, 0.0f};
    samples[1].leftFootPosition = Vec3{2.0f, 0.0f, 0.0f};
    const FeatureConfig config = FeatureConfig::Fit(samples, 2.0f);
    // Holden's group std is the average of component stddevs. For [0,2],
    // std(x)=1 and the five constant dimensions contribute zero.
    assert(std::fabs(config.standardDeviation[0U] - (1.0f / 6.0f)) < 1.0e-5f);
    assert(std::fabs(config.mean[0U] - 1.0f) < 1.0e-5f);
}

static void InertializationTransitionContinuity() {
    Pose source; source.rootTranslation = Vec3{2.0f, 0.0f, 0.0f}; source.rootRotation = saik::FromAxisAngle(Vec3{0.0f, 0.0f, 1.0f}, 0.5f);
    source.localTranslations = {Vec3{1.0f, 0.0f, 0.0f}}; source.localRotations = {source.rootRotation};
    Pose first = source; first.rootTranslation = Vec3{0.0f, 0.0f, 0.0f}; first.localTranslations = {Vec3{0.0f, 0.0f, 0.0f}}; first.rootRotation = Quat::Identity(); first.localRotations = {Quat::Identity()};
    Inertializer inertializer(0.2f);
    inertializer.BeginTransition(source, first);
    (void)inertializer.UpdateInto(first, 1.0f / 60.0f);
    const Pose before = inertializer.UpdateInto(first, 1.0f / 60.0f);
    Pose second = first; second.rootTranslation = Vec3{-3.0f, 0.0f, 0.0f}; second.localTranslations = {Vec3{-2.0f, 0.0f, 0.0f}}; second.rootRotation = saik::FromAxisAngle(Vec3{0.0f, 0.0f, 1.0f}, -0.4f); second.localRotations = {second.rootRotation};
    inertializer.BeginTransition(first, second);
    const Pose after = inertializer.UpdateInto(second, 0.0f);
    assert(saik::Length(after.rootTranslation - before.rootTranslation) < 1.0e-4f);
    assert(saik::Length(after.localTranslations[0] - before.localTranslations[0]) < 1.0e-4f);
    assert(std::fabs(saik::AngleOf(after.rootRotation * saik::Conjugate(before.rootRotation))) < 1.0e-4f);
}

int main() { SearchRandomized(); BvhConversion(); AllocationFree(); FeatureExtractionTests(); FitMatchesGroupStd(); InertializationTransitionContinuity(); }
