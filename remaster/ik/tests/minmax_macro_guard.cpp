// Compiles saik.hpp the way a Windows plugin often sees it: after <windows.h>
// without NOMINMAX, i.e. with function-like min/max macros defined. If saik.hpp
// ever calls std::min/std::max unparenthesized, this file stops compiling.
// test_saik.cpp checks that the results match the normal build bit for bit.
#include <algorithm>
#include <cmath>

#ifndef min
#define min(a, b) (((a) < (b)) ? (a) : (b))
#endif
#ifndef max
#define max(a, b) (((a) > (b)) ? (a) : (b))
#endif

#include "saik/saik.hpp"

saik::FootPlacementResult SaikMacroGuardRun(const saik::FootPlacementSettings& settings,
                                            const saik::FootPlacementInput& in, int frames) {
    saik::FootPlacement fp(settings);
    saik::FootPlacementResult r;
    for (int i = 0; i < frames; ++i) r = fp.Update(in);
    return r;
}

saik::TwoBoneIkResult SaikMacroGuardSolve(const saik::TwoBoneIkInput& in) { return saik::SolveTwoBoneIk(in); }

#undef min
#undef max
