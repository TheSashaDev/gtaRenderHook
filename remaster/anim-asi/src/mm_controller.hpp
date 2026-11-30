#pragma once
// Engine-independent player motion-matching controller.  It owns pose only;
// GTA collision and CPed translation remain the vanilla movement owner's job.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "saik/saik.hpp"
#include "samm/samm.hpp"

namespace mm_controller {

using Vec3 = samm::Vec3;
using Quat = samm::Quat;
using Pose = samm::Pose;

struct GameplayState {
    // These are deliberately supplied by the game adapter.  The controller
    // never guesses task state from an unverified CPed byte offset.
    bool vehicle = false;
    bool swimming = false;
    bool airborne = false;
    bool cutscene = false;
    bool weaponAim = false;
    bool scriptedTask = false;
    bool attackOrReaction = false;
    bool ragdollOrPhysics = false;
    bool networkCorrection = false;
    bool alive = true;
    bool inControl = true;
    bool IsDisabled() const noexcept {
        return vehicle || swimming || airborne || cutscene || weaponAim || scriptedTask ||
               attackOrReaction || ragdollOrPhysics || networkCorrection || !alive || !inControl;
    }
};

struct TickInput {
    Vec3 desiredVelocity{};
    Vec3 desiredFacing{0.0f, 1.0f, 0.0f};
    samm::FeatureSample currentFeature{};
    const Pose* vanillaPose = nullptr;
    GameplayState state{};
    float dt = 1.0f / 60.0f;
    bool gaitEnabled = false;
    float gaitVelocityScale = 1.0f;
    float gaitTrajectoryHalflifeBias = 0.0f;
};

struct TickResult {
    const Pose* pose = nullptr;
    bool motionMatching = false;
    bool searched = false;
    std::size_t selectedFrame = 0U;
};

struct Settings {
    std::size_t searchPeriod = 6U;
    float inertializerHalflife = 0.12f;
    float trajectoryHalflife = 0.18f;
    float blendOutSeconds = 0.18f;
    samm::MotionTag requiredTags = samm::MotionTag::None;
    samm::MotionTag forbiddenTags = samm::MotionTag::None;
};

inline bool Finite(const Pose& pose) noexcept {
    for (const Quat& rotation : pose.localRotations) if (!saik::IsFinite(rotation)) return false;
    for (const Vec3& translation : pose.localTranslations) if (!saik::IsFinite(translation)) return false;
    return saik::IsFinite(pose.rootTranslation) && saik::IsFinite(pose.rootRotation);
}

class Controller {
public:
    Controller() : m_inertializer(0.12f), m_trajectory(0.18f) {}

    bool Configure(const samm::Skeleton& skeleton, const samm::Database& database,
                   Settings settings = Settings{}) {
        if (!skeleton.Valid() || skeleton.Size() == 0U || database.frames.empty()) return false;
        m_skeleton = &skeleton;
        m_database = &database;
        m_settings = settings;
        if (m_settings.searchPeriod == 0U) m_settings.searchPeriod = 1U;
        if (!(std::isfinite(m_settings.inertializerHalflife) && m_settings.inertializerHalflife > samm::kEpsilon)) m_settings.inertializerHalflife = 0.12f;
        if (!(std::isfinite(m_settings.trajectoryHalflife) && m_settings.trajectoryHalflife > samm::kEpsilon)) m_settings.trajectoryHalflife = 0.18f;
        if (!(std::isfinite(m_settings.blendOutSeconds) && m_settings.blendOutSeconds >= 0.0f)) m_settings.blendOutSeconds = 0.18f;
        m_target.localRotations.assign(skeleton.Size(), Quat::Identity());
        m_target.localTranslations.assign(skeleton.Size(), Vec3{});
        m_lastOutput.localRotations.assign(skeleton.Size(), Quat::Identity());
        m_lastOutput.localTranslations.assign(skeleton.Size(), Vec3{});
        m_vanilla.localRotations.assign(skeleton.Size(), Quat::Identity());
        m_vanilla.localTranslations.assign(skeleton.Size(), Vec3{});
        m_work.localRotations.assign(skeleton.Size(), Quat::Identity());
        m_work.localTranslations.assign(skeleton.Size(), Vec3{});
        m_inertializer.SetHalflife(m_settings.inertializerHalflife);
        m_trajectory.Reset();
        m_frameCounter = 0U;
        m_selectedFrame = 0U;
        m_haveIntent = false;
        m_haveSelection = false;
        m_motionMatching = false;
        m_blendOutRemaining = 0.0f;
        CopyRest(m_vanilla);
        CopyPose(m_vanilla, m_lastOutput);
        m_inertializer.Reset(m_vanilla);
        return true;
    }

