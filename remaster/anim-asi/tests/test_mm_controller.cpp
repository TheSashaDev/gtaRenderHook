#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <new>
#include <limits>
#include <vector>

#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif

#include "mm_controller.hpp"

std::size_t g_allocations = 0U;
void* operator new(std::size_t size) {
    ++g_allocations;
    if (void* p = std::malloc(size == 0U ? 1U : size)) return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t size) {
    ++g_allocations;
    if (void* p = std::malloc(size == 0U ? 1U : size)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace {
samm::Skeleton Skeleton() {
    samm::Skeleton skeleton;
    skeleton.names = {"root", "left_foot", "right_foot"};
    skeleton.parents = {-1, 0, 0};
    skeleton.saBoneIds = {0, 43, 53};
    skeleton.restLocalRotations.assign(3U, samm::Quat::Identity());
    skeleton.restLocalTranslations = {samm::Vec3{}, {0.2f, 0.0f, -1.0f}, {-0.2f, 0.0f, -1.0f}};
    return skeleton;
}
samm::Database Database(const samm::Skeleton& skeleton) {
    samm::Clip clip;
    clip.name = "synthetic";
    clip.fps = 60.0f;
    clip.tags = samm::MotionTag::Walk;
    for (std::size_t i = 0U; i < 8U; ++i) {
        samm::ClipFrame frame;
        frame.localRotations.assign(3U, samm::Quat::Identity());
        frame.localTranslations = skeleton.restLocalTranslations;
        frame.localRotations[1U] = saik::FromAxisAngle(samm::Vec3{0.0f, 1.0f, 0.0f}, static_cast<float>(i) * 0.05f);
        frame.feature.leftFootPosition = frame.localTranslations[1U];
        frame.feature.rightFootPosition = frame.localTranslations[2U];
        frame.feature.hipVelocity = samm::Vec3{static_cast<float>(i), 0.0f, 0.0f};
        frame.hasFeature = true;
        clip.frames.push_back(frame);
    }
    samm::Database database;
    assert(database.BuildFromClips({clip}, skeleton, samm::FeatureExtractionConfig{1U, 2U, 0U}));
    return database;
}

void TestController() {
    const samm::Skeleton skeleton = Skeleton();
    const samm::Database database = Database(skeleton);
    mm_controller::Controller controller;
    assert(controller.Configure(skeleton, database));
    samm::Pose vanilla;
    vanilla.localRotations.assign(3U, samm::Quat::Identity());
    vanilla.localTranslations = skeleton.restLocalTranslations;
    mm_controller::TickInput input;
    input.vanillaPose = &vanilla;
    input.currentFeature.hipVelocity = samm::Vec3{};
    input.desiredFacing = {0.0f, 1.0f, 0.0f};
    auto first = controller.Step(input);
    assert(first.pose != nullptr && first.motionMatching && first.searched);
    const std::size_t selected = first.selectedFrame;
    input.desiredVelocity = {1.0f, 0.0f, 0.0f};
    auto changed = controller.Step(input);
    assert(changed.motionMatching && changed.searched);
    assert(changed.selectedFrame != selected || changed.searched);

    const std::size_t before = g_allocations;
    for (int frame = 0; frame < 120; ++frame) {
        input.desiredVelocity = {1.0f, 0.0f, 0.0f};
        const auto tick = controller.Step(input);
        assert(tick.pose != nullptr && mm_controller::Finite(*tick.pose));
    }
    assert(g_allocations == before);

    const auto beforeDisable = controller.Step(input);
    const float beforeW = beforeDisable.pose->localRotations[1U].w;
    input.state.vehicle = true;
    auto disabled = controller.Step(input);
    assert(disabled.pose != nullptr && !disabled.motionMatching);
    assert(std::abs(disabled.pose->localRotations[1U].w - beforeW) < 0.25f);
    for (int frame = 0; frame < 60; ++frame) {
        disabled = controller.Step(input);
        assert(!disabled.motionMatching && mm_controller::Finite(*disabled.pose));
    }
    for (std::size_t i = 0U; i < vanilla.localRotations.size(); ++i) {
        assert(std::abs(disabled.pose->localTranslations[i].x - vanilla.localTranslations[i].x) < 1.0e-6f);
        assert(std::abs(disabled.pose->localRotations[i].w - vanilla.localRotations[i].w) < 1.0e-6f);
    }

    input.state = mm_controller::GameplayState{};
    input.desiredVelocity = {std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f};
    input.desiredFacing = {0.0f, std::numeric_limits<float>::quiet_NaN(), 0.0f};
    input.currentFeature.hipVelocity = {std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f};
    const auto nanTick = controller.Step(input);
    assert(nanTick.pose != nullptr && mm_controller::Finite(*nanTick.pose));
}
} // namespace

int main() {
    TestController();
    return 0;
}
