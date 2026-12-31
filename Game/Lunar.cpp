#include "World.h"
#include <limits>

namespace tide {
namespace {
constexpr double day = 86400.;
constexpr double earthMu = 398600.435507;
KeplerState ephemeris(double t, const EarthFrame& frame) {
    // Differentiate the same interpolated orbit used by the sky and atlas.
    constexpr double span = 8.;
    return {frame.local(moonOffset(t)),
            frame.local((moonOffset(t + span) - moonOffset(t - span)) / (2. * span))};
}
KeplerState plus(KeplerState a, KeplerState b) {
    return {a.r + b.r, a.v + b.v};
}
KeplerState minus(KeplerState a, KeplerState b) {
    return {a.r - b.r, a.v - b.v};
}
V components(Axes axes, V v) {
    return {axes.along.Dot(v), axes.out.Dot(v), axes.normal.Dot(v)};
}
bool terminal(const Game& g, const Orbit& ship, bool finite, double& at, KeplerState& state) {
    int gravity = ship.lunar ? moonGravity : 0;
    state = g.orbitState();
    at = 0.;
    int n = ship.plan.count - 1;
    if (n < 0)
        return true;
    if (finite) {
        auto p = ship.project(state, gravity, g.boost);
        if (p.status != Projection::Clear || p.gateAt >= 0.)
            return false;
        at = p.program[n].wait + p.program[n].duration;
        state = p.after[n];
        return true;
    }
    std::array<KeplerState, Route::limit> a, b;
    if (!ship.plan.evaluate(state, gravityKm(gravity), bodies[home(gravity)].radiusKm + safeHeight(gravity), a,
                            b))
        return false;
    at = ship.plan.burns[n].time;
    state = b[n];
    return true;
}
} // namespace
KeplerState lunarState(double earth, double epoch) {
    return ephemeris(earth, earthFrame(epoch));
}
double LunarPatch::periapsis() const {
    return found ? elements(relative, lunarMu).low - bodies[moonId].radiusKm : 0.;
}
LunarPatch findPatch(KeplerState p, double earth, double epoch, bool leaving, double span) {
    LunarPatch result;
    if (!lunarData() || span < 0.)
        return result;
    double mu = leaving ? lunarMu : earthMu;
    auto el = elements(p, mu);
    if (el.closed && el.high < (leaving ? lunarBoundary : 230000.))
        return result;
    auto frame = earthFrame(epoch);
    auto sample = [&](double t) {
        V r = kepler(p, t, mu).r;
        if (leaving)
            return lunarBoundary - length(r);
        return length(r - frame.local(moonOffset(earth + t))) - lunarBoundary;
    };
    auto commit = [&](double t) {
        result.seconds = t;
        result.found = true;
        result.moon = ephemeris(earth + t, frame);
        auto q = kepler(p, t, mu);
        if (leaving) {
            result.relative = q;
            result.earth = plus(q, result.moon);
        } else {
            result.earth = q;
            result.relative = minus(q, result.moon);
        }
    };
    double a = 0., da = sample(0.);
    if (da <= 0.) {
        commit(0.);
        return result;
    }
    double stop = std::min(span, 22. * day);
    if (leaving && el.closed)
        stop = std::min(stop, el.period);
    if (!leaving && el.low < 6471. && el.toLow > 0.)
        stop = std::min(stop, el.toLow);
    // Far away the distance to the surface bounds each search interval.
    // Near tangencies check the minimum rather than skipping a narrow pass.
    double cap = std::max(4., sqrt(std::max(0., 2. * el.energy) + 5.) + 1.8);
    for (double t = 0.; t < stop;) {
        double b = std::min(stop, t + std::clamp(da / cap, 120., 10800.)), db = sample(b);
        if (db > 0. && std::min(da, db) < cap * 120. && b - a > 3.) {
            double left = t, right = b;
            for (int i = 0; i < 13; ++i) {
                double m = (left * 2. + right) / 3., n = (left + 2. * right) / 3.;
                if (sample(m) < sample(n))
                    right = n;
                else
                    left = m;
            }
            double closest = (left + right) * .5;
            if (sample(closest) <= 0.) {
                b = closest;
                db = 0.;
            }
        }
        if (db <= 0.) {
            for (int i = 0; i < 42 && b - a > 1.e-7; ++i) {
                double mid = (a + b) * .5;
                if (sample(mid) <= 0.)
                    b = mid;
                else
                    a = mid;
            }
            commit(b);
            return result;
        }
        a = b;
        t = b;
        da = db;
    }
    return result;
}
MoonPass predictMoon(const Game& g, const Orbit& f, bool continuous) {
    MoonPass pred;
    pred.leaving = f.lunar;
    if (g.system || f.martian || !lunarData() || g.phase != Phase::Space ||
        !terminal(g, f, continuous, pred.injection, pred.start))
        return pred;
    pred.patch =
        findPatch(pred.start, g.earth + pred.injection, f.epoch, f.lunar, f.lunar ? 6. * day : 9. * day);
    pred.cost = f.plan.cost();
    if (pred.patch.found) {
        auto state = f.lunar ? pred.patch.earth : pred.patch.relative;
        double mu = f.lunar ? earthMu : lunarMu;
        auto el = elements(state, mu);
        pred.floor = el.low - bodies[f.lunar ? 3 : moonId].radiusKm;
        if (!f.lunar && el.low > 1.)
            pred.capture = 1000. * (length(state.r.Cross(state.v)) / el.low - sqrt(lunarMu / el.low));
    }
    return pred;
}
namespace {
// Choose perigee and injection energy so the apoapsis leg reaches the
// projected position of the moving Moon. Remaining cross-track velocity
// is cheap at the subsequent high-altitude correction.
struct Window {
    double time = 0., arrival = 0., loss = 0., speed = 0., rank = 0.;
};
bool departure(KeplerState start, const Apsides& el, const EarthFrame& frame, double now, double wait,
               double fraction, Window& result) {
    double r = el.semiMajor, dt = wait + 4. * day, period = el.period;
    auto axes = rtn(start);
    double cruise = 0., delay = 0., speed = 0., loss = 0.;
    for (int i = 0; i < 4; i++) {
        V goal = frame.local(moonOffset(now + dt));
        double end = length(goal);
        double amin = .5 * (end + r);
        cruise = fraction * pi * sqrt(amin * amin * amin / earthMu);
        // Classical eccentric anomaly for the outbound radius, bracketed
        // above the minimum-energy half ellipse. No trajectory sampling.
        double lo = amin, hi = amin * 6.;
        for (int j = 0; j < 26; j++) {
            double a = .5 * (lo + hi), e = 1. - r / a;
            double E = acos(std::clamp((1. - end / a) / e, -1., 1.));
            double span = sqrt(a * a * a / earthMu) * (E - e * sin(E));
            if (span > cruise)
                lo = a;
            else
                hi = a;
        }
        speed = sqrt(earthMu * (2. / r - 1. / hi));
        double e = 1. - r / hi, travel = acos(std::clamp((r * (1. + e) / end - 1.) / e, -1., 1.));
        double target = atan2(goal.Dot(axes.along), goal.Dot(axes.out));
        double startAngle = wrap(target - travel);
        double base = startAngle * period / (2. * pi);
        delay = base + period * round((wait - base) / period);
        if (delay < 150.)
            delay += period;
        dt = delay + cruise;
        loss = fabs(unit(goal).Dot(axes.normal));
    }
    if (dt > Route::horizon || delay < 135.)
        return false;
    result = {delay, dt, loss, speed, loss + .006 * wait / day};
    return true;
}
// Convert the Lambert velocity into an actual second engine firing. The
// Lambert endpoint includes an impact-plane offset. Aim for the prescribed
// selenocentric periapsis using the *executed* orbit, including finite burns.
bool approach(const Game& g, Orbit& work, bool finite, const Window& window, double altitude, MoonPass& pass) {
    auto p = kepler(g.orbitState(), window.time, earthMu);
    work.plan.reset();
    auto axes = rtn(p);
    double v1 = sqrt(
        std::max(0., window.speed * window.speed +
                         2. * earthMu * (1. / length(p.r) - 1. / elements(g.orbitState(), earthMu).semiMajor)));
    work.plan.insert(window.time, components(axes, axes.along * v1 - p.v) * 1000.);
    double begin = 0.;
    if (!terminal(g, work, finite, begin, p))
        return false;
    constexpr double after = .185;
    double mid = window.time + after * (window.arrival - window.time);
    auto coast = kepler(p, mid - begin, earthMu);
    if (length(coast.r) < 50000.)
        return false;
    const double dt = window.arrival - mid;
    auto moon = lunarState(g.earth + window.arrival, work.epoch);
    V line;
    if (!lambert(coast.r, moon.r, dt, earthMu, line))
        return false;
    auto arrival = kepler({coast.r, line}, dt, earthMu);
    V vinf = arrival.v - moon.v;
    if (length(vinf) < .1)
        return false;
    V pole = unit(moon.r.Cross(moon.v)), bdir = unit(vinf.Cross(pole));
    if (length(bdir) < .999)
        return false;
    auto basis = rtn(coast);
    const int index = work.plan.insert(mid, {});
    double r = bodies[moonId].radiusKm + altitude;
    double impact = sqrt(r * r + 2. * lunarMu * r / vinf.GetSquaredLength());
    auto run = [&](double b) {
        V correction;
        if (!lambert(coast.r, moon.r + bdir * b, dt, earthMu, correction))
            return 1.e10;
        work.plan.burns[index].dv = components(basis, correction - coast.v) * 1000.;
        pass = predictMoon(g, work, finite);
        if (!pass.patch.found || pass.patch.relative.r.Dot(pass.patch.relative.v) >= 0.)
            return 1.e10;
        pass.correction = length(work.plan.burns[index].dv);
        return pass.floor - altitude;
    };
    double prev = impact, ep = run(prev);
    if (fabs(ep) > .1) {
        double next = impact + std::clamp(-ep * .82, -impact * .6, impact * 1.2);
        for (int k = 0; k < 10; k++) {
            double en = run(next);
            if (fabs(en) < .015)
                break;
            if (en > 1.e9 || std::abs(en - ep) < 1.e-9)
                return false;
            double candidate = next - en * (next - prev) / (en - ep);
            prev = next;
            ep = en;
            next = std::clamp(candidate, -4. * impact, 4. * impact);
        }
    }
    return pass.patch.found && fabs(pass.floor - altitude) < .2 && pass.capture > 0. && pass.capture < 2200.;
}
} // namespace

bool targetMoon(const Game& g, Orbit& work, bool finite, double altitude, MoonPass& pass) {
    if (g.system || work.lunar || work.martian || !lunarData() || g.phase != Phase::Space || altitude < 25. ||
        altitude > 6000.)
        return false;
    auto p = g.orbitState();
    auto el = elements(p, earthMu);
    if (!el.closed || el.eccentricity > .065 || el.low < 6471. || el.high > 35000.)
        return false;
    auto frame = earthFrame(work.epoch);
    std::array<Window, 168> options;
    int count = 0;
    for (int j = 0; j < 84; ++j)
        for (double ratio : {.78, .92}) {
            Window test;
            if (departure(p, el, frame, g.earth, j * .2 * day, ratio, test))
                options[count++] = test;
        }
    std::sort(options.begin(), options.begin() + count,
              [](const auto& a, const auto& b) { return a.rank < b.rank; });
    Orbit probe = work;
    double best = std::numeric_limits<double>::infinity();
    int hits = 0;
    for (int i = 0; i < count && hits < 8; ++i) {
        MoonPass hit;
        if (!approach(g, probe, finite, options[i], altitude, hit))
            continue;
        ++hits;
        // Favour an earlier departure if it costs only a few metres per second.
        double cost = hit.cost + hit.capture;
        double effort = cost + std::max(0., cost - probe.budget(g.boost)) * 5. + 7. * options[i].time / day;
        if (effort < best) {
            best = effort;
            pass = hit;
            work.plan = probe.plan;
        }
    }
    return std::isfinite(best);
}
bool brakeMoon(const Game& g, Orbit& work, bool finite) {
    if (!work.lunar || g.system || g.phase != Phase::Space)
        return false;
    auto p = g.orbitState();
    auto el = elements(p, lunarMu);
    if (el.low < bodies[moonId].radiusKm + lunarFloor || el.toLow < 50. || el.toLow > Route::horizon - 80.)
        return false;
    double dv = 1000. * (sqrt(lunarMu / el.low) - length(p.r.Cross(p.v)) / el.low);
    if (-dv > work.budget(g.boost))
        return false;
    Orbit trial = work;
    trial.plan.reset();
    trial.plan.insert(el.toLow, {dv, 0., 0.});
    if (finite) {
        // Differential correction removes the small residual eccentricity
        // left by a long firing centred around the approach periapsis.
        auto& node = trial.plan.burns[0];
        for (int i = 0; i < 6; ++i) {
            auto pred = trial.project(p, moonGravity, g.boost);
            if (pred.status != Projection::Clear)
                return false;
            auto q = pred.after[0];
            auto miss = rtn(q).along * sqrt(lunarMu / length(q.r)) - q.v;
            if (length(miss) < 1.e-8)
                break;
            node.dv += components(rtn(kepler(p, node.time, lunarMu)), miss) * 1000.;
        }
    }
    work.plan = trial.plan;
    return true;
}
} // namespace tide

