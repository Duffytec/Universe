#include "World.h"
#include "Kerr.h"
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
V axial(V p) {
    return {p.z, 0., -p.x};
}
// Canonical embedding x = r n(theta,phi). The three momenta are conjugate
// to x, not the coordinate velocity. Lz=(Y cross x).p and
// p_theta² + Lz²/sin²(theta) = |x cross p|² make the poles regular.
struct PhasePoint {
    V x, p;
    double t;
    PhasePoint add(const PhasePoint& rate, double h) const {
        return {x + rate.x * h, p + rate.p * h, t + rate.t * h};
    }
};
} // namespace
EchoObserver::EchoObserver(V position, double angularMomentum) : a(angularMomentum) {
    double distance = length(position);
    radius = std::max(2.05, distance / massKm);
    normal = distance > 1. ? position / distance : V(1., 0., 0.);
    const V along = axial(normal);
    east = unit(along);
    const double r = radius, r2 = r * r, a2 = a * a, delta = r2 - 2. * r + a2;
    const double sigma = r2 + a2 * normal.y * normal.y;
    const double area = (r2 + a2) * (r2 + a2) - a2 * delta * along.Dot(along);
    lapse = sqrt(delta * sigma / area);
    drag = 2. * a * r / area;
    radialScale = sqrt(sigma / delta);
    polarScale = sqrt(sigma) / r;
    eastScale = sqrt(area / sigma) / r;
    // Keplerian on the equator. Continue the angular speed smoothly
    // over the poles as a reference frame without applying any force.
    spin = along * (r * eastScale * (kerrRate(std::max(minOrbit, r), a) - drag) / lapse);
}
V EchoObserver::stretch(V v) const {
    return v * polarScale + normal * ((radialScale - polarScale) * v.Dot(normal)) +
           east * ((eastScale - polarScale) * v.Dot(east));
}
V EchoObserver::unscale(V v) const {
    return v / polarScale + normal * ((1. / radialScale - 1. / polarScale) * v.Dot(normal)) +
           east * ((1. / eastScale - 1. / polarScale) * v.Dot(east));
}
V EchoObserver::shift() const {
    return axial(normal) * (lightSpeed * drag * radius);
}
double EchoObserver::energy(V local) const {
    V u = stationary(local) / lightSpeed;
    return gammaOf(length(u)) * (lapse + drag * radius * eastScale * axial(normal).Dot(u));
}
V EchoObserver::stationary(V local) const {
    return boost(local, spin);
}
V EchoObserver::relative(V stationary) const {
    return boost(stationary, -spin);
}
V EchoObserver::coordinate(V local) const {
    return shift() + unscale(stationary(local)) * lapse;
}
double EchoObserver::ratio(V local) const {
    return gammaOf(length(local) / c) * gammaOf(length(spin)) * (1. + spin.Dot(local) / c) / lapse;
}
double EchoObserver::shadow() const {
    return ShadowExtent(*this).radius;
}
V EchoObserver::intercept(V tracking, V direction, double speed) const {
    if (length(direction) < 1.e-9 || speed < 1.e-9)
        return {};
    // Find the velocity in the pilot's local frame whose coordinate
    // velocity is tracking + k*direction. A boost maps this pencil of
    // velocities to a straight line. Use its forward intersection with
    // the selected local speed sphere, without subtracting large numbers.
    V a = stretch(tracking - shift()) / lapse, b = stretch(direction) / lapse;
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
    // Proper-time Hamilton flow in Boyer-Lindquist coordinates, M=1.
    // 2 Sigma H = Delta pr² + |x cross p|² - P²/Delta - 2aELz
    //           + a² E² sin²(theta); P=(r²+a²)E-aLz, 2H=-1.
    // Differentiate before applying the mass shell. No division by sin
    // theta and no choice of a radial branch at periapsis or apoapsis.
    const V v = stationary(local) / c;
    double g = gammaOf(length(v));
    PhasePoint state{normal * radius, stretch(v * g), 0.};
    const double ell = axial(state.x).Dot(state.p);
    const double E = lapse * g + drag * ell, aa = a * a;
    auto derivative = [&](const PhasePoint& q) {
        double r2 = q.x.Dot(q.x), r = sqrt(r2);
        V n = q.x / r;
        double mu = n.y, sigma = r2 + aa * mu * mu, delta = r2 - 2. * r + aa;
        double pr = q.p.Dot(n), P = ((r2 + aa) * E - a * ell) / delta;
        double shift = a * (P - E);
        V dx = q.p * r2 + n * ((aa - 2. * r) * pr) + axial(q.x) * shift;
        V dp = n * (pr * pr - r * (q.p.Dot(q.p) + 1.) + 2. * r * E * P - (r - 1.) * P * P) -
               (q.p - n * pr) * ((aa - 2. * r) * pr / r) + axial(q.p) * shift +
               (V(0., 1., 0.) - n * mu) * (aa * (E * E - 1.) * mu / r);
        double dt = (r2 + aa) * P + a * ell - aa * E * (1. - mu * mu);
        return PhasePoint{dx / sigma, dp / sigma, dt / sigma};
    };
    // Limit local angle, not elapsed Earth time. A close pass still
    // runs only a handful of stages per sweep of the shipping controller.
    const int count = std::clamp(int(ceil(std::abs(proper) * g / (.006 * massTime * radius))), 1, 256);
    const double h = proper / (massTime * count);
    for (int j = 0; j < count; ++j) {
        auto k1 = derivative(state), k2 = derivative(state.add(k1, .5 * h));
        auto k3 = derivative(state.add(k2, .5 * h)), k4 = derivative(state.add(k3, h));
        state = state.add({k1.x + k4.x + (k2.x + k3.x) * 2., k1.p + k4.p + (k2.p + k3.p) * 2.,
                           k1.t + k4.t + 2. * (k2.t + k3.t)},
                          h / 6.);
        if (state.x.Dot(state.x) < 2.05 * 2.05)
            break;
    }
    V p = state.x * massKm;
    EchoObserver finish(p, a);
    V u = finish.unscale(state.p);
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
    ShadowExtent shadow(observer);
    auto local = observedCone(shadow.axis, cos(shadow.radius), observer.spin);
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
        V ray = sourceRay(local, observer.spin);
        const double infinity = observer.lapse - observer.eastScale * observer.shift().Dot(ray) / lightSpeed;
        k /= infinity * gammaOf(length(observer.spin)) * (1. - observer.spin.Dot(local));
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
    say(rings[drive.ring] < stableOrbit ? "目标在稳定轨道以内   /   扰动会放大"
                                        : "目标半径已调整    F 领航    Z 只对准");
}
double patchWeight(double d) {
    // Keep the existing kilometre-scale Night Sea parking chart near the
    // planet. Outside its approach region use the full central geodesic.
    return smooth((d - 1.e5) / 1.9e6);
}
double echoRate(V position, V velocity, V planet) {
    double a = patchWeight(length(position - planet));
    double near = gammaOf(length(velocity) / lightSpeed) * nightRatio;
    return a > 0. ? near * (1. - a) + a * EchoObserver(position).ratio(velocity) : near;
}
} // namespace tide
