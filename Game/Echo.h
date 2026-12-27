#pragma once
#include "Basis.h"

namespace tide {
// Fictional 10^8 solar mass Schwarzschild primary. The physical scale and
// tidal period must agree with the chart and the optical integrator.
constexpr double massTime = 492.54909476; // GM/c³, seconds
constexpr double lightSpeed = 299792.458;
constexpr double massKm = massTime * lightSpeed;
constexpr double orbitM = 12.; // mean areal radius of Night Sea
constexpr double echoRadius = orbitM * massKm;
constexpr double minOrbit = 3.18, maxOrbit = 36.5;
constexpr double rings[] = {3.25, 3.6, 4.5, 5.9, 6.25, 8., 10., 12., 15., 19., 26., 35.};
constexpr int ringCount = sizeof(rings) / sizeof(*rings);

// Meter readings and thrust commands are relative to the local prograde
// circular frame. Velocities at the interfaces are always in km/s.
struct EchoObserver {
    double radius, lapse;
    V normal, spin; // outward unit vector and circular reference beta
    explicit EchoObserver(V position);
    V stationary(V local) const;
    V relative(V stationary) const;
    V coordinate(V local) const;
    double ratio(V local) const;
    double shadow() const;
    // Inverse of the differential map from engine axes to chart motion.
    V intercept(V tracking, V direction, double speed) const;
    struct Motion {
        V p, v;
        double seconds;
    };
    // Geodesic with the given local initial velocity, no applied force.
    Motion coast(V local, double proper) const;
    Motion propagate(V endVelocity, V displacement, double seconds) const;
    double maxStep(V v) const;
};
struct EchoRoute {
    EchoObserver observer;
    V tracking{}, direction{};
    int avoid = -1;
    double remaining = 0., blend = 0.;
    EchoRoute(V position, V planet, double radius, double epoch);
    V course(double speed) const;
};
double patchWeight(double distance);
double echoRate(V pos, V velocity, V planet);
} // namespace tide