    void Reset() noexcept {
        m_haveIntent = false;
        m_haveSelection = false;
        m_motionMatching = false;
        m_blendOutRemaining = 0.0f;
        m_frameCounter = 0U;
        m_trajectory.Reset();
    }

    TickResult Step(const TickInput& input) {
        TickResult result;
        if (m_skeleton == nullptr || m_database == nullptr || input.vanillaPose == nullptr ||
            input.vanillaPose->localRotations.size() != m_skeleton->Size() ||
            input.vanillaPose->localTranslations.size() != m_skeleton->Size()) return result;
        CopySanitized(*input.vanillaPose, m_vanilla);
        if (input.state.IsDisabled()) return BlendOut(input, result);

        const float dt = std::isfinite(input.dt) && input.dt > 0.0f ? input.dt : 0.0f;
        Vec3 velocity = samm::FiniteOr(input.desiredVelocity);
        if (input.gaitEnabled && std::isfinite(input.gaitVelocityScale) && input.gaitVelocityScale >= 0.0f) {
            velocity = velocity * input.gaitVelocityScale;
        }
        const float safeBias = input.gaitEnabled && std::isfinite(input.gaitTrajectoryHalflifeBias) && input.gaitTrajectoryHalflifeBias >= 0.0f
            ? input.gaitTrajectoryHalflifeBias : 0.0f;
        m_trajectory.SetHalflife(m_settings.trajectoryHalflife + safeBias);
        const Vec3 facing = saik::NormalizeOr(samm::FiniteOr(input.desiredFacing), Vec3{0.0f, 1.0f, 0.0f});
        const bool intentChanged = !m_haveIntent || Different(velocity, m_lastVelocity) || Different(facing, m_lastFacing);
        m_lastVelocity = velocity;
        m_lastFacing = facing;
        m_haveIntent = true;
        const samm::TrajectoryState trajectory = m_trajectory.Update(velocity, facing, dt);
        const bool due = !m_haveSelection || intentChanged || (m_frameCounter % m_settings.searchPeriod == 0U);
        if (due) {
            samm::FeatureSample feature = input.currentFeature;
            feature.futurePositions = trajectory.predictedPositions;
            feature.futureFacing = trajectory.predictedFacing;
            const samm::SearchQuery query{ samm::MakeFeatureVector(feature, m_database->featureConfig),
                samm::SearchFilter{m_settings.requiredTags, m_settings.forbiddenTags, std::nullopt, 0U,
                                   m_haveSelection ? m_selectedFrame : std::numeric_limits<std::size_t>::max(), 0.002f} };
            const samm::SearchResult found = m_database->Search(query);
            if (found.found && found.frame < m_database->frames.size()) {
                BuildTarget(m_database->frames[found.frame]);
                if (!m_motionMatching) m_inertializer.BeginTransition(m_vanilla, m_target);
                else m_inertializer.BeginTransition(m_lastOutput, m_target);
                m_selectedFrame = found.frame;
                m_haveSelection = true;
                result.searched = true;
            }
        }
        ++m_frameCounter;
        if (!m_haveSelection) {
            CopyPose(m_vanilla, m_lastOutput);
            m_motionMatching = false;
            result.pose = &m_lastOutput;
            return result;
        }
        const Pose& output = m_inertializer.UpdateInto(m_target, dt);
        CopySanitized(output, m_lastOutput);
        m_motionMatching = true;
        m_blendOutRemaining = m_settings.blendOutSeconds;
        result.pose = &m_lastOutput;
        result.motionMatching = true;
        result.selectedFrame = m_selectedFrame;
        return result;
    }

