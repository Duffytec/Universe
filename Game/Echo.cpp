#include "World.h"
namespace tide {
namespace {
constexpr double c = lightSpeed;
V boost(V v, V b) {
    double g = gammaOf(length(b)), dot = b.Dot(v) / c;
    // Apply a boost with velocity b*c to a future-directed four-vector.
    return (v + b * (c * g * (1. + (g / (g + 1.)) * dot))) / (g * (1. + dot));
}
V momentum(V v) {
    return v * gammaOf(length(v) / c);
}
struct Radial {
    double r, dr, phi, t;
    Radial add(Radial step, double h) const {
        return {r + step.r * h, dr + step.dr * h, phi + step.phi * h, t + step.t * h};
    }
};
} // namespace
EchoObserver::EchoObserver(V position) {
    double r = length(position);
    radius = std::max(2.05, r / massKm);
    normal = r > 1. ? position / r : V(1., 0., 0.);
    lapse = sqrt(1. - 2. / radius);
    // The reference congruence rotates at the equatorial Kepler rate.
    // Angular speed is continuous across the poles. The label "circular"
    // describes the reference speed, not an active flight controller.
    spin = V(normal.z, 0., -normal.x) / sqrt(std::max(minOrbit, radius) - 2.);
}
V EchoObserver::stationary(V local) const {
    return boost(local, spin);
}
V EchoObserver::relative(V stationary) const {
    return boost(stationary, -spin);
}
V EchoObserver::coordinate(V local) const {
    V v = stationary(local);
    return (v + normal * ((lapse - 1.) * v.Dot(normal))) * lapse;
}
double EchoObserver::ratio(V local) const {
    return gammaOf(length(local) / c) * gammaOf(length(spin)) * (1. + spin.Dot(local) / c) / lapse;
}
double EchoObserver::shadow() const {
    // Apparent angular radius for a stationary observer outside 3 M.
    return asin(saturate(3. * sqrt(3.) * lapse / radius));
}
V EchoObserver::intercept(V tracking, V direction, double speed) const {
    if (length(direction) < 1.e-9 || speed < 1.e-9)
        return {};
    // Find the velocity in the pilot's local frame whose coordinate
    // velocity is tracking + k*direction. A boost maps this pencil of
    // velocities to a straight line. Use its forward intersection with
    // the selected local speed sphere, without subtracting large numbers.
    auto expand = [&](V v) { return (v + normal * ((1. / lapse - 1.) * v.Dot(normal))) / lapse; };
    V a = expand(tracking), b = expand(direction);
    double g = gammaOf(length(spin));
    auto linear = [&](V d) { return d + spin * (g * g / (g + 1.) * d.Dot(spin)); };
    V u = (linear(a) - spin * (c * g)) / (g * std::max(.001, 1. - spin.Dot(a) / c));
    V d = unit(linear(b) + u * (g * spin.Dot(b) / c));
    double along = d.Dot(u);
    V side = u - d * along;
    double lateral = length(side);
    if (lateral > .96 * speed)
        side *= .96 * speed / lateral;
    return side + d * sqrt(std::max(0., speed * speed - side.Dot(side)));
}
EchoObserver::Motion EchoObserver::coast(V local, double proper) const {
    // Timelike Schwarzschild geodesic in the instantaneous orbital plane.
    // r in GM/c², tau and t in GM/c³. E and L are constants of motion.
    V v = stationary(local) / c;
    double g = gammaOf(length(v));
    double vr = v.Dot(normal);
    V across = v - normal * vr;
    double transverse = length(across);
    V tangent = transverse < 1.e-15 ? V{} : across / transverse;
    double e = g * lapse, l = radius * g * transverse;
    Radial state{radius, g * vr * lapse, 0., 0.};
    auto derivative = [&](Radial q) {
        double u = 1. / std::max(q.r, 2.042), inv2 = u * u;
        return Radial{q.dr, inv2 * (-1. + l * l * u * (1. - 3. * u)), l * inv2, e / (1. - 2. * u)};
    };
    // Bound the angular step even on a fast inward pass. The outer
    // integrator also limits motion before doing collision sweeps.
    int count = std::clamp(int(ceil(std::abs(proper) * g / (.0125 * massTime * radius))), 1, 128);
    double h = proper / (massTime * count);
    for (int j = 0; j < count; ++j) {
        auto a = derivative(state), b = derivative(state.add(a, .5 * h));
        auto f = derivative(state.add(b, .5 * h)), d = derivative(state.add(f, h));
        state = state.add({a.r + d.r + 2. * (b.r + f.r), a.dr + d.dr + 2. * (b.dr + f.dr),
                           a.phi + d.phi + 2. * (b.phi + f.phi), a.t + d.t + 2. * (b.t + f.t)},
                          h / 6.);
        if (state.r < 2.05)
            break;
    }
    double co = cos(state.phi), si = sin(state.phi);
    V out = normal * co + tangent * si;
    V p = out * (state.r * massKm);
    EchoObserver finish(p);
    V u = out * (state.dr / finish.lapse) + (tangent * co - normal * si) * (l / state.r);
    return {p, finish.relative(u * (c / sqrt(1. + u.Dot(u)))), state.t * massTime};
}
EchoObserver::Motion EchoObserver::propagate(V endVelocity, V displacement, double seconds) const {
    if (seconds <= 0.)
        return {normal * (radius * massKm), endVelocity, 0.};
    // Integrate the exact special-relativistic engine drift in a freely
    // falling patch. Transport its mean four-velocity on the geodesic and
    // restore the endpoint impulse in the destination local frame. With
    // no thrust the drift is exactly a single geodesic.
    V mean = displacement / seconds;
    auto step = coast(mean, seconds / gammaOf(length(mean) / c));
    V u = momentum(endVelocity) + (momentum(step.v) - momentum(mean));
    step.v = u / sqrt(1. + u.Dot(u) / (c * c));
    return step;
}
double EchoObserver::maxStep(V v) const {
    return .019 * radius * massTime / gammaOf(length(stationary(v)) / c);
}
EchoRoute::EchoRoute(V p, V planet, double radius, double epoch) : observer(p) {
    bool black = radius > 0.;
    blend = patchWeight(length(planet - p));
    V line;
    V obstruction;
    double safe;
    if (black) {
        // The waypoint is a radius, not a body centre. Approach from either
        // side of the requested orbit and remove any out-of-plane error.
        V outward = unit(V(p.x, 0., p.z));
        if (length(outward) < .5)
            outward = {1, 0, 0};
        // The 12 M circle also passes through Night Sea. A station target
        // at the planet's own longitude would compete with the planet's
        // eccentric radial motion in the local patch. Aim a little farther
        // along the same circle, on the pilot's side of the planet.
        if (radius == echoRadius && p.Dot(planet) > 0.) {
            V q = unit(planet);
            V along(q.z, 0., -q.x);
            double x = outward.Dot(along);
            if (std::abs(x) < .0035) {
                outward = q * sqrt(1. - .0035 * .0035) + along * std::copysign(.0035, x);
            }
        }
        line = outward * radius - p;
        tracking = observer.coordinate({});
        remaining = length(line);
        obstruction = planet;
        safe = 1.087 * bodies[10].radiusKm;
    } else {
        line = planet - p;
        remaining = length(line) - 1.3 * bodies[10].radiusKm;
        // In a frame turning with the planet, simply follow a straight
        // line. Include the small radial speed from its eccentricity.
        double w = 2. * pi / (86400. * bodies[10].periodDays);
        double dr = echoRadius * .00029 * w * sin(w * epoch);
        tracking = V(p.z, 0., -p.x) * w + unit(planet) * dr;
        safe = 3.31 * massKm;
    }
    direction = length(line) > .01 ? unit(line) : -observer.normal;
    double hit;
    V out = p - obstruction;
    if (remaining > 0. && out.Dot(direction) < 0. && hitSphere(p, p + line, obstruction, safe, hit)) {
        avoid = black ? 10 : 9;
        V n = unit(out);
        V tangent = unit(direction - n * direction.Dot(n));
        if (length(tangent) < .9)
            tangent = unit(n.Cross(std::abs(n.y) < .9 ? V(0, 1, 0) : V(1, 0, 0)));
        double dist = length(out);
        double sine = saturate(safe * 1.048 / dist);
        double cosine = dist < safe * 1.048 ? .36 : -sqrt(std::max(0., 1. - sine * sine));
        direction = unit(tangent * sine + n * cosine);
    }
}
V EchoRoute::course(double speed) const {
    if (blend <= 0.)
        return direction * speed;
    V point = observer.intercept(tracking, direction, speed);
    return unit(mix(direction * speed, point, blend)) * speed;
}
RayCone Game::shadowCone() const {
    EchoObserver observer(cruisePos);
    auto local = observedCone(-observer.normal, cos(observer.shadow()), observer.spin);
    return observedCone(local.axis, local.cosine, cruiseVector / lightSpeed);
}
void Game::centreShadow() {
    if (!deep() || system != 1)
        return;
    observe(true);
    sightLabel = "卡冈图雅";
}
double Game::skyShift(V measured) const {
    double k = doppler(beta(), course().Dot(measured));
    if (deep() && system == 1) {
        auto local = sourceRay(measured, cruiseVector / lightSpeed);
        EchoObserver observer(cruisePos);
        k /= observer.lapse * gammaOf(length(observer.spin)) * (1. - observer.spin.Dot(local));
    }
    return k;
}
void Game::chooseRing(int step) {
    if (system != 1 || (!deep() && phase != Phase::Space))
        return;
    drive.ring = std::clamp(drive.ring + step, 0, ringCount - 1);
    focus = 9;
    if (deep())
        autoNav = false;
    say(rings[drive.ring] < 6. ? "目标在稳定轨道以内   /   扰动会放大"
                               : "目标半径已调整    F 领航    Z 只对准");
}
double patchWeight(double d) {
    // Keep the existing kilometre-scale Night Sea parking chart near the
    // planet. Outside its approach region use the full central geodesic.
    return smooth((d - 1.e5) / 1.9e6);
}
double echoRate(V position, V velocity, V planet) {
    double a = patchWeight(length(position - planet));
    double near = gammaOf(length(velocity) / lightSpeed) / sqrt(1. - 3. / orbitM);
    return a > 0. ? near * (1. - a) + a * EchoObserver(position).ratio(velocity) : near;
}
} // namespace tide
