#pragma once
#include "Basis.h"

namespace tide {
// Fictional 10^8 solar mass Kerr primary. The physical scale and
// tidal period must agree with the chart and the optical integrator.
constexpr double massTime = 492.54909476; // GM/c³, seconds
constexpr double lightSpeed = 299792.458;
constexpr double massKm = massTime * lightSpeed;
// Spin is a world-building choice, not a measurement. +Y is the rotation
// axis and the map radius is the Boyer-Lindquist r coordinate in GM/c².
constexpr double echoSpin = .7, orbitM = 12.;
inline double kerrRate(double r, double a = echoSpin) {
    return 1. / (r * sqrt(r) + a);
}
inline double kerrClock(double r, double a = echoSpin) {
    double j = a / (r * sqrt(r));
    return (1. + j) / sqrt(1. - 3. / r + 2. * j);
}
inline double kerrPeriod(double r, double a = echoSpin) {
    return 2. * pi * massTime / kerrRate(r, a);
}
inline double kerrISCO(double a = echoSpin) {
    double z = 1. + cbrt(1. - a * a) * (cbrt(1. + a) + cbrt(1. - a)), w = sqrt(3. * a * a + z * z);
    return 3. + w - std::copysign(sqrt(std::max(0., (3. - z) * (3. + z + 2. * w))), a);
}
inline const double stableOrbit = kerrISCO();
inline const double nightRatio = kerrClock(orbitM);
inline const double nightPeriod = kerrPeriod(orbitM);
inline const double horizonM = 1. + sqrt(1. - echoSpin * echoSpin);
constexpr double echoRadius = orbitM * massKm;
constexpr double minOrbit = 3.18, maxOrbit = 36.5;
constexpr double rings[] = {3.25, 3.6, 4.5, 5.9, 6.25, 8., 10., 12., 15., 19., 26., 35.};
constexpr int ringCount = sizeof(rings) / sizeof(*rings);

// Meter readings and thrust commands are relative to the local prograde
// circular frame. Velocities at the interfaces are always in km/s.
struct EchoObserver {
    double radius, lapse, a, drag, radialScale, polarScale, eastScale;
    V normal, spin, east; // unit outward vector, orbital beta in the local frame, azimuth
    explicit EchoObserver(V position, double angularMomentum = echoSpin);
    // Orthonormal frame of a zero-angular-momentum observer (ZAMO).
    // Components in this basis are physical speeds, even close to the pole.
    V stretch(V v) const;
    V unscale(V v) const;
    V shift() const;
    double energy(V local) const;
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