    // MM pose is written first, then these optional callbacks run in order:
    // foot IK owns foot placement, reactions own the final additive pass.
    struct PostPasses {
        void (*footIk)(Pose&, void*) noexcept = nullptr;
        void (*reactions)(Pose&, void*) noexcept = nullptr;
        void* user = nullptr;
    };
    static void ApplyPostPasses(Pose& pose, const PostPasses& passes) noexcept {
        if (passes.footIk != nullptr) passes.footIk(pose, passes.user);
        if (passes.reactions != nullptr) passes.reactions(pose, passes.user);
    }

private:
    const samm::Skeleton* m_skeleton = nullptr;
    const samm::Database* m_database = nullptr;
    Settings m_settings{};
    samm::Inertializer m_inertializer;
    samm::TrajectoryController m_trajectory;
    Pose m_target{}, m_lastOutput{}, m_vanilla{}, m_work{};
    Vec3 m_lastVelocity{}, m_lastFacing{0.0f, 1.0f, 0.0f};
    std::size_t m_frameCounter = 0U;
    std::size_t m_selectedFrame = 0U;
    float m_blendOutRemaining = 0.0f;
    bool m_haveIntent = false;
    bool m_haveSelection = false;
    bool m_motionMatching = false;

    static bool Different(const Vec3& a, const Vec3& b) noexcept {
        return saik::Length(a - b) > 1.0e-3f;
    }
    void CopyRest(Pose& destination) const {
        for (std::size_t i = 0U; i < m_skeleton->Size(); ++i) {
            destination.localRotations[i] = i < m_skeleton->restLocalRotations.size() ? samm::FiniteOr(m_skeleton->restLocalRotations[i]) : Quat::Identity();
            destination.localTranslations[i] = i < m_skeleton->restLocalTranslations.size() ? samm::FiniteOr(m_skeleton->restLocalTranslations[i]) : Vec3{};
        }
        destination.rootTranslation = Vec3{};
        destination.rootRotation = Quat::Identity();
    }
    static void CopyPose(const Pose& source, Pose& destination) {
        std::copy(source.localRotations.begin(), source.localRotations.end(), destination.localRotations.begin());
        std::copy(source.localTranslations.begin(), source.localTranslations.end(), destination.localTranslations.begin());
        destination.rootTranslation = samm::FiniteOr(source.rootTranslation);
        destination.rootRotation = samm::FiniteOr(source.rootRotation);
    }
    void CopySanitized(const Pose& source, Pose& destination) const {
        for (std::size_t i = 0U; i < m_skeleton->Size(); ++i) {
            destination.localRotations[i] = i < source.localRotations.size() ? samm::FiniteOr(source.localRotations[i]) : Quat::Identity();
            destination.localTranslations[i] = i < source.localTranslations.size() ? samm::FiniteOr(source.localTranslations[i]) : Vec3{};
        }
        destination.rootTranslation = samm::FiniteOr(source.rootTranslation);
        destination.rootRotation = samm::FiniteOr(source.rootRotation);
    }
    void BuildTarget(const samm::DatabaseFrame& frame) {
        for (std::size_t i = 0U; i < m_skeleton->Size(); ++i) {
            m_target.localRotations[i] = i < frame.localRotations.size() ? samm::FiniteOr(frame.localRotations[i]) : Quat::Identity();
            m_target.localTranslations[i] = i < frame.localTranslations.size() ? samm::FiniteOr(frame.localTranslations[i]) :
                (i < m_skeleton->restLocalTranslations.size() ? samm::FiniteOr(m_skeleton->restLocalTranslations[i]) : Vec3{});
        }
        // Vanilla movement is the sole translation owner in v1.  Do not apply
        // selected-frame root displacement a second time through the hierarchy.
        m_target.rootTranslation = Vec3{};
        m_target.rootRotation = Quat::Identity();
    }
    TickResult BlendOut(const TickInput& input, TickResult result) {
        const float dt = std::isfinite(input.dt) && input.dt > 0.0f ? input.dt : 0.0f;
        if (m_motionMatching) {
            m_inertializer.BeginTransition(m_lastOutput, m_vanilla);
            m_blendOutRemaining = m_settings.blendOutSeconds;
            m_motionMatching = false;
            m_haveSelection = false;
        }
        if (m_blendOutRemaining <= 0.0f) {
            CopyPose(m_vanilla, m_lastOutput);
        } else {
            const Pose& output = m_inertializer.UpdateInto(m_vanilla, dt);
            CopySanitized(output, m_lastOutput);
            m_blendOutRemaining = (std::max)(0.0f, m_blendOutRemaining - dt);
            if (m_blendOutRemaining <= 0.0f) CopyPose(m_vanilla, m_lastOutput);
        }
        result.pose = &m_lastOutput;
        result.motionMatching = false;
        result.selectedFrame = m_selectedFrame;
        return result;
    }
};

} // namespace mm_controller
