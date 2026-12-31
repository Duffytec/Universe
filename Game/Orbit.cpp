#include "World.h"
#include <istream>
#include <ostream>
#include <limits>

namespace tide {
double gravityKm(int world) {
    if (world == marsGravity)
        return marsMu;
    if (world == moonGravity)
        return lunarMu;
    return world == 2 ? 398600.435507 * 1.07 : 398600.435507;
}
double orbitalScale(int world) {
    return bodies[home(world)].radiusKm / radius;
}
double safeHeight(int world) {
    if (world == marsGravity)
        return marsFloor;
    if (world == moonGravity)
        return lunarFloor;
    return world == 2 ? 52. : world == 1 ? 90. : 100.;
}
double tiltToPole(V normal, int world) {
    V pole = world ? V(-1., 0., 0.) : unit(groundSpin());
    return acos(std::clamp(pole.Dot(normal), -1., 1.));
}
Axes rtn(const KeplerState& p) {
    V out = unit(p.r), normal = unit(p.r.Cross(p.v));
    if (length(normal) < .99)
        normal = unit(out.Cross(std::abs(out.z) < .9 ? V(0, 0, -1) : V(1, 0, 0)));
    return {unit(normal.Cross(out)), out, normal};
}
Apsides elements(const KeplerState& p, double mu) {
    Apsides e;
    const V h = p.r.Cross(p.v);
    double r = std::max(1.e-9, length(p.r));
    auto frame = rtn(p);
    e.normal = frame.normal;
    e.along = frame.along;
    e.radial = frame.out;
    e.eccentric = p.v.Cross(h) / mu - e.radial;
    e.eccentricity = length(e.eccentric);
    e.energy = .5 * p.v.Dot(p.v) - mu / r;
    e.low = h.Dot(h) / mu / (1. + e.eccentricity);
    e.inclination = tiltToPole(e.normal, 0);
    e.closed = e.energy < -1.e-10 && e.eccentricity < 1.;
    if (e.closed) {
        double a = e.semiMajor = -.5 * mu / e.energy;
        e.high = a * (1. + e.eccentricity);
        double n = sqrt(mu / (a * a * a));
        e.period = 2. * pi / n;
        if (e.eccentricity > 1.e-9) {
            const double sinE = p.r.Dot(p.v) / sqrt(mu * a);
            double m = atan2(sinE, 1. - r / a) - sinE;
            e.toLow = fmod(2. * pi - m, 2. * pi) / n;
            e.toHigh = fmod(3. * pi - m, 2. * pi) / n;
        } else
            e.toHigh = .5 * e.period;
    } else if (e.energy > 1.e-10 && p.r.Dot(p.v) < 0) {
        double a = .5 * mu / e.energy;
        const double es = p.r.Dot(p.v) / sqrt(mu * a);
        e.toLow = (asinh(es / e.eccentricity) - es) * sqrt(a * a * a / mu);
    }
    return e;
}
namespace {
struct Stumpff {
    double c, s;
};
Stumpff cs(double z) {
    if (std::abs(z) < .005) {
        double c = .5 + z * (-1. / 24. + z * (1. / 720. + z * (-1. / 40320. + z / 3628800.)));
        double s = 1. / 6. + z * (-1. / 120. + z * (1. / 5040. + z * (-1. / 362880. + z / 39916800.)));
        return {c, s};
    }
    if (z > 0.) {
        const double x = sqrt(z);
        return {(1. - cos(x)) / z, (1. - sin(x) / x) / z};
    }
    const double x = sqrt(-z);
    return {(1. - cosh(x)) / z, (1. - sinh(x) / x) / z};
}
} // namespace
// Universal-variable propagation. f and g work through the parabolic limit.
// Bracketed Newton avoids losing the branch on an eccentric orbit at warp.
KeplerState kepler(KeplerState p, double dt, double mu) {
    if (dt == 0.)
        return p;
    if (dt < 0.) {
        p.v = -p.v;
        p = kepler(p, -dt, mu);
        p.v = -p.v;
        return p;
    }
    const double r = length(p.r), k = sqrt(mu);
    const double alpha = 2. / r - p.v.Dot(p.v) / mu;
    const double d = p.r.Dot(p.v) / k, a = 1. - alpha * r;
    if (alpha > 1.e-12)
        dt = fmod(dt, 2. * pi / (k * alpha * sqrt(alpha)));
    const double target = k * dt;
    double lo = 0., x = target * std::max(1. / r, alpha);
    if (alpha < 0.)
        x = asinh(x * sqrt(-alpha)) / sqrt(-alpha);
    double hi = std::max(.00000001, 1.4 * x);
    auto timeAt = [&](double v) {
        double q = v * v;
        auto z = cs(alpha * q);
        return r * v + d * q * z.c + a * q * v * z.s;
    };
    for (int i = 0; i < 36 && timeAt(hi) < target; i++)
        hi *= 2.;
    Stumpff f{};
    for (int i = 0; i < 35; i++) {
        double q = x * x, z = alpha * q;
        f = cs(z);
        double err = r * x + d * q * f.c + a * q * x * f.s - target;
        if (std::abs(err) <= 2.e-13 * std::max(1., target))
            break;
        if (err > 0.)
            hi = x;
        else
            lo = x;
        double grad = r + d * x * (1. - z * f.s) + a * q * f.c;
        double y = x - err / std::max(.0000001, grad);
        x = (y > lo && y < hi) ? y : .5 * (lo + hi);
    }
    double q = x * x;
    f = cs(alpha * q);
    V pos = p.r * (1. - q * f.c / r) + p.v * (dt - q * x * f.s / k);
    double r1 = std::max(.0000001, length(pos));
    V vel = p.r * ((k * x / (r * r1)) * (alpha * q * f.s - 1.)) + p.v * (1. - q * f.c / r1);
    return {pos, vel};
}
// Short-way, zero-revolution Lambert arc to a station-kept destination.
bool lambert(V start, V end, double seconds, double mu, V& velocity) {
    const double a = length(start), b = length(end);
    double c = std::clamp(start.Dot(end) / (a * b), -1., 1.);
    if (seconds <= 0 || std::abs(c) > .99999998)
        return false;
    double A = sqrt(a * b * (1. + c)), lo = -4. * pi * pi, hi = 4. * pi * pi - 1.e-6;
    double y = 0.;
    for (int i = 0; i < 56; i++) {
        double z = (lo + hi) * .5;
        auto f = cs(z);
        y = a + b + A * (z * f.s - 1.) / sqrt(f.c);
        if (y < 0.) {
            lo = z;
            continue;
        }
        double s = sqrt(y / f.c);
        double diff = (s * s * s * f.s + A * sqrt(y)) - seconds * sqrt(mu);
        if (std::abs(diff) < 1.e-10 * seconds * sqrt(mu))
            break;
        if (diff < 0.)
            lo = z;
        else
            hi = z;
    }
    if (y <= 0.)
        return false;
    velocity = (end - start * (1. - y / a)) / (A * sqrt(y / mu));
    return length(velocity) < 80. && length(kepler({start, velocity}, seconds, mu).r - end) < .0001;
}
Quaternion Quaternion::axis(V rot) {
    const double a = length(rot);
    return {cos(.5 * a), rot * (a < 1.e-9 ? .5 : sin(.5 * a) / a)};
}
Quaternion Quaternion::view(double yaw, double pitch) {
    return axis({0., -yaw, 0.}) * axis({pitch, 0., 0.});
}
void Quaternion::normalize() {
    double scale = 1. / std::max(1.e-20, sqrt(w * w + v.Dot(v)));
    w *= scale;
    v *= scale;
}
double Route::cost() const {
    double v = 0.;
    for (int i = 0; i < count; i++)
        v += length(burns[i].dv);
    return v;
}
int Route::insert(double time, V dv) {
    if (count >= limit)
        return -1;
    int i = 0;
    while (i < count && burns[i].time < time)
        i++;
    for (int j = count; j > i; j--)
        burns[j] = burns[j - 1];
    burns[i] = {time, dv};
    count++;
    move(i, time);
    armed = false;
    return i;
}
void Route::erase(int i) {
    if (i < 0 || i >= count)
        return;
    for (int j = i; j < count - 1; j++) {
        burns[j] = burns[j + 1];
        program[j] = program[j + 1];
    }
    count--;
    if (!count)
        armed = continuous = false;
}
void Route::move(int i, double time) {
    if (i < 0 || i >= count)
        return;
    double lo = i ? burns[i - 1].time + .1 : .1;
    double hi = i + 1 < count ? burns[i + 1].time - .1 : horizon;
    burns[i].time = std::clamp(time, lo, std::max(lo, hi));
}
bool Route::transfer(KeplerState p, double mu, double r1, double delay) {
    if (r1 < 1.)
        return false;
    p = kepler(p, delay, mu);
    const double r = length(p.r), a = (r + r1) * .5;
    const double first = sqrt(mu * (2. / r - 1. / a)), last = sqrt(mu * (2. / r1 - 1. / a));
    const double dt = pi * sqrt(a * a * a / mu);
    if (dt + delay >= horizon)
        return false;
    auto axes = rtn(p);
    reset();
    insert(delay, {1000. * (first - p.v.Dot(axes.along)), -1000. * p.v.Dot(axes.out), 0});
    insert(delay + dt, {1000. * (sqrt(mu / r1) - last), 0, 0});
    return true;
}
bool Route::circular(KeplerState p, double mu) {
    auto e = elements(p, mu);
    if (!e.closed)
        return false;
    double when = std::max(.1, e.eccentricity < 1.e-7 ? 1. : e.toHigh);
    if (when >= horizon)
        return false;
    auto at = kepler(p, when, mu);
    auto axes = rtn(at);
    reset();
    insert(when, {1000. * (sqrt(mu / length(at.r)) - at.v.Dot(axes.along)), -1000. * at.v.Dot(axes.out), 0.});
    return true;
}
bool Route::evaluate(KeplerState p, double mu, double body, std::array<KeplerState, limit>& at,
                     std::array<KeplerState, limit>& after) const {
    double start = 0;
    for (int i = 0; i < count; i++) {
        double dt = burns[i].time - start;
        auto el = elements(p, mu);
        if (dt < 0 || (el.low < body && (el.closed || el.toLow > 0.) && el.toLow <= dt))
            return false;
        p = kepler(p, dt, mu);
        at[i] = p;
        if (length(p.r) < body || length(p.r) > 2.e6)
            return false;
        p.v += rtn(p).vector(burns[i].dv) * .001;
        after[i] = p;
        start = burns[i].time;
    }
    return true;
}
double Orbit::spend(double request, bool fast) {
    if (request <= 0.)
        return 0.;
    double dv = std::min(budget(fast), request);
    propellant = std::max(0., propellant + mass() * std::expm1(-dv / exhaust(fast)));
    return dv;
}
void Orbit::reset() {
    double fuel = propellant, payload = cargo;
    auto keep = kit;
    *this = Orbit{};
    kit = keep;
    propellant = fuel;
    cargo = payload;
}

void Orbit::steer(const Control& in, double dt, const Axes& axes, V aim, bool looking) {
    V rate = looking || in.rcs ? V{} : V(in.tilt, -in.turn - in.strafe, -in.roll) * .96;
    rate += mouse;
    mouse *= exp(-dt * 12.);
    bool manual = length(rate) > .005;
    if (manual && hold >= 2)
        hold = 1;
    if (!manual && hold >= 2) {
        V desired = hold == 2   ? axes.along
                    : hold == 3 ? -axes.along
                    : hold == 4 ? axes.out
                    : hold == 7 ? -axes.out
                    : hold == 5 ? axes.normal
                    : hold == 8 ? -axes.normal
                    : hold == 9 ? -unit(aim)
                                : unit(aim);
        V target = attitude.local(desired);
        double a = acos(std::clamp(-target.z, -1., 1.));
        V axis = unit(V(0, 0, -1).Cross(target));
        if (target.z > .99 && length(axis) < .5)
            axis = V(0, 1, 0);
        rate = axis * std::min(1.6, 3.25 * a);
    }
    // Principal axes in body coordinates. Feedback is a bounded angular
    // acceleration, not a camera rotation. With SAS off free spin persists.
    V inertia = kit.inertia();
    V torque = manual || hold ? (rate - omega) * inertia * 9. : V{};
    double bound = 4.8 * 12600. / (kit.dryMass() + cargo);
    if (length(torque) > bound)
        torque = unit(torque) * bound;
    auto deriv = [&](V w) { return (torque - w.Cross(w * inertia)) / inertia; };
    V mid = omega + deriv(omega) * (.5 * dt);
    omega += deriv(mid) * dt;
    if (length(omega) > 2.4)
        omega = unit(omega) * 2.4;
    attitude = attitude * Quaternion::axis(mid * dt);
    attitude.normalize();
}
bool Orbit::save(std::ostream& o) const {
    auto vec = [&](V p) { o << p.x << " " << p.y << " " << p.z << " "; };
    o << "ORBIT " << valid << " " << approach << " " << epoch << " " << propellant << " " << cargo << " "
      << throttle << " " << burn << " " << coastRate << " " << warp << " " << hold << " " << attitude.w << " ";
    vec(attitude.v);
    vec(velocity);
    vec(omega);
    o << plan.count << " " << plan.armed << " ";
    for (int j = 0; j < plan.count; j++) {
        o << plan.burns[j].time << " ";
        vec(plan.burns[j].dv);
    }
    o << "\n";
    return bool(o);
}
bool Orbit::load(std::istream& f) {
    std::string key;
    auto vec = [&](V& a) { return bool(f >> a.x >> a.y >> a.z); };
    if (!(f >> key >> valid >> approach >> epoch >> propellant >> cargo >> throttle >> burn >> coastRate >>
          warp >> hold >> attitude.w) ||
        key != "ORBIT" || !vec(attitude.v) || !vec(velocity) || !vec(omega) || !(f >> plan.count >> plan.armed))
        return false;
    auto between = [](double a, double hi) { return a >= 0 && a <= hi; };
    if (!between(warp, 5) || !between(hold, countModes - 1) || !between(epoch, 1.e13) ||
        !between(propellant, kit.capacity() + .00001) || !between(cargo, 5.e5) || !between(throttle, 1.) ||
        !between(burn, 10.) || !between(coastRate, 2.e5) || !between(plan.count, Route::limit) ||
        !between(length(velocity), 201.) || !between(length(omega), 2.401) ||
        !(std::abs(attitude.w * attitude.w + attitude.v.Dot(attitude.v) - 1.) < 1.e-5))
        return false;
    for (int i = 0; i < plan.count; i++) {
        auto& b = plan.burns[i];
        if (!(f >> b.time) || !vec(b.dv) || !between(b.time, Route::horizon + 1.) ||
            !between(length(b.dv), 5.e4) || (i && b.time < plan.burns[i - 1].time))
            return false;
    }
    return !plan.armed || plan.count > 0;
}
} // namespace tide
