#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>
#include "ik_pipeline_reactions.hpp"
#include "mm_controller.hpp"

static void TestLosBudget() {
    ik_pipeline::ReactionRayBudget budget;
    int calls = 0;
    const auto mockTrace = [&]() { if (!budget.Reserve()) return false; ++calls; return true; };
    budget.Begin(1U, 2U);
    assert(mockTrace() && mockTrace() && !mockTrace() && calls == 2);
    budget.Begin(1U, 8U);
    assert(budget.Reserve());
    budget.Begin(2U, 1U);
    assert(budget.Reserve() && !budget.Reserve());
}

static void TestHealthProvider() {
    ik_pipeline::HealthFlinchState state;
    int ped = 0; int clump = 0; int damage = 0;
    auto first = ik_pipeline::PollHealthFlinch(state, &ped, &clump, 100.0f, 0.0f, 1.0f, 0.1f, {1.0f, 0.0f, 0.0f}, &damage);
    assert(!first.triggered);
    auto hit = ik_pipeline::PollHealthFlinch(state, &ped, &clump, 96.0f, 0.016f, 1.0f, 0.1f, {1.0f, 0.0f, 0.0f}, &damage);
    assert(hit.triggered && hit.event.hit && hit.event.source == &damage);
    assert(std::fabs(saik::Length(hit.event.deltaVelocity) - 1.0f) < 1.0e-6f);
    auto debounced = ik_pipeline::PollHealthFlinch(state, &ped, &clump, 95.0f, 0.05f, 1.0f, 0.1f, {1.0f, 0.0f, 0.0f}, &damage);
    assert(!debounced.triggered);
    int newClump = 0;
    auto reused = ik_pipeline::PollHealthFlinch(state, &ped, &newClump, 100.0f, 0.1f, 1.0f, 0.1f, {}, nullptr);
    assert(!reused.triggered);
    auto next = ik_pipeline::PollHealthFlinch(state, &ped, &newClump, 98.0f, 0.2f, 1.0f, 0.1f, {}, nullptr);
    assert(next.triggered);
}

static samm::Skeleton MakeSkeleton() {
    samm::Skeleton s;
    s.names = {"root", "foot"}; s.parents = {-1, 0}; s.saBoneIds = {0, 43};
    s.restLocalRotations.assign(2U, samm::Quat::Identity());
    s.restLocalTranslations = {samm::Vec3{}, {0.0f, 0.0f, -1.0f}};
    return s;
}

static samm::Database MakeDatabase(const samm::Skeleton& s) {
    samm::Clip c; c.name = "gait"; c.fps = 60.0f;
    for (int i = 0; i < 8; ++i) {
        samm::ClipFrame f; f.localRotations.assign(2U, samm::Quat::Identity()); f.localTranslations = s.restLocalTranslations;
        f.feature.hipVelocity = {static_cast<float>(i), 0.0f, 0.0f};
        f.feature.leftFootPosition = f.localTranslations[1]; f.hasFeature = true; c.frames.push_back(f);
    }
    samm::Database d; assert(d.BuildFromClips({c}, s, samm::FeatureExtractionConfig{1U, 2U, 0U})); return d;
}

static void TestGaitConsumer() {
    const auto skeleton = MakeSkeleton(); const auto database = MakeDatabase(skeleton);
    samm::Pose vanilla; vanilla.localRotations.assign(2U, samm::Quat::Identity()); vanilla.localTranslations=skeleton.restLocalTranslations;
    mm_controller::Controller normal; mm_controller::Controller gait;
    assert(normal.Configure(skeleton, database) && gait.Configure(skeleton, database));
    mm_controller::TickInput a; a.vanillaPose=&vanilla; a.desiredVelocity={2.0f,0,0}; a.currentFeature.hipVelocity=a.desiredVelocity;
    mm_controller::TickInput b=a; b.gaitEnabled=true; b.gaitVelocityScale=0.5f; b.gaitTrajectoryHalflifeBias=0.08f;
    for (int i=0; i<20; ++i) { const auto ra=normal.Step(a); const auto rb=gait.Step(b); assert(ra.pose && rb.pose); assert(mm_controller::Finite(*ra.pose) && mm_controller::Finite(*rb.pose)); }
    assert(gait.Step(b).motionMatching);
}

int main() { TestLosBudget(); TestHealthProvider(); TestGaitConsumer(); std::cout << "reaction provider tests passed\n"; }
