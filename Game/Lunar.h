#pragma once
#include "Orbit.h"

namespace tide {
struct Game;
// Keep the simulation's system index (Sun, Gargantua, Proxima) separate
// from the primary of an individual Kepler arc.
constexpr int moonGravity = 3, marsGravity = 4;
constexpr double marsMu = 42828.3758157561;
constexpr double marsBoundary = 577000., marsFloor = 125.; // km, hand-off into the atmospheric model
constexpr double lunarMu = 4902.800118;
constexpr double lunarBoundary = 66183.; // fixed Laplace sphere for the mean distance
constexpr double lunarFloor = 10.;       // automated recovery limit, km above mean radius
struct LunarPatch {
    bool found = false;
    double seconds = 0.;
    KeplerState earth{}, moon{}, relative{};
    double periapsis() const;
};
KeplerState lunarState(double earth, double epoch);
bool lunarData();
LunarPatch findPatch(KeplerState initial, double earth, double epoch, bool leaving, double span);
struct MoonPass {
    LunarPatch patch{};
    double injection = 0., capture = 0., floor = 0., correction = 0., cost = 0.;
    KeplerState start{};
    bool leaving = false;
    double event() const { return injection + patch.seconds; }
};
// Search at the actual ephemeris epoch. These routines own no live state.
MoonPass predictMoon(const Game&, const Orbit&, bool continuous);
bool targetMoon(const Game&, Orbit&, bool continuous, double altitude, MoonPass&);
bool departMoon(const Game&, Orbit&, bool continuous, double perigee, MoonPass&);
bool brakeMoon(const Game&, Orbit&, bool continuous);
} // namespace tide
