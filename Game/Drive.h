#pragma once
#include "Basis.h"
namespace tide {
// The cruise engine is fictional. Rates are selected for playability, not
// chemical engine figures. A gear limits commanded thrust, not inertial speed.
struct Drive {
    int gear = 3, warp = 0, ring = 4;
    bool gateTarget = false;
    double active = 1., command = 0.;
    static constexpr double rates[] = {1., 10., 72., 600., 3600.};
    static constexpr double limit[] = {100., 2997.92458, 74948.1145, 284802.8351};
    static constexpr double force[] = {19., 470., 11400., 31000.};
    static constexpr const char* names[] = {"前进一", "前进二", "前进三", "前进四"};
    static constexpr const char* marks[] = {"100 km/s", "0.01 c", "0.25 c", "0.95 c"};
    double top() const { return limit[gear]; }
    struct Leg {
        V v, km;
        double seconds;
    };
    // Constant spatial force per unit rest mass, km/s², for a clock
    // interval measured on board. Integrates momentum, not a camera offset.
    static Leg advance(V v, V force, double proper, double speedLimit, bool brake);
    static Leg approach(V v, V desired, double force, double proper);
    static Leg bend(V v, V direction, double acceleration, double proper);
    Leg slow(V v, double multiplier, double dt, bool emergency) const;
    struct Sight {
        V aim{};
        double radial = 0., miss = 0., time = 0., brake = 0., radius = 0., travel = 0.;
        bool closing = false;
        int obstacle = -1;
    };
    void shift(int i) { gear = std::clamp(i, 0, 3); }
};
} // namespace tide
