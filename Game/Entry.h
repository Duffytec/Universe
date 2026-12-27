#pragma once
#include "Orbit.h"
namespace tide {
// Lifting atmospheric descent after a player-chosen deorbit burn.
// Orbital position and velocity remain in the parking epoch inertial frame.
struct Entry {
    KeplerState p{};
    double age = 0., altitude = 100000., clearance = 100000., speed = 0., down = 0., bank = 0., attack = 33.,
           canopy = 0., throttle = 0.;
    double heat = 0., peakHeat = 0., heatLoad = 0., pressure = 0., load = 0., peakLoad = 0.;
    double maximumPressure = 0.;
    int warp = 0;
    bool guide = true, deploy = false;
    double activeWarp = 1.;
    static constexpr double rates[4] = {1., 5., 15., 40.};
    enum Result { Falling, Skip, Contact, Loss };
    void save(std::ostream&) const;
    bool loadFrom(std::istream&);
};
// A projection is owned by the flight computer. It has no pointer to the live
// game, the renderer or the save slot, and does not mutate any of them.
struct EntryCourse {
    KeplerState atAir{};
    double epoch = 0., now = 0., fuel = 0., cargo = 0.;
    bool boost = false;
    Loadout kit{};
    bool matches(const EntryCourse&) const;
};
struct Footprint {
    EntryCourse source;
    Entry::Result result = Entry::Falling;
    double duration = 0., heat = 0., peak = 0., fuel = 0., height = 0.;
    std::vector<V> locations; // Earth-fixed unit vectors
};
Footprint forecast(EntryCourse course);
bool interceptHeight(KeplerState start, double mu, double edge, double span, double& time);
} // namespace tide
