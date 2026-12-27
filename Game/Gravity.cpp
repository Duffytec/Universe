#include "World.h"
#include "Gravity.h"

namespace tide {
namespace {
// km^3/s^2. JPL DE440. Unresolved satellites outside the Earth
// system are co-located with their host at the planetary barycentre.
constexpr double sunMu = 1.3271244004127942e11;
constexpr double solarMu[] = {sunMu,       22031.8685514, 324858.592, 398600.435507,  42828.3758157561,
                              126712764.1, 37940584.8418, 5794556.4,  6836527.1005804};
double fieldMu(int id) {
    if (id < 9)
        return solarMu[id];
    if (id == moonId)
        return lunarMu;
    if (id == 9)
        return sunMu * 1.e8;
    if (id == 11) {
        // Consistent with the circular Proxima b orbit in positionOf.
        constexpr double r = .04856 * au;
        double n = 2 * pi / (86400. * bodies[12].periodDays);
        return n * n * r * r * r;
    }
    return gravityKm(id == 12 ? 2 : 1);
}
V pull(V d, double mu, double radius) {
    double r2 = std::max(radius * radius, d.Dot(d));
    return d * (mu / (r2 * sqrt(r2)));
}
} // namespace
GravityField::GravityField(int s, double earth) : system(s) {
    for (int k = 0; k < systemSize(s); ++k) {
        int id = systemMember(s, k);
        bodiesAt[id] = (id == moonId ? bodiesAt[3] + moonOffset(earth) : positionOf(id, earth));
    }
    if (!system)
        mouth = saturnMouth(earth);
}
V GravityField::force(V point) const {
    V f{};
    // Solar and red-dwarf charts are heliocentric. Remove the indirect
    // acceleration on their origin. The Echo chart translates with its
    // water planet, so the massive primary contributes only a tidal term.
    for (int i = 0; i < systemSize(system); i++) {
        int id = systemMember(system, i);
        V p = bodiesAt[id];
        double mu = fieldMu(id);
        if (system == 1 && id == 9) {
            double blend = patchWeight(length(point - bodiesAt[10]));
            if (blend < 1.)
                f += (pull(p - point, mu, bodies[id].radiusKm) -
                      pull(p - bodiesAt[10], mu, bodies[id].radiusKm)) *
                     (1. - blend);
            continue;
        }
        f += pull(p - point, mu, bodies[id].radiusKm);
        if (!system && id != 0)
            f -= pull(p, mu, 1.);
        if (system == 2 && id == 12)
            f -= pull(p, mu, 1.);
    }
    return f;
}
V GravityField::kick(V point, V velocity, double proper) const {
    // The primary's relativistic field is applied by EchoObserver. Split
    // weak-field perturbations (planets) around the engine/geodesic step.
    V u = (velocity + force(point) * proper) * gammaOf(length(velocity) / lightSpeed);
    double s = length(u);
    double factor = 1. / sqrt(1. + u.Dot(u) / (lightSpeed * lightSpeed));
    // Gears bound commanded speed. Gravity and a moving reference frame
    // can carry a coasting pilot above it. Reserve headroom for FP32 optics.
    constexpr double numericalLimit = .999999 * lightSpeed;
    if (s * factor > numericalLimit)
        factor = numericalLimit / s;
    return u * factor;
}
double GravityField::stepCap(V point, V velocity, bool ballistic) const {
    double cap = 32., speed = length(velocity);
    double gamma = gammaOf(speed / lightSpeed);
    for (int i = 0; i < systemSize(system); ++i) {
        int id = systemMember(system, i);
        V delta = bodiesAt[id] - point;
        double r = std::max(length(delta), bodies[id].radiusKm);
        // Resolve free orbits at about .06 degrees of local phase.
        // For high-speed escapes resolve the local force gradient instead.
        cap = std::min(cap, r * (ballistic ? .001 : .003) / std::max(.001, sqrt(fieldMu(id) / r)));
        if (speed > 0. && r < speed * gamma * cap * 6. && fieldMu(id) / (r * r) > 1.e-8)
            cap = std::min(cap, .18 * r / (speed * gamma));
    }
    if (system == 1)
        cap = std::min(cap, EchoObserver(point).maxStep(velocity));
    return std::max(cap, tick);
}
} // namespace tide
