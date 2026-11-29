// Unit and fuzz tests for saik.hpp. Build:
//   g++ -std=c++17 -O2 -Wall -Wextra -I ../include test_saik.cpp minmax_macro_guard.cpp -o test_saik
//   cl /std:c++17 /EHsc /W4 /I ..\include test_saik.cpp minmax_macro_guard.cpp
// Optional argument: RNG seed for the fuzz tests. Exit code 0 = all checks passed.
#include "saik/saik.hpp"

#include <cfloat>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <random>

using saik::Quat;
using saik::Vec3;

// Defined in minmax_macro_guard.cpp (saik.hpp compiled under windows.h-style min/max macros).
saik::FootPlacementResult SaikMacroGuardRun(const saik::FootPlacementSettings& settings,
                                            const saik::FootPlacementInput& in, int frames);
saik::TwoBoneIkResult SaikMacroGuardSolve(const saik::TwoBoneIkInput& in);

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(bool ok, const char* expr, const char* file, int line) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        if (g_failures <= 40) std::printf("FAIL %s:%d: %s\n", file, line, expr);
    }
}

#define CHECK(expr) Check((expr), #expr, __FILE__, __LINE__)

std::mt19937 g_rng(20261129u);

float Uniform(float lo, float hi) {
    std::uniform_real_distribution<float> dist(lo, hi);
    return dist(g_rng);
}

Vec3 RandomVec(float range) { return {Uniform(-range, range), Uniform(-range, range), Uniform(-range, range)}; }

Vec3 RandomUnit() {
    for (;;) {
        const Vec3 v = RandomVec(1.0f);
        const float len = saik::Length(v);
        if (len > 0.1f && len <= 1.0f) return v * (1.0f / len);
    }
}

Quat RandomQuat() {
    for (;;) {
        const Quat q{Uniform(-1.0f, 1.0f), Uniform(-1.0f, 1.0f), Uniform(-1.0f, 1.0f), Uniform(-1.0f, 1.0f)};
        if (saik::Dot(q, q) > 0.01f) return saik::Normalize(q);
    }
}

bool Near(float a, float b, float eps) { return std::fabs(a - b) <= eps; }
bool Near(const Vec3& a, const Vec3& b, float eps) { return saik::Length(a - b) <= eps; }

