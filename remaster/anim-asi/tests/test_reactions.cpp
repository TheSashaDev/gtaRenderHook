#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <random>

#include "saik/saik_reactions.hpp"

using saik::Vec3;
using saik::Quat;

static bool Close(float a, float b, float e = 2.0e-3f) { return std::fabs(a - b) <= e; }
static bool Finite(const saik::LookAtResult& x) {
    return saik::IsFinite(x.spine1Delta) && saik::IsFinite(x.neckDelta) && saik::IsFinite(x.headDelta) &&
           saik::IsFinite(x.filteredTarget) && std::isfinite(x.weight);
}
static float Angle(const Quat& q) { return saik::AngleOf(q); }

int main() {
    saik::LookAtSettings lookSettings;
    lookSettings.deadZone = 0.0f;
    lookSettings.headLimit = saik::DegToRad(40.0f);
    lookSettings.neckLimit = saik::DegToRad(25.0f);
    lookSettings.spineLimit = saik::DegToRad(10.0f);
    lookSettings.halfLife = 0.01f;
    saik::LookAtSolver look(lookSettings);
    saik::LookAtInput lookInput;
    lookInput.targetValid = true;
    lookInput.target = {2.0f, 4.0f, 1.8f};
    lookInput.spine1Position = {0, 0, 1.3f};
    lookInput.neckPosition = {0, 0, 1.65f};
    lookInput.headPosition = {0, 0, 1.85f};
    lookInput.dt = 0.2f;
    auto looked = look.Update(lookInput);
    assert(Finite(looked));
    assert(Angle(looked.headDelta) <= lookSettings.headLimit + 1e-3f);
    assert(Angle(looked.neckDelta) <= lookSettings.neckLimit + 1e-3f);
    assert(Angle(looked.spine1Delta) <= lookSettings.spineLimit + 1e-3f);
    lookInput.target = {0, -10, 1.8f};
    looked = look.Update(lookInput);
    assert(Angle(looked.headDelta) <= lookSettings.headLimit + 1e-3f);
    assert(Angle(looked.neckDelta) <= lookSettings.neckLimit + 1e-3f);
    assert(Angle(looked.spine1Delta) <= lookSettings.spineLimit + 1e-3f);

    // The filtered target prevents a one-frame target jump from changing the output by a full turn.
    look.Reset();
    lookSettings.halfLife = 0.12f;
    look.SetSettings(lookSettings);
    lookInput.dt = 1.0f / 60.0f;
    lookInput.target = {0, 5, 1.8f};
    const auto first = look.Update(lookInput);
    lookInput.target = {0, -5, 1.8f};
    const auto jumped = look.Update(lookInput);
    assert(Angle(saik::Conjugate(first.headDelta) * jumped.headDelta) < saik::DegToRad(25.0f));

    saik::HandBraceSettings braceSettings;
    braceSettings.halfLife = 0.001f;
    saik::HandBraceSolver brace(braceSettings);
    saik::HandBraceInput braceInput;
    braceInput.wallHit = true;
    braceInput.wall.point = {0.0f, 0.55f, 1.55f};
    braceInput.wall.normal = {0.0f, -1.0f, 0.0f};
    braceInput.shoulder = {-0.25f, 0.0f, 1.55f};
    braceInput.elbow = {-0.25f, 0.35f, 1.45f};
    braceInput.wrist = {-0.25f, 0.68f, 1.45f};
    braceInput.pole = {-1.0f, 0.0f, 0.0f};
    braceInput.speed = 0.1f;
    braceInput.dt = 0.2f;
    const auto braced = brace.Update(braceInput);
    assert(braced.active && braced.weight > 0.9f);
    assert(std::fabs(saik::Dot(braced.ik.end - braceInput.wall.point, braceInput.wall.normal)) < 3e-3f);
    assert(Close(saik::Length(braced.ik.mid - braceInput.shoulder), saik::Length(braceInput.elbow - braceInput.shoulder), 2e-3f));
    assert(Close(saik::Length(braced.ik.end - braced.ik.mid), saik::Length(braceInput.wrist - braceInput.elbow), 2e-3f));
    assert(saik::Dot(braced.ik.mid - braceInput.shoulder, braceInput.pole) > 0.0f);

    saik::SlopeLeanSettings leanSettings;
    leanSettings.halfLife = 0.001f;
    saik::SlopeLeanSolver lean(leanSettings);
    saik::SlopeLeanInput slope;
    slope.dt = 0.2f;
    slope.movementDirection = {0, 1, 0};
    slope.groundNormal = {0, 0.0f, 1.0f};
    const float flat = lean.Update(slope).angle;
    slope.groundNormal = {0, -0.2f, 1.0f};
    const float uphill = lean.Update(slope).angle;
    slope.groundNormal = {0, -0.5f, 1.0f};
    const float steeper = lean.Update(slope).angle;
    assert(uphill > flat && steeper > uphill);
    saik::SlopeLeanSettings badLeanSettings;
    badLeanSettings.response = -10.0f;
    saik::SlopeLeanSolver badLean(badLeanSettings);
    slope.dt = 1000000.0f;
    const auto hugeLean = badLean.Update(slope);
    assert(saik::IsFinite(hugeLean.spineDelta) && std::isfinite(hugeLean.angle));

    saik::CollisionFlinch flinch;
    const saik::FlinchEvent bump{{3, 0, 0}, false, nullptr};
    const auto fired = flinch.Update(&bump, 1.0f / 60.0f);
    assert(fired.amplitude > 0.0f);
    float last = fired.amplitude;
    for (int i = 0; i < 100; ++i) {
        const auto step = flinch.Update(nullptr, 1.0f / 60.0f);
        assert(step.amplitude <= last + 1e-4f);
        last = step.amplitude;
    }
    assert(last < 1e-3f);

    auto wet = saik::MapWeatherSurface({1.0f, 0.0f, 1u, 1u});
    assert((wet.tags & saik::TagWet) != 0u && wet.strideScale < 1.0f && wet.armHunch > 0.0f);
    auto mud = saik::MapWeatherSurface({0.0f, 0.0f, 24u, 25u});
    assert((mud.tags & saik::TagMud) != 0u && mud.massScale > 1.0f);
    auto sand = saik::MapWeatherSurface({0.0f, 0.0f, 28u, 74u});
    assert((sand.tags & saik::TagSand) != 0u && sand.massScale > 1.0f);

    // Fuzz all externally supplied floats; every public result must stay finite.
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> random(-100.0f, 100.0f);
    for (int i = 0; i < 2000; ++i) {
        lookInput.target = {random(rng), random(rng), random(rng)};
        lookInput.dt = random(rng);
        const auto l = look.Update(lookInput);
        assert(Finite(l));
        braceInput.wall.point = {random(rng), random(rng), random(rng)};
        braceInput.wall.normal = {random(rng), random(rng), random(rng)};
        braceInput.dt = random(rng);
        braceInput.speed = random(rng);
        const auto b = brace.Update(braceInput);
        assert(saik::IsFinite(b.ik.mid) && saik::IsFinite(b.ik.end) && saik::IsFinite(b.handDelta));
        slope.groundNormal = {random(rng), random(rng), random(rng)};
        slope.dt = random(rng);
        const auto sl = lean.Update(slope);
        assert(saik::IsFinite(sl.spineDelta) && std::isfinite(sl.angle));
    }
    std::cout << "reaction tests passed\n";
}