namespace tide {
double Game::limitPatch(double step) const {
    if (!lunarData() || step < .025)
        return step;
    auto p = orbitState();
    if (flight.lunar) {
        auto el = elements(p, lunarMu);
        if (el.low < bodies[moonId].radiusKm + lunarFloor && el.toLow <= step && p.v.Dot(p.r) < 0.) {
            double hit;
            if (interceptHeight(p, lunarMu, bodies[moonId].radiusKm + lunarFloor, step, hit))
                step = std::min(step, hit + .000001);
        }
        if (el.closed && el.high < lunarBoundary)
            return step;
    }
    double distance = flight.lunar ? lunarBoundary - length(p.r)
                                   : length(p.r - lunarState(earth, flight.epoch).r) - lunarBoundary;
    if (distance > (length(p.v) + 2.) * step + 1.)
        return step;
    auto patch = findPatch(p, earth, flight.epoch, flight.lunar, step);
    return patch.found ? std::min(step, patch.seconds + .00001) : step;
}
void Game::changePrimary(KeplerState p, KeplerState moon, bool inMoon) {
    KeplerState geo = inMoon ? p : plus(p, moon);
    KeplerState local = inMoon ? minus(p, moon) : p;
    flight.lunar = inMoon;
    flight.velocity = inMoon ? local.v : geo.v;
    ship.pos = core + geo.r / orbitalScale(0);
    velocity = length(flight.velocity);
    flight.plan.reset();
    flight.warp = 0;
    bool carry = !inMoon && flight.transferWarp > 0. && flight.returning;
    flight.transferWarp = 0.;
    if (carry) {
        auto orbit = elements(geo, earthMu);
        double t = 0.;
        if (orbit.toLow < day * 9. && interceptHeight(geo, earthMu, 6471., orbit.toLow, t))
            flight.transferWarp = t + 1.;
    }
    flight.hold = 1;
    focus = inMoon ? moonId : 3;
    if (inMoon) {
        auto q = elements(local, lunarMu);
        say(q.low < bodies[moonId].radiusKm + lunarFloor ? "月面接近   /   抬高近月点"
                                                         : "进入月球引力区   /   O  5  近月制动");
    } else
        say("离开月球引力区   /   恢复地心轨道");
}
bool Game::applyPatch(KeplerState p) {
    if (!lunarData())
        return false;
    auto moon = lunarState(earth, flight.epoch);
    if (!flight.lunar) {
        auto local = minus(p, moon);
        if (length(local.r) > lunarBoundary || local.r.Dot(local.v) >= 0.)
            return false;
        changePrimary(p, moon, true);
        return true;
    }
    if (length(p.r) >= lunarBoundary && p.r.Dot(p.v) > 0.) {
        changePrimary(p, moon, false);
        return true;
    }
    ship.pos = core + (p.r + moon.r) / orbitalScale(0);
    flight.velocity = p.v;
    velocity = length(p.v);
    if (length(p.r) <= bodies[moonId].radiusKm + lunarFloor + 1.) {
        flight.plan.reset();
        descendRock();
    }
    return true;
}
} // namespace tide

