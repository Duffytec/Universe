#include "Preview.h"
namespace tide {
namespace {
bool same(V a, V b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}
} // namespace
bool Preview::matches(const Game& g, bool continuous, bool requestMoon, KeplerState p) const {
    auto& b = g.flight;
    if (primary != g.attractor() || earth != g.earth || flight.epoch != b.epoch || thrust != continuous ||
        requested != requestMoon || boost != g.boost || flight.kit.pick != b.kit.pick ||
        flight.propellant != b.propellant || flight.cargo != b.cargo || flight.plan.count != b.plan.count ||
        !same(p.r, initial.r) || !same(p.v, initial.v))
        return false;
    for (int i = 0; i < b.plan.count; ++i) {
        auto& n = flight.plan.burns[i];
        auto& m = b.plan.burns[i];
        if (n.time != m.time || !same(n.dv, m.dv))
            return false;
    }
    return true;
}
V Preview::plot(V p, double t) const {
    return returning() ? p + moonAt(t) : p;
}
void Preview::arc(int i, KeplerState begin, double start, double end) {
    auto& a = path[i];
    a.start = start;
    a.duration = std::max(0., end);
    a.impact = false;
    a.end = 0;
    double mu = gravityKm(primary);
    for (int j = 0; j <= Leg::steps; ++j) {
        double age = a.duration * j / Leg::steps;
        V p = j == 0 ? begin.r : kepler(begin, age, mu).r;
        a.position[j] = plot(p, start + age);
        a.end = j;
        if (length(p) < cutoff) {
            a.impact = true;
            break;
        }
    }
}
bool Preview::refresh(const Game& g, bool continuous, bool requestMoon) {
    auto p = g.orbitState();
    if (matches(g, continuous, requestMoon, p))
        return false;
    flight = g.flight;
    initial = p;
    primary = g.attractor();
    boost = g.boost;
    thrust = continuous;
    requested = requestMoon;
    earth = g.earth;
    lunar = flight.lunar;
    frame = earthFrame(g.parkingEpoch());
    double mu = gravityKm(primary);
    cutoff = bodies[home(primary)].radiusKm + safeHeight(primary);
    auto& route = flight.plan;
    at = {};
    out = {};
    model = continuous ? flight.project(initial, primary, boost) : Projection{};
    finite = continuous && model.status == Projection::Clear;
    if (finite) {
        at = model.at;
        out = model.after;
        valid = true;
    } else
        valid = route.evaluate(p, mu, cutoff, at, out);
    if (!continuous && valid) {
        for (int i = 0; i < route.count; ++i) {
            double dt = 0., base = i ? route.burns[i - 1].time : 0.;
            if (encounter(i ? out[i - 1] : p, primary, route.burns[i].time - base, dt, model.portal)) {
                model.gateAt = base + dt;
                break;
            }
        }
    }
    auto now = elements(p, mu), then = valid && route.count ? elements(out[route.count - 1], mu) : now;
    bool reach = !g.system && !flight.martian && (lunar || requested || !then.closed || then.high > 230000.);
    // An inbound hyperbola already has an escape branch many hours
    // after periapsis. Fit the unedited view to the immediate encounter.
    if (lunar && p.r.Dot(p.v) < 0. && !now.closed && route.cost() < .01)
        reach = false;
    moon = reach ? predictMoon(g, flight, continuous) : MoonPass{};
    horizon = now.closed ? std::min(Route::horizon, now.period)
              : lunar    ? std::max(1800., now.toLow + 3500.)
                         : 9000.;
    span = std::max(horizon, route.count ? route.burns[route.count - 1].time * 1.18 : 0.);
    arrival = 0.;
    samples = 0;
    endOfCoast = Route::horizon;
    if (requestMoon || moon.patch.found)
        for (int i = 0; i <= 360; i++)
            lunarTrack[i] = moonAt(bodies[moonId].periodDays * 86400. * i / 360.);

    if (moon.patch.found) {
        auto state = lunar ? moon.patch.earth : moon.patch.relative;
        auto post = elements(state, lunar ? gravityKm(0) : lunarMu);
        arrival = moon.event() + std::clamp(post.toLow, 0., std::max(0., Route::horizon - moon.event()));
        span = std::min(Route::horizon, std::max(moon.event() * 1.03, arrival * 1.018));
    }
    if (moon.patch.found) {
        samples = lunar ? 256 : 130;
        for (int i = 0; i <= samples; ++i) {
            double q = 1. - double(i) / samples;
            transferred[i] = sample(moon.event() + (arrival - moon.event()) * (1. - q * q)).plot;
        }
        double entry;
        if (lunar && interceptHeight(moon.patch.earth, gravityKm(0), bodies[3].radiusKm + safeHeight(0),
                                     arrival - moon.event(), entry))
            endOfCoast = moon.event() + entry;
    } else if (valid) {
        double entry;
        int i = route.count - 1;
        double last = i < 0    ? 0.
                      : finite ? model.program[i].wait + model.program[i].duration
                               : route.burns[i].time;
        if (interceptHeight(i < 0 ? p : out[i], mu, cutoff, Route::horizon - last, entry))
            endOfCoast = last + entry;
    }
    // One unmodified revolution for editing. Later coast arcs include the
    // motion of the origin when returning from a lunar orbit.
    arc(0, p, 0., horizon);
    if (valid) {
        for (int i = 0; i < route.count; ++i) {
            auto& fire = model.program[i];
            double start = finite ? fire.wait + fire.duration : route.burns[i].time;
            double end = then.closed ? std::min(Route::horizon, then.period) : 12000.;
            if (i + 1 < route.count)
                end = (finite ? model.program[i + 1].wait : route.burns[i + 1].time) - start;
            else if (moon.patch.found)
                end = moon.patch.seconds;
            arc(i + 1, out[i], start, end);
        }
    }
    return true;
}
Preview::Sample Preview::sample(double t) const {
    t = std::max(0., t);
    double mu = gravityKm(primary);
    double mass = flight.mass(), rate = flight.flow(boost), last = 0;
    auto state = initial;
    Sample s;
    s.primary = primary;
    if (valid) {
        for (int i = 0; i < flight.plan.count; ++i) {
            auto& b = flight.plan.burns[i];
            auto& f = model.program[i];
            double start = finite ? f.wait : b.time;
            if (t < start)
                break;
            if (finite && t < start + f.duration) {
                double age = t - start;
                state = burnPath(model.before[i], f.aim, mass, age, boost, mu, flight.kit);
                mass -= rate * age;
                s.firing = true;
                last = t;
                break;
            }
            mass *= exp(-length(b.dv) / flight.exhaust(boost));
            state = out[i];
            last = finite ? start + f.duration : b.time;
        }
    }
    s.fuel = mass - (flight.mass() - flight.propellant);
    if (moon.patch.found && t >= moon.event()) {
        s.primary = lunar ? 0 : moonGravity;
        s.state =
            kepler(lunar ? moon.patch.earth : moon.patch.relative, t - moon.event(), gravityKm(s.primary));
        s.plot = lunar ? s.state.r : s.state.r + moonAt(t);
    } else {
        s.state = t > last ? kepler(state, t - last, mu) : state;
        s.plot = plot(s.state.r, t);
    }
    return s;
}
} // namespace tide
