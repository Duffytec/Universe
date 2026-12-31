#include "World.h"
#include <istream>
#include <ostream>
namespace tide {
// Fourth-order integration during a fixed-inertial-direction main-engine
// firing. The propellant flow is constant. All coasts still use Kepler.
KeplerState burnPath(KeplerState p, V aim, double mass, double time, bool boost, double mu,
                     const Loadout& kit) {
    if (time <= 0.)
        return p;
    double thrust = kit.thrust(boost);
    double flow = thrust / kit.exhaust(boost);
    auto accel = [&](V r, double m) {
        double length2 = r.Dot(r);
        return aim * (.001 * thrust / m) - r * (mu / (length2 * sqrt(length2)));
    };
    const int count = std::max(1, int(ceil(time / .5)));
    const double h = time / count, dm = h * flow;
    for (int i = 0; i < count; i++) {
        auto a = accel(p.r, mass);
        auto v2 = p.v + a * (.5 * h);
        auto b = accel(p.r + p.v * (.5 * h), mass - .5 * dm);
        auto v3 = p.v + b * (.5 * h);
        auto c = accel(p.r + v2 * (.5 * h), mass - .5 * dm);
        auto v4 = p.v + c * h;
        auto d = accel(p.r + v3 * h, mass - dm);
        p.r += (p.v + (v2 + v3) * 2. + v4) * (h / 6.);
        p.v += (a + (b + c) * 2. + d) * (h / 6.);
        mass -= dm;
    }
    return p;
}
Projection Orbit::project(KeplerState p, int system, bool boost) const {
    Projection result;
    double m = mass(), dry = m - propellant, mu = gravityKm(system);
    double ve = exhaust(boost), rate = flow(boost), edge = bodies[home(system)].radiusKm + safeHeight(system);
    double last = 0.;
    for (int i = 0; i < plan.count; i++) {
        auto& node = plan.burns[i];
        auto& arc = result.program[i];
        double u = length(node.dv) / ve;
        double loss = -m * expm1(-u);
        arc.duration = arc.remaining = loss / rate;
        // Integral of t*dV divided by total dV. This is slightly later
        // than the half-time of the burn because acceleration increases.
        double centre = u < 1.e-5 ? arc.duration * (.5 + u / 12.) : m / rate - arc.duration / u;
        arc.wait = node.time - centre;
        if (i == 0)
            result.earliest = centre;
        if (arc.wait < last - 1.e-8) {
            result.status = i ? Projection::Overlap : Projection::TooEarly;
            return result;
        }
        if (m - loss < dry - 1.e-6) {
            result.status = Projection::OutOfFuel;
            return result;
        }
        auto e = elements(p, mu);
        if (e.low < edge && (e.closed || e.toLow > 0.) && e.toLow <= arc.wait - last) {
            result.status = Projection::Intercept;
            return result;
        }
        if (result.gateAt < 0.) {
            double time;
            if (encounter(p, system, arc.wait - last, time, result.portal))
                result.gateAt = last + time;
        }
        auto initial = kepler(p, arc.wait - last, mu);
        result.before[i] = initial;
        auto ideal = kepler(initial, centre, mu);
        arc.aim = u > 1.e-14 ? unit(rtn(ideal).vector(node.dv)) : rtn(ideal).along;
        result.at[i] = burnPath(initial, arc.aim, m, centre, boost, mu, kit);
        result.after[i] = p = burnPath(initial, arc.aim, m, arc.duration, boost, mu, kit);
        if (std::min({length(initial.r), length(result.at[i].r), length(p.r)}) < edge ||
            std::max({length(initial.r), length(result.at[i].r), length(p.r)}) > 2.e6) {
            result.status = Projection::Intercept;
            return result;
        }
        m -= loss;
        last = arc.wait + arc.duration;
    }
    return result;
}
void Orbit::saveSequence(std::ostream& o) const {
    bool use = plan.armed && plan.continuous;
    o << "FIRING " << use << '\n';
    if (use)
        for (int i = 0; i < plan.count; ++i) {
            const auto& a = plan.program[i];
            o << a.aim.x << " " << a.aim.y << " " << a.aim.z << " " << a.wait << " " << a.remaining << " "
              << a.duration << "\n";
        }
}
bool Orbit::loadSequence(std::istream& in, bool boost) {
    std::string head;
    if (!(in >> head >> plan.continuous) || head != "FIRING")
        return false;
    if (!plan.continuous)
        return true;
    if (!plan.armed || !plan.count)
        return false;
    double end = 0., m = mass();
    for (int i = 0; i < plan.count; ++i) {
        auto& a = plan.program[i];
        if (!(in >> a.aim.x >> a.aim.y >> a.aim.z >> a.wait >> a.remaining >> a.duration) ||
            !(fabs(length(a.aim) - 1.) < 1.e-6 && a.wait >= end - 1.e-6 && a.wait <= Route::horizon &&
              a.remaining >= 0. && a.remaining <= a.duration && a.duration <= 220.))
            return false;
        end = a.wait + a.remaining;
        m -= flow(boost) * a.remaining;
        if (m < mass() - propellant - 1.e-5)
            return false;
    }
    return true;
}
} // namespace tide
namespace tide {
double Game::slewBurn(const Control& in, double dt) {
    auto& plan = flight.plan;
    const auto& fire = plan.program[0];
    flight.hold = 6;
    // The gimbal can correct a small remaining pointing error. If
    // the attitude servos can't settle by ignition, disarm safely.
    double interval =
        fire.wait <= 1.e-9
            ? std::min(fire.remaining, dt * (in.wait ? 24. : 6.))
            : std::min(fire.wait, dt * std::clamp((fire.wait - 1.) * 1.85, 1., flight.warpLimit()));
    double rotate = std::min(interval, .15);
    while (rotate > 1.e-10) {
        double step = std::min(rotate, tick);
        flight.steer({}, step, {}, fire.aim, false);
        rotate -= step;
    }
    syncAttitude();
    if (fire.wait <= 1.e-9 && fire.remaining > 1.e-9 &&
        flight.attitude.turn({0., 0., -1.}).Dot(fire.aim) < cos(.105)) {
        plan.reset();
        flight.transferWarp = 0.;
        flight.hold = 1;
        say("姿态未对准   /   已取消点火");
        return dt;
    }
    return interval;
}
void Game::executeBurn(KeplerState& p, double dt) {
    auto& plan = flight.plan;
    const double mu = gravityKm(attractor());
    auto& a = plan.program[0];
    if (a.wait <= 1.e-9) {
        p = burnPath(p, a.aim, flight.mass(), dt, boost, mu, flight.kit);
        double prior = flight.mass();
        flight.propellant = std::max(0., flight.propellant - flight.flow(boost) * dt);
        double delta = flight.exhaust(boost) * log(prior / flight.mass());
        flight.burnCost = delta;
        flight.burn = 1.;
        a.remaining = std::max(0., a.remaining - dt);
        auto& dv = plan.burns[0].dv;
        dv = unit(dv) * std::max(0., length(dv) - delta);
    } else
        p = kepler(p, dt, mu);
    for (int i = 0; i < plan.count; ++i) {
        plan.program[i].wait = std::max(0., plan.program[i].wait - dt);
        plan.burns[i].time = std::max(0., plan.burns[i].time - dt);
    }
    if (a.wait <= 1.e-9 && a.remaining <= 1.e-9) {
        plan.erase(0);
        flight.hold = 2;
        flight.warp = 0;
        say(plan.count ? "发动机关机   /   前往下一节点" : "变轨完成   /   O 检查新轨道");
    }
}
} // namespace tide
namespace tide {
// First intersection of an osculating conic with the spherical portal.
// Only the small sector subtended by the throat can intersect. Minimise
// distance there, bisect the inbound edge and convert true anomaly to time.
bool encounter(KeplerState p, int system, double seconds, double& time, V& point) {
    if (!system || system == moonGravity || system == marsGravity || seconds < 0.)
        return false;
    double mu = gravityKm(system), k = orbitalScale(system), R = throat * k;
    V centre = (gate - core) * k;
    if (length(p.r - centre) <= R) {
        point = p.r;
        time = 0.;
        return true;
    }
    auto e = elements(p, mu);
    double d = length(centre), e0 = e.eccentricity, off = e.normal.Dot(centre);
    if (e.low > d + R || (e.closed && e.high < d - R) || std::abs(off) > R)
        return false;
    const auto h = p.r.Cross(p.v);
    double l = h.Dot(h) / mu;
    if (l < 1.e-6)
        return false;
    double span = asin(sqrt(std::max(0., (R * R - off * off) / (d * d - off * off))));
    double theta = atan2(centre.Dot(e.along), centre.Dot(e.radial));
    auto ray = [&](double a) { return e.radial * cos(a) + e.along * sin(a); };
    auto gap = [&](double a) {
        auto n = ray(a);
        double inv = 1. + e.eccentric.Dot(n);
        if (inv <= 0.)
            return 1.e30;
        auto delta = n * (l / inv) - centre;
        return delta.Dot(delta) - R * R;
    };
    double a = theta - span, b = theta + span;
    for (int i = 0; i < 28; ++i) {
        double u = (a + a + b) / 3., v = (a + b + b) / 3.;
        if (gap(u) < gap(v))
            b = v;
        else
            a = u;
    }
    b = (a + b) * .5;
    if (gap(b) > 0.)
        return false;
    a = theta - span;
    for (int i = 0; i < 34; ++i) {
        double mid = (a + b) * .5;
        if (gap(mid) < 0.)
            b = mid;
        else
            a = mid;
    }
    double f0 = atan2(-e.eccentric.Dot(e.along), e.eccentric.Dot(e.radial));
    auto elapsed = [&](double f) {
        if (fabs(e0 - 1.) < 1.e-8) {
            double D = tan(f * .5);
            return .5 * sqrt(l * l * l / mu) * D * (1. + D * D / 3.);
        }
        double axis = l / fabs(1. - e0 * e0);
        double tau = sqrt(axis * axis * axis / mu);
        if (e0 < 1.) {
            double E = atan2(sqrt(1. - e0 * e0) * sin(f), e0 + cos(f));
            return tau * (E - e0 * sin(E));
        }
        double s = sqrt(e0 * e0 - 1.) * sin(f) / (1. + e0 * cos(f));
        return tau * (e0 * s - asinh(s));
    };
    time = elapsed(f0 + b) - elapsed(f0);
    if (time < 0. && e.closed)
        time += e.period;
    if (time < 0. || time > seconds)
        return false;
    point = ray(b) * (l / (1. + e.eccentric.Dot(ray(b))));
    return true;
}
} // namespace tide
