#pragma once
#include "Orbit.h"
namespace tide {
// Spatial part of an Ellis throat: ds²=dl²+r(l)² dΩ².
// 'offset' and 'lateral' are local transverse distances and speeds (km).
// The pilot is free to accelerate, roll, crab, or turn back.
struct Passage {
    static constexpr double half = 470.;
    double l = -half, speed = 75., load = 0., twist = 0.;
    V offset{}, lateral{};
    bool trim = false;
    double phase() const { return saturate(.5 + .5 * l / half); }
    static double neck();
    double scale() const;
    Quaternion basis(V normal) const;
    Quaternion transport(V normal, bool far) const;
    void save(std::ostream&) const;
    bool read(std::istream&);
};
} // namespace tide
