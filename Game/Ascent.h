#pragma once
#include "Orbit.h"
namespace tide {
struct Air {
    double density, pressure, sound;
};
// SI atmosphere with a cut-off high in the mesosphere.
Air atmosphere(double metres);
V groundSpin();
// A launch begins in the inertial frame whose axes coincide with the
// rotating harbour at ignition. p uses the orbital integrator's km, km/s.
// UI angles, target altitude and the force model use degrees, km and SI.
struct Ascent {
    KeplerState p{};
    static constexpr double tank[] = {334000., 108000.}, dry[] = {28000., 7300.};
    static constexpr double rate[] = {1., 5., 15., 40.};
    int level = 0, warp = 0;
    bool guided = true, running = false;
    double fuel = tank[0], age = 0, pitch = 90, heading = 90, throttle = 1, target = 300, maxQ = 0, q = 0,
           acceleration = 0, since = 0, airSpeed = 0;
    // A one-shot preview, integrated only when the pad settings change.
    double predicted = 0, estimate = 0;
    bool reachable = false;
    enum Result { Flying, Release, Abort };
    double altitude() const;
    double mass(double orbiter) const;
    double reserve(double orbiter) const;
    void setup(double orbiter, double km = 300, double az = 90);
    V along() const;
    V direction() const;
    bool separate();
    Result integrate(const Control&, double seconds, double orbiter);
    void save(std::ostream&) const;
    bool load(std::istream&);
};
} // namespace tide
