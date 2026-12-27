#pragma once
#include "Basis.h"

namespace tide {
// One instant of the prescribed ephemeris, shared by the approach planner,
// the force integrator and collision sweeps. Kilometres and seconds.
struct GravityField {
    int system;
    std::array<V, 14> bodiesAt{};
    V mouth{};
    explicit GravityField(int system, double earth);
    V force(V point) const;
    V kick(V point, V velocity, double proper) const;
    // Largest proper step used away from protected surfaces. Tighten on
    // fast flybys that would otherwise get an entire tick of peak gravity.
    double stepCap(V point, V velocity, bool ballistic) const;
};
} // namespace tide