// Same rotation (q and -q are equal): compare the images of the basis vectors.
bool SameRotation(const Quat& a, const Quat& b, float eps) {
    const Vec3 axes[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    for (const Vec3& v : axes) {
        if (!Near(saik::Rotate(a, v), saik::Rotate(b, v), eps)) return false;
    }
    return true;
}

bool IsUnit(const Quat& q, float eps) { return Near(std::sqrt(saik::Dot(q, q)), 1.0f, eps); }

// ---------------------------------------------------------------------------
void TestQuatBasics() {
    const Quat rz90 = saik::FromAxisAngle({0.0f, 0.0f, 1.0f}, saik::kPi * 0.5f);
    CHECK(Near(saik::Rotate(rz90, {1.0f, 0.0f, 0.0f}), Vec3{0.0f, 1.0f, 0.0f}, 1e-6f));
    CHECK(Near(saik::Rotate(Quat::Identity(), {1.0f, 2.0f, 3.0f}), Vec3{1.0f, 2.0f, 3.0f}, 1e-6f));
    CHECK(Near(saik::AngleOf(rz90), saik::kPi * 0.5f, 1e-5f));
    CHECK(Near(saik::AngleOf(saik::FromAxisAngle({1.0f, 0.0f, 0.0f}, 1e-4f)), 1e-4f, 1e-7f));

    for (int i = 0; i < 5000; ++i) {
        const Quat a = RandomQuat();
        const Quat b = RandomQuat();
        const Vec3 v = RandomVec(3.0f);
        // Composition order: (a * b) v == a (b v)
        CHECK(Near(saik::Rotate(a * b, v), saik::Rotate(a, saik::Rotate(b, v)), 1e-4f));
        // Conjugate is the inverse
        CHECK(Near(saik::Rotate(saik::Conjugate(a), saik::Rotate(a, v)), v, 1e-4f));
        // Rotation preserves length
        CHECK(Near(saik::Length(saik::Rotate(a, v)), saik::Length(v), 1e-4f));

        // FromTo maps the direction exactly
        const Vec3 from = RandomVec(2.0f);
        const Vec3 to = RandomVec(2.0f);
        if (saik::Length(from) > 0.05f && saik::Length(to) > 0.05f) {
            const Quat q = saik::FromTo(from, to);
            CHECK(IsUnit(q, 1e-5f));
            CHECK(Near(saik::Rotate(q, saik::NormalizeOr(from, {})), saik::NormalizeOr(to, {}), 1e-4f));
        }

        // Matrix round trip
        Vec3 c0, c1, c2;
        saik::ToColumns(a, c0, c1, c2);
        CHECK(SameRotation(saik::FromColumns(c0, c1, c2), a, 1e-4f));

        // ClampAngle keeps the axis and limits the angle
        const float limit = Uniform(0.0f, saik::kPi);
        const Quat clamped = saik::ClampAngle(a, limit);
        CHECK(saik::AngleOf(clamped) <= limit + 1e-4f);
        if (saik::AngleOf(a) <= limit) CHECK(SameRotation(clamped, a, 1e-4f));

        // Nlerp endpoints
        CHECK(SameRotation(saik::Nlerp(a, b, 0.0f), a, 1e-5f));
        CHECK(SameRotation(saik::Nlerp(a, b, 1.0f), b, 1e-5f));
        CHECK(SameRotation(saik::Weighted(a, 0.0f), Quat::Identity(), 1e-5f));
        CHECK(SameRotation(saik::Weighted(a, 1.0f), a, 1e-5f));
    }

    // Parallel and anti-parallel FromTo
    const Vec3 x{1.0f, 0.0f, 0.0f};
    CHECK(SameRotation(saik::FromTo(x, x * 3.0f), Quat::Identity(), 1e-6f));
    CHECK(Near(saik::Rotate(saik::FromTo(x, -x), x), -x, 1e-5f));
    CHECK(Near(saik::Rotate(saik::FromTo({0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -1.0f}), {0.0f, 0.0f, 1.0f}),
               Vec3{0.0f, 0.0f, -1.0f}, 1e-5f));
    // Degenerate inputs stay finite
    CHECK(saik::IsFinite(saik::FromTo({}, {})));
    CHECK(saik::IsFinite(saik::Normalize(Quat{0.0f, 0.0f, 0.0f, 0.0f})));
}

// ---------------------------------------------------------------------------
struct Chain {
    Vec3 root, mid, end;
    float l1, l2;
};

Chain RandomBentChain() {
    Chain c;
    c.l1 = Uniform(0.2f, 0.6f);
    c.l2 = Uniform(0.2f, 0.6f);
    c.root = RandomVec(50.0f);
    const Vec3 d1 = RandomUnit();
    c.mid = c.root + d1 * c.l1;
    // second bone not parallel to the first (bent chain)
    Vec3 d2;
    do {
        d2 = RandomUnit();
    } while (std::fabs(saik::Dot(d1, d2)) > 0.95f);
    c.end = c.mid + d2 * c.l2;
    return c;
}

void CheckChainInvariants(const Chain& c, const saik::TwoBoneIkInput& in, const saik::TwoBoneIkResult& r) {
    CHECK(saik::IsFinite(r.mid) && saik::IsFinite(r.end));
    CHECK(saik::IsFinite(r.rootDelta) && saik::IsFinite(r.midDelta));
    CHECK(IsUnit(r.rootDelta, 1e-4f) && IsUnit(r.midDelta, 1e-4f));
    // Bone lengths preserved
    CHECK(Near(saik::Length(r.mid - c.root), c.l1, 2e-4f));
    CHECK(Near(saik::Length(r.end - r.mid), c.l2, 2e-4f));
    // Applying the deltas to the original joints reproduces the solution
    const Vec3 midFromDelta = c.root + saik::Rotate(r.rootDelta, in.mid - c.root);
    const Vec3 endAfterRoot = c.root + saik::Rotate(r.rootDelta, in.end - c.root);
    const Vec3 endFromDelta = midFromDelta + saik::Rotate(r.midDelta, endAfterRoot - midFromDelta);
    CHECK(Near(midFromDelta, r.mid, 2e-4f));
    CHECK(Near(endFromDelta, r.end, 3e-4f));
}

void TestTwoBoneReachable() {
    for (int i = 0; i < 20000; ++i) {
        const Chain c = RandomBentChain();
        const float minReach = std::fabs(c.l1 - c.l2) + 0.02f;
        const float maxReach = (c.l1 + c.l2) * 0.97f;  // below the soft-reach band
        const Vec3 target = c.root + RandomUnit() * Uniform(minReach, maxReach);

        saik::TwoBoneIkInput in;
        in.root = c.root;
        in.mid = c.mid;
        in.end = c.end;
        in.target = target;
        const saik::TwoBoneIkResult r = saik::SolveTwoBoneIk(in);
        CHECK(r.reached);
        CHECK(Near(r.end, target, 3e-4f));
        CheckChainInvariants(c, in, r);
    }
}

void TestTwoBoneUnreachable() {
    for (int i = 0; i < 5000; ++i) {
        const Chain c = RandomBentChain();
        const Vec3 dir = RandomUnit();
        saik::TwoBoneIkInput in;
        in.root = c.root;
        in.mid = c.mid;
        in.end = c.end;
        const float fullLen = c.l1 + c.l2;
        in.target = c.root + dir * (fullLen * Uniform(1.05f, 10.0f));
        const saik::TwoBoneIkResult r = saik::SolveTwoBoneIk(in);
        CHECK(!r.reached);
        // Extended toward the target, inside the soft band, never past maxExtension
        CHECK(Near(saik::NormalizeOr(r.end - c.root, {}), dir, 1e-4f));
        CHECK(saik::Length(r.end - c.root) <= fullLen * 0.999f + 1e-4f);
        CHECK(saik::Length(r.end - c.root) >= fullLen * (0.999f - 0.02f) - 1e-4f);
        CheckChainInvariants(c, in, r);

        // Very far target: fully (99.9%) extended
        in.target = c.root + dir * (fullLen * 5.0f);
        const saik::TwoBoneIkResult far = saik::SolveTwoBoneIk(in);
        CHECK(Near(far.end, c.root + dir * (fullLen * 0.999f), 3e-4f));
        CheckChainInvariants(c, in, far);

        // Target at the root itself: finite, folded to the minimum reach
        in.target = c.root;
        const saik::TwoBoneIkResult folded = saik::SolveTwoBoneIk(in);
        CHECK(!folded.reached);
        CHECK(saik::Length(folded.end - c.root) >= std::fabs(c.l1 - c.l2) - 1e-4f);
        CheckChainInvariants(c, in, folded);
    }
}

void TestTwoBoneIdentityWhenTargetIsEnd() {
    for (int i = 0; i < 5000; ++i) {
        const Chain c = RandomBentChain();
        if (saik::Length(c.end - c.root) > (c.l1 + c.l2) * 0.995f) continue;  // beyond maxExtension
        if (saik::Length(c.end - c.root) < std::fabs(c.l1 - c.l2) + 0.01f) continue;
        saik::TwoBoneIkInput in;
        in.root = c.root;
        in.mid = c.mid;
        in.end = c.end;
        in.target = c.end;
        in.pole = RandomUnit();  // pole must not disturb a clearly bent chain
        const saik::TwoBoneIkResult r = saik::SolveTwoBoneIk(in);
        const float bend = saik::Length(saik::RejectFrom(c.mid - c.root, saik::NormalizeOr(c.end - c.root, {}))) / c.l1;
        if (bend > 0.05f) {
            CHECK(Near(r.mid, c.mid, 3e-4f));
            CHECK(saik::AngleOf(r.rootDelta) < 2e-3f);
            CHECK(saik::AngleOf(r.midDelta) < 2e-3f);
        }
        CHECK(Near(r.end, c.end, 3e-4f));
    }
}

void TestTwoBoneKeepsBendSide() {
    for (int i = 0; i < 5000; ++i) {
        const Chain c = RandomBentChain();
        const Vec3 animDir = saik::NormalizeOr(c.end - c.root, {});
        const Vec3 animBend = saik::NormalizeOr(saik::RejectFrom(c.mid - c.root, animDir), {});
        if (saik::Length(saik::RejectFrom(c.mid - c.root, animDir)) / c.l1 < 0.2f) continue;
        // Leg-like reach only: on almost fully folded chains (reach < ~20% of the
        // length) a 5 cm move swings the chain direction by 40-60 degrees and the
        // knee side is legitimately re-derived; invariants are still covered by
        // the other tests.
        if (saik::Length(c.end - c.root) < 0.5f * (c.l1 + c.l2)) continue;
        // small target move, like a foot correction
        saik::TwoBoneIkInput in;
        in.root = c.root;
        in.mid = c.mid;
        in.end = c.end;
        in.target = c.end + RandomVec(0.05f);
        const saik::TwoBoneIkResult r = saik::SolveTwoBoneIk(in);
        const Vec3 newDir = saik::NormalizeOr(r.end - c.root, {});
        const Vec3 newBend = saik::NormalizeOr(saik::RejectFrom(r.mid - c.root, newDir), {});
        CHECK(saik::Dot(newBend, animBend) > 0.8f);
    }
}

void TestTwoBoneStraightChainUsesPole() {
    for (int i = 0; i < 2000; ++i) {
        const float l1 = Uniform(0.3f, 0.5f);
        const float l2 = Uniform(0.3f, 0.5f);
        const Vec3 root = RandomVec(20.0f);
        const Vec3 down = RandomUnit();
        saik::TwoBoneIkInput in;
        in.root = root;
        in.mid = root + down * l1;
        in.end = root + down * (l1 + l2);  // perfectly straight
        in.target = root + down * ((l1 + l2) * 0.8f);
        const Vec3 forward = saik::AnyPerpendicular(down);
        in.pole = forward;
        const saik::TwoBoneIkResult r = saik::SolveTwoBoneIk(in);
        CHECK(Near(r.end, in.target, 3e-4f));
        CHECK(saik::Dot(r.mid - root, forward) > 0.05f);  // knee bends toward the pole
        Chain c{root, in.mid, in.end, l1, l2};
        CheckChainInvariants(c, in, r);

        in.pole = {};  // no pole: still valid, any bend direction
        const saik::TwoBoneIkResult noPole = saik::SolveTwoBoneIk(in);
        CHECK(Near(noPole.end, in.target, 3e-4f));
        CheckChainInvariants(c, in, noPole);
    }
}

void TestTwoBoneDegenerate() {
    saik::TwoBoneIkInput in;
    in.root = {1.0f, 2.0f, 3.0f};
    in.mid = in.root;  // zero-length upper bone
    in.end = {1.0f, 2.0f, 2.5f};
    in.target = {5.0f, 5.0f, 5.0f};
    const saik::TwoBoneIkResult r = saik::SolveTwoBoneIk(in);
    CHECK(!r.reached);
    CHECK(Near(r.end, in.end, 0.0f) && Near(r.mid, in.mid, 0.0f));
    CHECK(SameRotation(r.rootDelta, Quat::Identity(), 0.0f));

    for (int i = 0; i < 2000; ++i) {
        saik::TwoBoneIkInput junk;
        junk.root = RandomVec(1.0f);
        junk.mid = Uniform(0.0f, 1.0f) < 0.3f ? junk.root : RandomVec(1.0f);
        junk.end = Uniform(0.0f, 1.0f) < 0.3f ? junk.mid : RandomVec(1.0f);
        junk.target = Uniform(0.0f, 1.0f) < 0.3f ? junk.root : RandomVec(3.0f);
        junk.pole = Uniform(0.0f, 1.0f) < 0.5f ? Vec3{} : RandomVec(1.0f);
        junk.poleWeight = Uniform(-1.0f, 2.0f);
        junk.maxExtension = Uniform(-1.0f, 2.0f);
        const saik::TwoBoneIkResult jr = saik::SolveTwoBoneIk(junk);
        CHECK(saik::IsFinite(jr.mid) && saik::IsFinite(jr.end));
        CHECK(saik::IsFinite(jr.rootDelta) && saik::IsFinite(jr.midDelta));
    }
}

// ---------------------------------------------------------------------------
void TestSpring() {
    saik::Spring s;
    float previous = 0.0f;
    bool monotonic = true;
    bool overshoot = false;
    for (int i = 0; i < 600; ++i) {
        const float v = s.Update(1.0f, 0.1f, 1.0f / 60.0f);
        if (v < previous - 1e-6f) monotonic = false;
        if (v > 1.0f + 1e-6f) overshoot = true;
        previous = v;
    }
    CHECK(monotonic);
    CHECK(!overshoot);
    CHECK(Near(s.value, 1.0f, 1e-4f));

    saik::Spring big;
    big.Update(5.0f, 0.1f, 10.0f);  // huge dt: stable, lands on the goal
    CHECK(Near(big.value, 5.0f, 1e-3f));
    const float before = big.value;
    big.Update(-3.0f, 0.1f, 0.0f);  // zero dt: unchanged
    CHECK(Near(big.value, before, 0.0f));
    big.Update(-3.0f, 0.0f, 0.016f);  // zero halflife: snap
    CHECK(Near(big.value, -3.0f, 0.0f));
}

// ---------------------------------------------------------------------------
// A standing ped: hips 1 m above the ground, Z up, knees bent slightly forward (+Y).
struct Stance {
    saik::LegInput left;
    saik::LegInput right;
};

Stance MakeStance(float groundZ, float ankleHeight) {
    Stance s;
    const float ankleZ = groundZ + ankleHeight;
    s.left.hip = {-0.1f, 0.0f, groundZ + 0.95f};
    s.left.knee = {-0.1f, 0.06f, groundZ + 0.52f};
    s.left.ankle = {-0.1f, 0.0f, ankleZ};
    s.right = s.left;
    s.right.hip.x = s.right.knee.x = s.right.ankle.x = 0.1f;
    return s;
}

saik::FootPlacementResult RunFrames(saik::FootPlacement& fp, const saik::FootPlacementInput& in, int frames) {
    saik::FootPlacementResult r;
    for (int i = 0; i < frames; ++i) r = fp.Update(in);
    return r;
}

void TestFootPlacementFlat() {
    saik::FootPlacement fp;
    const float ankleH = fp.Settings().ankleHeight;
    Stance st = MakeStance(10.0f, ankleH);
    st.left.groundHit = st.right.groundHit = true;
    st.left.groundPoint = {-0.1f, 0.0f, 10.0f};
    st.right.groundPoint = {0.1f, 0.0f, 10.0f};

    saik::FootPlacementInput in;
    in.left = st.left;
    in.right = st.right;
    in.animGroundHeight = 10.0f;
    in.kneeForward = {0.0f, 1.0f, 0.0f};
    const saik::FootPlacementResult r = RunFrames(fp, in, 120);
    CHECK(Near(r.pelvisOffset, 0.0f, 1e-5f));
    CHECK(Near(r.left.ik.end, st.left.ankle, 3e-4f));
    CHECK(Near(r.right.ik.end, st.right.ankle, 3e-4f));
    CHECK(Near(r.left.ik.mid, st.left.knee, 3e-4f));
    CHECK(saik::AngleOf(r.left.ik.rootDelta) < 2e-3f && saik::AngleOf(r.left.ik.midDelta) < 2e-3f);
    CHECK(saik::AngleOf(r.left.footDelta) < 1e-4f && saik::AngleOf(r.right.footDelta) < 1e-4f);
}

void TestFootPlacementStepUpAndDown() {
    const Vec3 up{0.0f, 0.0f, 1.0f};
    {
        saik::FootPlacement fp;
        const float ankleH = fp.Settings().ankleHeight;
        Stance st = MakeStance(0.0f, ankleH);
        st.left.groundHit = st.right.groundHit = true;
        st.left.groundPoint = {-0.1f, 0.0f, 0.15f};  // left foot on a 15 cm curb
        st.right.groundPoint = {0.1f, 0.0f, 0.0f};
        saik::FootPlacementInput in;
        in.left = st.left;
        in.right = st.right;
        in.kneeForward = {0.0f, 1.0f, 0.0f};
        const saik::FootPlacementResult r = RunFrames(fp, in, 180);
        CHECK(Near(r.pelvisOffset, 0.0f, 1e-4f));
        CHECK(Near(r.left.ik.end, st.left.ankle + up * 0.15f, 5e-4f));
        CHECK(Near(r.right.ik.end, st.right.ankle, 5e-4f));
        CHECK(r.left.ik.reached && r.right.ik.reached);
        CHECK(r.left.ik.mid.y > st.left.knee.y);  // knee bends further forward, not backward
    }
    {
        saik::FootPlacement fp;
        const float ankleH = fp.Settings().ankleHeight;
        Stance st = MakeStance(0.0f, ankleH);
        st.left.groundHit = st.right.groundHit = true;
        st.left.groundPoint = {-0.1f, 0.0f, -0.20f};  // left foot over a 20 cm drop
        st.right.groundPoint = {0.1f, 0.0f, 0.0f};
        saik::FootPlacementInput in;
        in.left = st.left;
        in.right = st.right;
        in.kneeForward = {0.0f, 1.0f, 0.0f};
        const saik::FootPlacementResult r = RunFrames(fp, in, 180);
        CHECK(Near(r.pelvisOffset, -0.20f, 1e-4f));
        CHECK(Near(r.left.ik.end, st.left.ankle - up * 0.20f, 5e-4f));
        CHECK(Near(r.right.ik.end, st.right.ankle, 5e-4f));  // planted foot stays put
        CHECK(r.left.ik.reached && r.right.ik.reached);
    }
    {
        saik::FootPlacement fp;
        const saik::FootPlacementSettings& cfg = fp.Settings();
        Stance st = MakeStance(0.0f, cfg.ankleHeight);
        st.left.groundHit = st.right.groundHit = true;
        st.left.groundPoint = {-0.1f, 0.0f, -2.0f};  // cliff: clamped
        st.right.groundPoint = {0.1f, 0.0f, 3.0f};   // wall: clamped
        saik::FootPlacementInput in;
        in.left = st.left;
        in.right = st.right;
        const saik::FootPlacementResult r = RunFrames(fp, in, 180);
        CHECK(Near(r.pelvisOffset, -cfg.maxPelvisDrop, 1e-4f));
        CHECK(Near(r.left.ankleOffset, -cfg.maxStepDown, 1e-4f));
        CHECK(Near(r.right.ankleOffset, cfg.maxStepUp, 1e-4f));
        CHECK(saik::IsFinite(r.left.ik.end) && saik::IsFinite(r.right.ik.end));
    }
}

void TestFootTilt() {
    const Vec3 up{0.0f, 0.0f, 1.0f};
    const Vec3 slope20 = saik::Rotate(saik::FromAxisAngle({1.0f, 0.0f, 0.0f}, saik::DegToRad(20.0f)), up);
    const Vec3 slope60 = saik::Rotate(saik::FromAxisAngle({1.0f, 0.0f, 0.0f}, saik::DegToRad(60.0f)), up);

    saik::FootPlacement fp;
    const float ankleH = fp.Settings().ankleHeight;
    Stance st = MakeStance(0.0f, ankleH);
    st.left.groundHit = st.right.groundHit = true;
    st.left.groundPoint = {-0.1f, 0.0f, 0.0f};
    st.right.groundPoint = {0.1f, 0.0f, 0.0f};
    st.left.groundNormal = slope20;
    st.right.groundNormal = slope60;
    saik::FootPlacementInput in;
    in.left = st.left;
    in.right = st.right;
    saik::FootPlacementResult r = RunFrames(fp, in, 240);
    CHECK(Near(saik::AngleOf(r.left.footDelta), saik::DegToRad(20.0f), 1e-3f));
    CHECK(Near(saik::AngleOf(r.right.footDelta), fp.Settings().maxFootTilt, 1e-3f));
    CHECK(Near(saik::Rotate(r.left.footDelta, up), slope20, 2e-3f));

    // Foot in the air (swing phase): no alignment
    in.left.ankle = in.left.ankle + up * 0.35f;
    in.left.knee = in.left.knee + up * 0.2f;
    r = RunFrames(fp, in, 240);
    CHECK(saik::AngleOf(r.left.footDelta) < 1e-3f);

    // Master weight 0: everything fades out
    in.weight = 0.0f;
    r = RunFrames(fp, in, 240);
    CHECK(saik::AngleOf(r.right.footDelta) < 1e-3f);
    CHECK(Near(r.pelvisOffset, 0.0f, 1e-4f));
}

void TestFootPlacementReset() {
    saik::FootPlacement fp;
    Stance st = MakeStance(0.0f, fp.Settings().ankleHeight);
    st.left.groundHit = st.right.groundHit = true;
    st.left.groundPoint = {-0.1f, 0.0f, -0.3f};
    st.right.groundPoint = {0.1f, 0.0f, -0.3f};
    saik::FootPlacementInput in;
    in.left = st.left;
    in.right = st.right;
    saik::FootPlacementResult r = RunFrames(fp, in, 120);
    CHECK(r.pelvisOffset < -0.25f);
    fp.Reset();
    in.weight = 0.0f;
    r = fp.Update(in);
    CHECK(Near(r.pelvisOffset, 0.0f, 1e-6f));
}

void TestFootPlacementFuzz() {
    saik::FootPlacement fp;
    for (int i = 0; i < 20000; ++i) {
        saik::FootPlacementInput in;
        saik::LegInput* legs[2] = {&in.left, &in.right};
        for (saik::LegInput* leg : legs) {
            leg->hip = RandomVec(2.0f);
            leg->knee = Uniform(0.0f, 1.0f) < 0.1f ? leg->hip : RandomVec(2.0f);
            leg->ankle = Uniform(0.0f, 1.0f) < 0.1f ? leg->knee : RandomVec(2.0f);
            leg->groundHit = Uniform(0.0f, 1.0f) < 0.7f;
            leg->groundPoint = RandomVec(3.0f);
            leg->groundNormal = Uniform(0.0f, 1.0f) < 0.1f ? Vec3{} : RandomVec(1.0f);
        }
        in.animGroundHeight = Uniform(-2.0f, 2.0f);
        in.up = Uniform(0.0f, 1.0f) < 0.05f ? Vec3{} : Vec3{0.0f, 0.0f, 1.0f};
        in.kneeForward = RandomVec(1.0f);
        in.weight = Uniform(-0.5f, 1.5f);
        in.dt = Uniform(0.0f, 1.0f) < 0.05f ? Uniform(-1.0f, 10.0f) : Uniform(0.0f, 0.05f);
        const saik::FootPlacementResult r = fp.Update(in);
        CHECK(std::isfinite(r.pelvisOffset));
        CHECK(saik::IsFinite(r.left.ik.end) && saik::IsFinite(r.right.ik.end));
        CHECK(saik::IsFinite(r.left.ik.mid) && saik::IsFinite(r.right.ik.mid));
        CHECK(saik::IsFinite(r.left.footDelta) && saik::IsFinite(r.right.footDelta));
        CHECK(IsUnit(r.left.footDelta, 1e-4f) && IsUnit(r.right.footDelta, 1e-4f));
    }
}

// ---------------------------------------------------------------------------
// End to end: forward kinematics of a pelvis -> thigh -> calf -> foot hierarchy.
// Runs the solver, writes local rotations back with ToLocal, re-runs FK and
// checks that the skeleton really lands where the solver said.
struct Bone {
    Quat local;    // rotation relative to the parent
    Vec3 offset;   // joint position in the parent's frame
};

struct LegFk {
    Vec3 hip, knee, ankle;
    Quat thigh, calf, foot;
};

LegFk Forward(const Vec3& pelvisPos, const Quat& pelvisRot, const Bone& thigh, const Bone& calf, const Bone& foot) {
    LegFk fk;
    fk.hip = pelvisPos + saik::Rotate(pelvisRot, thigh.offset);
    fk.thigh = saik::Normalize(pelvisRot * thigh.local);
    fk.knee = fk.hip + saik::Rotate(fk.thigh, calf.offset);
    fk.calf = saik::Normalize(fk.thigh * calf.local);
    fk.ankle = fk.knee + saik::Rotate(fk.calf, foot.offset);
    fk.foot = saik::Normalize(fk.calf * foot.local);
    return fk;
}

void TestEndToEndForwardKinematics() {
    const Vec3 up{0.0f, 0.0f, 1.0f};
    int solved = 0;
    int reached = 0;
    for (int i = 0; i < 5000; ++i) {
        const Vec3 pelvisPos = Vec3{Uniform(-100.0f, 100.0f), Uniform(-100.0f, 100.0f), Uniform(0.5f, 50.0f)};
        const Quat pelvisRot = saik::FromAxisAngle(up, Uniform(-saik::kPi, saik::kPi));
        Bone thigh{RandomQuat(), {Uniform(-0.15f, 0.15f), Uniform(-0.05f, 0.05f), Uniform(-0.1f, 0.0f)}};
        Bone calf{RandomQuat(), {Uniform(-0.02f, 0.02f), Uniform(-0.02f, 0.02f), Uniform(0.35f, 0.5f)}};
        Bone foot{RandomQuat(), {Uniform(-0.02f, 0.02f), Uniform(-0.02f, 0.02f), Uniform(0.35f, 0.5f)}};
        const LegFk before = Forward(pelvisPos, pelvisRot, thigh, calf, foot);

        const float l1 = saik::Length(before.knee - before.hip);
        const float l2 = saik::Length(before.ankle - before.knee);
        const float reach = saik::Length(before.ankle - before.hip);
        if (reach > (l1 + l2) * 0.97f || reach < std::fabs(l1 - l2) + 0.1f) continue;

        saik::FootPlacementSettings cfg;
        cfg.footHalflife = 0.0f;  // snap so a single update is the converged answer
        cfg.pelvisHalflife = 0.0f;
        cfg.tiltHalflife = 0.0f;
        saik::FootPlacement fp(cfg);

        const float animGround = before.ankle.z - cfg.ankleHeight;
        saik::FootPlacementInput in;
        in.left.hip = before.hip;
        in.left.knee = before.knee;
        in.left.ankle = before.ankle;
        in.left.groundHit = true;
        in.left.groundPoint = {before.ankle.x, before.ankle.y, animGround + Uniform(-0.12f, 0.12f)};
        in.left.groundNormal = saik::Rotate(saik::FromAxisAngle(RandomUnit(), Uniform(0.0f, 0.5f)), up);
        in.right = in.left;  // same leg twice is fine for this test
        in.right.groundHit = false;
        in.animGroundHeight = animGround;
        const saik::FootPlacementResult r = fp.Update(in);

        saik::LegWorldRotations pose{pelvisRot, before.thigh, before.calf, before.foot};
        const saik::LegLocalRotations local = saik::ToLocal(pose, r.left);
        const Vec3 newPelvisPos = pelvisPos + up * r.pelvisOffset;
        const LegFk after = Forward(newPelvisPos, pelvisRot, Bone{local.thigh, thigh.offset},
                                    Bone{local.calf, calf.offset}, Bone{local.foot, foot.offset});

        CHECK(Near(after.hip, before.hip + up * r.pelvisOffset, 2e-4f));
        CHECK(Near(after.knee, r.left.ik.mid, 5e-4f));
        CHECK(Near(after.ankle, r.left.ik.end, 7e-4f));
        // Random leg orientations can push a raised target out of reach; only
        // reachable targets must land exactly (unreachable ones are covered above).
        ++solved;
        if (r.left.ik.reached) {
            ++reached;
            CHECK(Near(after.ankle, before.ankle + up * r.left.ankleOffset, 7e-4f));
        }
        CHECK(SameRotation(after.foot, saik::Normalize(r.left.footDelta * before.foot), 1e-3f));
    }
    CHECK(solved > 1000);
    CHECK(reached > solved * 9 / 10);
}


// ---------------------------------------------------------------------------
// Soft reach: sweeping the target through max reach must be monotonic,
// continuous and free of slope jumps (no knee pop), and must not move a chain
// whose animated pose is already inside the soft band.
void TestSoftReach() {
    for (int i = 0; i < 300; ++i) {
        // Root near the origin: the slope check differentiates positions every
        // ~0.1 mm, so far-from-origin floats would only measure rounding noise.
        Chain c = RandomBentChain();
        const Vec3 shift = RandomVec(1.0f) - c.root;
        c.root += shift;
        c.mid += shift;
        c.end += shift;
        const float fullLen = c.l1 + c.l2;
        const Vec3 dir = RandomUnit();
        saik::TwoBoneIkInput in;
        in.root = c.root;
        in.mid = c.mid;
        in.end = c.end;
        const int steps = 2000;
        const float startDist = fullLen * 0.80f;
        const float endDist = fullLen * 1.30f;
        const float step = (endDist - startDist) / static_cast<float>(steps);
        float prevDist = -1.0f;
        float prevSlope = 1.0f;
        bool monotonic = true;
        bool bounded = true;
        bool smooth = true;
        for (int k = 0; k <= steps; ++k) {
            const float t = startDist + step * static_cast<float>(k);
            in.target = c.root + dir * t;
            const saik::TwoBoneIkResult r = saik::SolveTwoBoneIk(in);
            const float d = saik::Length(r.end - c.root);
            if (d > fullLen * 0.999f + 1e-4f) bounded = false;
            if (prevDist >= 0.0f) {
                if (d < prevDist - 2e-5f) monotonic = false;
                const float slope = (d - prevDist) / step;
                if (std::fabs(slope - prevSlope) > 0.08f) smooth = false;
                prevSlope = slope;
            }
            prevDist = d;
        }
        CHECK(monotonic);
        CHECK(bounded);
        CHECK(smooth);
    }

    // An animated chain that is already almost straight (inside the soft band)
    // must stay exactly where the animation put it.
    for (int i = 0; i < 2000; ++i) {
        const float l1 = Uniform(0.3f, 0.5f);
        const float l2 = Uniform(0.3f, 0.5f);
        const Vec3 root = RandomVec(20.0f);
        const Vec3 dir = RandomUnit();
        const Vec3 side = saik::AnyPerpendicular(dir);
        const float reach = (l1 + l2) * Uniform(0.982f, 0.998f);
        const float cosA = (l1 * l1 + reach * reach - l2 * l2) / (2.0f * l1 * reach);
        const float sinA = std::sqrt(std::max(0.0f, 1.0f - cosA * cosA));
        saik::TwoBoneIkInput in;
        in.root = root;
        in.mid = root + dir * (l1 * cosA) + side * (l1 * sinA);
        in.end = root + dir * reach;
        in.target = in.end;
        const saik::TwoBoneIkResult r = saik::SolveTwoBoneIk(in);
        CHECK(Near(r.end, in.end, 3e-4f));
        CHECK(Near(r.mid, in.mid, 3e-4f));
    }
}

// ---------------------------------------------------------------------------
void TestRobustness() {
    const float inf = std::numeric_limits<float>::infinity();
    const float qnan = std::numeric_limits<float>::quiet_NaN();

    // Spring: absurd but finite or non-finite arguments never produce NaN
    saik::Spring s;
    CHECK(std::isfinite(s.Update(1.0f, 0.1f, FLT_MAX)));
    CHECK(Near(s.value, 1.0f, 1e-6f));
    CHECK(std::isfinite(s.Update(inf, 0.1f, 0.016f)));
    CHECK(std::isfinite(s.Update(qnan, 0.1f, 0.016f)));
    CHECK(std::isfinite(s.Update(2.0f, qnan, 0.016f)));
    CHECK(std::isfinite(s.Update(2.0f, 0.1f, qnan)));
    CHECK(std::isfinite(s.Update(2.0f, 0.1f, inf)));
    CHECK(std::isfinite(s.Update(2.0f, FLT_MAX, 0.016f)));
    s.value = qnan;  // poisoned state recovers
    CHECK(std::isfinite(s.Update(3.0f, 0.1f, 0.016f)));
    s.value = qnan;  // ... even when the same call also has invalid input
    CHECK(std::isfinite(s.Update(qnan, 0.1f, 0.1f)));
    s.value = qnan;
    s.velocity = inf;
    CHECK(std::isfinite(s.Update(1.0f, 0.1f, qnan)));
    CHECK(std::isfinite(s.velocity));

    // Normalization of non-finite / huge vectors
    CHECK(saik::IsFinite(saik::NormalizeOr(Vec3{FLT_MAX, FLT_MAX, 0.0f}, Vec3{0.0f, 0.0f, 1.0f})));
    CHECK(Near(saik::NormalizeOr(Vec3{inf, 0.0f, 0.0f}, Vec3{0.0f, 0.0f, 1.0f}), Vec3{0.0f, 0.0f, 1.0f}, 0.0f));
    CHECK(Near(saik::NormalizeOr(Vec3{qnan, 0.0f, 0.0f}, Vec3{0.0f, 1.0f, 0.0f}), Vec3{0.0f, 1.0f, 0.0f}, 0.0f));
    CHECK(saik::IsFinite(saik::Normalize(Quat{inf, 0.0f, 0.0f, 1.0f})));
    CHECK(saik::IsFinite(saik::Normalize(Quat{qnan, qnan, qnan, qnan})));
    CHECK(Near(saik::Saturate(qnan), 0.0f, 0.0f));

    // Two-bone IK with non-finite input: identity deltas
    saik::TwoBoneIkInput in;
    in.root = {0.0f, 0.0f, 1.0f};
    in.mid = {0.0f, 0.05f, 0.55f};
    in.end = {0.0f, 0.0f, 0.1f};
    in.target = {qnan, 0.0f, 0.0f};
    saik::TwoBoneIkResult r = saik::SolveTwoBoneIk(in);
    CHECK(SameRotation(r.rootDelta, Quat::Identity(), 0.0f) && SameRotation(r.midDelta, Quat::Identity(), 0.0f));
    CHECK(Near(r.end, in.end, 0.0f));
    in.target = {0.0f, 0.0f, 0.2f};
    in.pole = {inf, 0.0f, 0.0f};
    in.poleWeight = qnan;
    in.maxExtension = qnan;
    in.softness = inf;
    r = saik::SolveTwoBoneIk(in);
    CHECK(saik::IsFinite(r.end) && saik::IsFinite(r.mid) && saik::IsFinite(r.rootDelta) && saik::IsFinite(r.midDelta));
    CHECK(Near(r.end, in.target, 3e-4f));

    // Finite but extreme coordinates overflow in differences: no NaN, no change
    saik::TwoBoneIkInput huge;
    huge.root = {FLT_MAX, 0.0f, 0.0f};
    huge.mid = {-FLT_MAX, 0.0f, 0.0f};
    huge.end = {-FLT_MAX, 1.0f, 0.0f};
    huge.target = {FLT_MAX, 2.0f, 0.0f};
    const saik::TwoBoneIkResult hr = saik::SolveTwoBoneIk(huge);
    CHECK(saik::IsFinite(hr.mid) && saik::IsFinite(hr.end));
    CHECK(SameRotation(hr.rootDelta, Quat::Identity(), 0.0f) && SameRotation(hr.midDelta, Quat::Identity(), 0.0f));
    // (uniform_real_distribution needs b - a <= FLT_MAX, hence half range;
    // differences of such values still overflow, which is the point.)
    const float halfMax = 0.5f * FLT_MAX;
    for (int i = 0; i < 2000; ++i) {
        saik::TwoBoneIkInput big;
        big.root = RandomVec(halfMax);
        big.mid = RandomVec(halfMax);
        big.end = RandomVec(halfMax);
        big.target = RandomVec(halfMax);
        big.pole = RandomVec(halfMax);
        CHECK(saik::IsFinite(big.root) && saik::IsFinite(big.mid) && saik::IsFinite(big.end));
        const saik::TwoBoneIkResult br = saik::SolveTwoBoneIk(big);
        CHECK(saik::IsFinite(br.rootDelta) && saik::IsFinite(br.midDelta));
        CHECK(saik::IsFinite(br.mid) && saik::IsFinite(br.end));
    }

    // Foot placement: downward / steep normals never tilt the foot
    saik::FootPlacement fp;
    Stance st = MakeStance(0.0f, fp.Settings().ankleHeight);
    st.left.groundHit = st.right.groundHit = true;
    st.left.groundPoint = {-0.1f, 0.0f, 0.0f};
    st.right.groundPoint = {0.1f, 0.0f, 0.0f};
    st.left.groundNormal = {0.0f, 0.0f, -1.0f};
    st.right.groundNormal = saik::NormalizeOr(Vec3{1.0f, 0.0f, 0.1f}, {});  // ~84 deg wall
    saik::FootPlacementInput fin;
    fin.left = st.left;
    fin.right = st.right;
    saik::FootPlacementResult fr = RunFrames(fp, fin, 120);
    CHECK(saik::AngleOf(fr.left.footDelta) < 1e-4f);
    CHECK(saik::AngleOf(fr.right.footDelta) < 1e-4f);

    // Foot placement: NaN everywhere stays finite and becomes a no-op
    fin.left.hip = {qnan, qnan, qnan};
    fin.right.groundPoint = {inf, 0.0f, 0.0f};
    fin.animGroundHeight = qnan;
    fin.up = {qnan, 0.0f, 0.0f};
    fin.weight = qnan;
    fin.dt = FLT_MAX;
    fr = fp.Update(fin);
    CHECK(std::isfinite(fr.pelvisOffset));
    CHECK(saik::IsFinite(fr.left.ik.rootDelta) && saik::IsFinite(fr.left.ik.midDelta));
    CHECK(saik::IsFinite(fr.right.ik.end) && saik::IsFinite(fr.right.footDelta));
}

// ---------------------------------------------------------------------------
// ApplyToWorld must implement exactly the documented equations.
void TestApplyToWorld() {
    for (int i = 0; i < 5000; ++i) {
        saik::LegWorldRotations pose{RandomQuat(), RandomQuat(), RandomQuat(), RandomQuat()};
        saik::LegResult leg;
        leg.ik.rootDelta = RandomQuat();
        leg.ik.midDelta = RandomQuat();
        leg.footDelta = RandomQuat();
        const saik::LegWorldRotations w = saik::ApplyToWorld(pose, leg);
        CHECK(SameRotation(w.parent, pose.parent, 1e-5f));
        CHECK(SameRotation(w.thigh, leg.ik.rootDelta * pose.thigh, 1e-4f));
        CHECK(SameRotation(w.calf, leg.ik.midDelta * leg.ik.rootDelta * pose.calf, 1e-4f));
        CHECK(SameRotation(w.foot, leg.footDelta * pose.foot, 1e-4f));
        // ToLocal re-composes to the same world rotations
        const saik::LegLocalRotations l = saik::ToLocal(pose, leg);
        CHECK(SameRotation(pose.parent * l.thigh, w.thigh, 1e-4f));
        CHECK(SameRotation(pose.parent * l.thigh * l.calf, w.calf, 1e-4f));
        CHECK(SameRotation(pose.parent * l.thigh * l.calf * l.foot, w.foot, 1e-4f));
    }
}

// ---------------------------------------------------------------------------
// Broken config values (NaN, inf, negative limits) are replaced by defaults, so
// they can never produce NaN poses or inverted std::clamp bounds (UB, and an
// assertion in MSVC debug builds).
void TestSettingsSanitized() {
    const float inf = std::numeric_limits<float>::infinity();
    const float qnan = std::numeric_limits<float>::quiet_NaN();
    const saik::FootPlacementSettings d{};
    const float bad[] = {qnan, inf, -inf, -1.0f};
    for (const float b : bad) {
        saik::FootPlacementSettings s;
        s.maxStepUp = s.maxStepDown = s.maxPelvisDrop = s.maxPelvisRaise = b;
        s.maxFootTilt = s.ankleHeight = s.swingLiftStart = s.swingLiftEnd = b;
        s.footHalflife = s.pelvisHalflife = s.tiltHalflife = b;
        s.maxExtension = s.reachSoftness = s.minGroundCos = b;
        saik::FootPlacement fp(s);
        const saik::FootPlacementSettings& g = fp.Settings();
        CHECK(g.maxStepUp == d.maxStepUp && g.maxStepDown == d.maxStepDown);
        CHECK(g.maxPelvisDrop == d.maxPelvisDrop && g.maxPelvisRaise == d.maxPelvisRaise);
        CHECK(g.maxFootTilt == d.maxFootTilt && g.ankleHeight == d.ankleHeight);
        CHECK(g.footHalflife == d.footHalflife && g.pelvisHalflife == d.pelvisHalflife);
        CHECK(g.tiltHalflife == d.tiltHalflife);
        CHECK(std::isfinite(g.swingLiftStart) && std::isfinite(g.swingLiftEnd));
        CHECK(std::isfinite(g.maxExtension) && std::isfinite(g.reachSoftness));
        CHECK(g.minGroundCos >= -1.0f && g.minGroundCos <= 1.0f);

        // Cliff under one foot, wall under the other, tilted ground: still finite and inside the default limits.
        Stance st = MakeStance(0.0f, g.ankleHeight);
        st.left.groundHit = st.right.groundHit = true;
        st.left.groundPoint = {-0.1f, 0.0f, -2.0f};
        st.right.groundPoint = {0.1f, 0.0f, 3.0f};
        st.left.groundNormal = saik::NormalizeOr(Vec3{0.3f, 0.0f, 1.0f}, Vec3{0.0f, 0.0f, 1.0f});
        saik::FootPlacementInput in;
        in.left = st.left;
        in.right = st.right;
        in.kneeForward = {0.0f, 1.0f, 0.0f};
        const saik::FootPlacementResult r = RunFrames(fp, in, 120);
        CHECK(std::isfinite(r.pelvisOffset));
        CHECK(r.pelvisOffset >= -d.maxPelvisDrop - 1e-4f && r.pelvisOffset <= d.maxPelvisRaise + 1e-4f);
        CHECK(std::isfinite(r.left.ankleOffset) && std::isfinite(r.right.ankleOffset));
        CHECK(saik::IsFinite(r.left.ik.mid) && saik::IsFinite(r.left.ik.end));
        CHECK(saik::IsFinite(r.right.ik.mid) && saik::IsFinite(r.right.ik.end));
        CHECK(IsUnit(r.left.footDelta, 1e-4f) && IsUnit(r.right.footDelta, 1e-4f));
    }
    {
        // Negative drop larger than the raise: inverted clamp bounds without sanitizing.
        saik::FootPlacementSettings s;
        s.maxPelvisDrop = -0.5f;
        s.maxPelvisRaise = 0.1f;
        s.maxStepDown = -0.3f;
        s.maxStepUp = 0.2f;
        saik::FootPlacement fp;
        fp.SetSettings(s);
        CHECK(fp.Settings().maxPelvisDrop == d.maxPelvisDrop);
        CHECK(fp.Settings().maxPelvisRaise == 0.1f);
        CHECK(fp.Settings().maxStepDown == d.maxStepDown);
        CHECK(fp.Settings().maxStepUp == 0.2f);
    }
    {
        // Valid values pass through untouched; zero limits are allowed (feature off).
        saik::FootPlacementSettings s;
        s.maxStepUp = 0.0f;
        s.maxStepDown = 0.3f;
        s.maxPelvisDrop = 0.0f;
        s.maxPelvisRaise = 0.0f;
        s.maxFootTilt = 0.2f;
        s.ankleHeight = 0.11f;
        s.swingLiftStart = 0.05f;
        s.swingLiftEnd = 0.25f;
        s.footHalflife = 0.0f;
        s.pelvisHalflife = 0.1f;
        s.tiltHalflife = 0.0f;
        s.maxExtension = 0.98f;
        s.reachSoftness = 0.03f;
        s.minGroundCos = 0.5f;
        const saik::FootPlacementSettings g = saik::SanitizeSettings(s);
        CHECK(g.maxStepUp == s.maxStepUp && g.maxStepDown == s.maxStepDown);
        CHECK(g.maxPelvisDrop == s.maxPelvisDrop && g.maxPelvisRaise == s.maxPelvisRaise);
        CHECK(g.maxFootTilt == s.maxFootTilt && g.ankleHeight == s.ankleHeight);
        CHECK(g.swingLiftStart == s.swingLiftStart && g.swingLiftEnd == s.swingLiftEnd);
        CHECK(g.footHalflife == s.footHalflife && g.pelvisHalflife == s.pelvisHalflife);
        CHECK(g.tiltHalflife == s.tiltHalflife && g.maxExtension == s.maxExtension);
        CHECK(g.reachSoftness == s.reachSoftness && g.minGroundCos == s.minGroundCos);

        // Out-of-range but finite: tilt capped at pi, cosine clamped to [-1, 1].
        s.maxFootTilt = 10.0f;
        s.minGroundCos = 3.0f;
        const saik::FootPlacementSettings c = saik::SanitizeSettings(s);
        CHECK(c.maxFootTilt == saik::kPi && c.minGroundCos == 1.0f);
    }
}

// saik.hpp compiled under windows.h-style min/max macros gives the same results.
void TestMinMaxMacroGuard() {
    const saik::FootPlacementSettings settings{};
    Stance st = MakeStance(0.0f, settings.ankleHeight);
    st.left.groundHit = st.right.groundHit = true;
    st.left.groundPoint = {-0.1f, 0.0f, 0.12f};
    st.right.groundPoint = {0.1f, 0.0f, -0.08f};
    st.left.groundNormal = saik::NormalizeOr(Vec3{0.2f, 0.1f, 1.0f}, Vec3{0.0f, 0.0f, 1.0f});
    saik::FootPlacementInput in;
    in.left = st.left;
    in.right = st.right;
    in.kneeForward = {0.0f, 1.0f, 0.0f};
    const saik::FootPlacementResult a = SaikMacroGuardRun(settings, in, 90);
    saik::FootPlacement fp(settings);
    const saik::FootPlacementResult b = RunFrames(fp, in, 90);
    CHECK(std::isfinite(a.pelvisOffset) && Near(a.pelvisOffset, b.pelvisOffset, 1e-6f));
    CHECK(Near(a.left.ik.end, b.left.ik.end, 1e-6f) && Near(a.right.ik.end, b.right.ik.end, 1e-6f));
    CHECK(Near(a.left.ik.mid, b.left.ik.mid, 1e-6f) && Near(a.right.ik.mid, b.right.ik.mid, 1e-6f));
    CHECK(SameRotation(a.left.footDelta, b.left.footDelta, 1e-6f));
    CHECK(a.left.ik.reached == b.left.ik.reached && a.right.ik.reached == b.right.ik.reached);

    saik::TwoBoneIkInput ik;
    ik.root = {0.0f, 0.0f, 1.0f};
    ik.mid = {0.0f, 0.08f, 0.55f};
    ik.end = {0.0f, 0.0f, 0.1f};
    ik.target = {0.05f, 0.1f, 0.3f};
    const saik::TwoBoneIkResult x = SaikMacroGuardSolve(ik);
    const saik::TwoBoneIkResult y = saik::SolveTwoBoneIk(ik);
    CHECK(x.reached && y.reached);
    CHECK(Near(x.end, y.end, 1e-6f) && Near(x.mid, y.mid, 1e-6f));
    CHECK(SameRotation(x.rootDelta, y.rootDelta, 1e-6f) && SameRotation(x.midDelta, y.midDelta, 1e-6f));
}

}  // namespace

int main(int argc, char** argv) {
    // Optional seed argument so CI (and humans) can fuzz with different streams.
    if (argc > 1) g_rng.seed(static_cast<unsigned>(std::strtoul(argv[1], nullptr, 10)));
    TestQuatBasics();
    TestTwoBoneReachable();
    TestTwoBoneUnreachable();
    TestTwoBoneIdentityWhenTargetIsEnd();
    TestTwoBoneKeepsBendSide();
    TestTwoBoneStraightChainUsesPole();
    TestTwoBoneDegenerate();
    TestSpring();
    TestFootPlacementFlat();
    TestFootPlacementStepUpAndDown();
    TestFootTilt();
    TestFootPlacementReset();
    TestFootPlacementFuzz();
    TestEndToEndForwardKinematics();
    TestSoftReach();
    TestRobustness();
    TestApplyToWorld();
    TestSettingsSanitized();
    TestMinMaxMacroGuard();

    std::printf("saik tests: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