namespace tide {
// Trans-Earth injection from a nearly circular low lunar orbit.
// Match the radial, tangential and out-of-plane components at sphere exit,
// including the Moon's velocity at that time. Differential correction varies
// ignition phase and two burn components. A single firing suffices in the
// plane populated by the prograde arrival preset.
bool departMoon(const Game& g, Orbit& work, bool finite, double perigee, MoonPass& result) {
    if (g.system || !work.lunar || g.phase != Phase::Space || !lunarData() || perigee < 20. || perigee > 40000.)
        return false;
    auto p = g.orbitState();
    auto initial = elements(p, lunarMu);
    if (!initial.closed || initial.eccentricity > .08 || initial.high > 20000.)
        return false;
    double endRadius = bodies[3].radiusKm + perigee;
    double rate = 2. * pi / initial.period, radius = initial.semiMajor;
    auto ref = lunarState(g.earth, work.epoch);
    auto axes = rtn(ref);
    auto base = rtn(p);
    Orbit trial = work;
    double best = std::numeric_limits<double>::infinity();
    for (double inward : {.21, .34, .13, .47}) {
        auto terminalSpeed = [&](double r) {
            return sqrt((2. * earthMu * (1. / endRadius - 1. / r) + inward * inward) /
                        ((r / endRadius) * (r / endRadius) - 1.));
        };
        V far = axes.along * terminalSpeed(length(ref.r)) - axes.out * inward - ref.v;
        double speed = sqrt(2. * lunarMu / radius + far.GetSquaredLength());
        double f = acos(-1. / (1. + radius * far.GetSquaredLength() / lunarMu));
        double phase = wrap(atan2(far.Dot(base.along), far.Dot(base.out)) - f);
        if (phase < rate * 165.)
            phase += 2. * pi;
        V x(phase, speed - sqrt(lunarMu / radius), far.Dot(initial.normal));
        MoonPass check;
        auto simulate = [&](V v, V& miss) {
            double t = v.x / rate;
            if (t < 135.)
                t += initial.period;
            if (t < 80.)
                return false;
            trial.plan.reset();
            trial.plan.insert(t, {v.y * 1000., 0., v.z * 1000.});
            check = predictMoon(g, trial, finite);
            if (!check.patch.found)
                return false;
            auto event = check.patch.earth;
            V up = unit(event.r), forward = unit(rtn(check.patch.moon).normal.Cross(up)),
              normal = unit(up.Cross(forward));
            miss = {event.v.Dot(up) + inward, event.v.Dot(forward) - terminalSpeed(length(event.r)),
                    event.v.Dot(normal)};
            return true;
        };
        for (int iter = 0; iter < 12; iter++) {
            V miss;
            if (!simulate(x, miss))
                break;
            if (length(miss) < 1.e-8) {
                if (fabs(check.floor - perigee) > .05 || check.cost > trial.budget(g.boost))
                    break;
                auto back = elements(check.patch.earth, earthMu);
                double time;
                V point;
                if (!back.closed || back.toLow > 9. * day ||
                    encounter(check.patch.earth, 0, back.toLow, time, point))
                    break;
                double rank = check.cost + back.toLow / 86400. * 6.;
                if (rank < best) {
                    best = rank;
                    work.plan = trial.plan;
                    result = check;
                }
                break;
            }
            V a, b, c;
            double h = .00001;
            if (!simulate(x + V(h, 0., 0.), a) || !simulate(x + V(0., h, 0.), b) ||
                !simulate(x + V(0., 0., h), c))
                break;
            a = (a - miss) / h;
            b = (b - miss) / h;
            c = (c - miss) / h;
            double det = a.Dot(b.Cross(c));
            if (fabs(det) < 1.e-9)
                break;
            V step(miss.Dot(b.Cross(c)), miss.Dot(c.Cross(a)), miss.Dot(a.Cross(b)));
            step = step / det;
            if (length(step) > .48)
                step = unit(step) * .48;
            x -= step;
        }
    }
    return std::isfinite(best);
}
} // namespace tide
