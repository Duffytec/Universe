#include "World.h"
#include "Landscape.h"
#include <istream>
#include <ostream>
#include "RangeDeck.h"
namespace tide {
namespace {
constexpr double g0 = 9.80665, rad = pi / 180., cap = 37.;
V tangent(V p) {
    return unit(V(0., 1., 0.).Cross(p));
}
constexpr double turnRate = 7.292115e-5;
double bearing(double a) {
    return a - 360. * std::floor(a / 360.);
}
} // namespace
const Spaceport& spaceport(int index) {
    // Original offshore facilities in the five coastal launch regions.
    // Deck centres fall on open water in the shipped terrain grid.
    static const auto ports = [] {
        std::array<Spaceport, spaceports + 1> data{};
        auto put = [&](int id, const char* name, const char* code, double lon, double lat) {
            Geo place = id ? Geo{lon * rad, lat * rad} : harbour;
            V deck = id ? groundPoint(place) : launchDeck;
            deck.y = 4.;
            double angle = id ? gridNorth(deck) : gridAngle;
            V spin = V(sin(angle) * cos(place.lat), sin(place.lat), -cos(angle) * cos(place.lat)) * turnRate;
            Quaternion q = Quaternion::axis({0., -gridAngle, 0.}) * Quaternion::axis({harbour.lat, 0., 0.}) *
                           Quaternion::axis({0., 0., harbour.lon - place.lon}) *
                           Quaternion::axis({-place.lat, 0., 0.}) * Quaternion::axis({0., angle, 0.});
            q.normalize();
            data[id] = {name, code, place, deck, angle, spin, id ? q : Quaternion{}};
        };
        put(0, "昼岸旧港", "00", 0., 0.);
        put(1, "文昌", "WC", 110.97326, 19.59702);
        put(2, "种子岛", "TN", 130.97483, 30.39832);
        put(3, "马希亚", "MH", 177.8994, -39.27906);
        put(4, "肯尼迪", "KC", -80.58354, 28.60894);
        put(5, "库鲁", "KR", -52.67756, 5.32971);
        return data;
    }();
    return ports.at(index);
}
V groundSpin() {
    double c = cos(harbour.lat);
    return V(sin(gridAngle) * c, sin(harbour.lat), -cos(gridAngle) * c) * turnRate;
}
CutoffArc::CutoffArc(KeplerState state) : start(state), orbit(elements(state, gravityKm(0))) {
    const double R = bodies[3].radiusKm, mu = gravityKm(0);
    double rv = start.r.Dot(start.v), r = length(start.r);
    double e = orbit.eccentricity;
    collision = orbit.low < R && (orbit.energy < 0. || rv < 0.);
    if (orbit.energy >= -1.e-10) {
        // Escape preview is limited to 90 min unless the descending branch
        // reaches the surface first. Barker's equation covers the parabolic
        // limit, including the degenerate radial case (periapsis = 0).
        seconds = 5400.;
        if (collision) {
            auto untilPeri = [&](double radius) {
                double d = std::max(0., radius - orbit.low);
                if (orbit.energy < 1.e-6)
                    return sqrt(2. * d / mu) * (orbit.low + d / 3.);
                double a = .5 * mu / orbit.energy;
                double es = sqrt(d / a * (2. + (radius + orbit.low) / a));
                return a * sqrt(a / mu) * (es - asinh(es / e));
            };
            seconds = std::max(0., untilPeri(r) - untilPeri(R));
        }
        return;
    }
    if (!orbit.closed) {
        // Radial fall from rest has e=1 but still has a finite period.
        orbit.semiMajor = -.5 * mu / orbit.energy;
        orbit.period = 2. * pi * orbit.semiMajor * sqrt(orbit.semiMajor / mu);
        orbit.high = 2. * orbit.semiMajor;
        orbit.toHigh = 0.;
        e = orbit.eccentricity = 1.;
    }
    double a = orbit.semiMajor;
    V peri = e > 1.e-10 ? unit(orbit.eccentric) : orbit.radial;
    u = peri * a;
    v = orbit.normal.Cross(peri) * (a * sqrt(std::max(0., (1. - e) * (1. + e))));
    centre = -u * e;
    initial = e > 1.e-10 ? atan2(rv / sqrt(mu * a), 1. - r / a) : 0.;
    if (initial < 0.)
        initial += 2. * pi;
    span = 2. * pi;
    if (collision) {
        double hit = 2. * pi - acos(std::clamp((1. - R / a) / std::max(e, 1.e-12), -1., 1.));
        span = std::clamp(hit - initial, 0., 2. * pi);
        if (r <= R + 1.e-8 && rv <= 0.)
            span = 0.;
    }
    seconds = elapsed(1.);
}
V CutoffArc::point(double f) const {
    if (f <= 0.)
        return start.r;
    if (orbit.period == 0.)
        return kepler(start, seconds * f, gravityKm(0)).r;
    double E = initial + span * f;
    return centre + u * cos(E) + v * sin(E);
}
double CutoffArc::elapsed(double f) const {
    if (orbit.period == 0.)
        return seconds * f;
    return (f * span - orbit.eccentricity * (sin(initial + f * span) - sin(initial))) * orbit.period /
           (2. * pi);
}
Air atmosphere(double z) {
    // 1976 standard atmosphere layer base heights, temperature lapse rates,
    // temperatures and pressures. Hydrostatic isothermal / gradient layers.
    if (z >= 120000.)
        return {0., 0., 295.};
    struct Layer {
        double h, T, p, lapse;
    };
    constexpr Layer layer[] = {{0., 288.15, 101325., -.0065},    {11000., 216.65, 22632.06, 0.},
                               {20000., 216.65, 5474.89, .001},  {32000., 228.65, 868.019, .0028},
                               {47000., 270.65, 110.906, 0.},    {51000., 270.65, 66.9389, -.0028},
                               {71000., 214.65, 3.95642, -.002}, {84852., 186.946, .373384, 0.}};
    z = std::max(0., z);
    double h = z * 6356766. / (6356766. + z);
    int i = 0;
    while (i < 7 && h >= layer[i + 1].h)
        ++i;
    auto l = layer[i];
    constexpr double R = 287.05287;
    double dh = h - l.h, T = l.T + l.lapse * dh;
    double p = l.p * (l.lapse == 0. ? exp(-g0 * dh / (R * T)) : pow(l.T / T, g0 / (R * l.lapse)));
    return {p / (R * T), p, sqrt(1.4 * R * T)};
}
int TurnProgram::next(double km) const {
    int n = 0;
    while (n < count && points[n].km < km)
        ++n;
    return n;
}
double TurnProgram::at(double km) const {
    int i = next(km);
    if (i == count)
        return points.back().pitch;
    Knot a = i ? points[i - 1] : Knot{0., 90.};
    Knot b = points[i];
    double u = saturate((km - a.km) / (b.km - a.km));
    return a.pitch + (b.pitch - a.pitch) * u;
}
void TurnProgram::adjust(int i, double delta, double tilt) {
    if (i < 0 || i >= count)
        return;
    auto& p = points[i];
    p.km = std::clamp(p.km + delta, (i ? points[i - 1].km : 0.) + .1,
                      (i + 1 < count ? points[i + 1].km - .1 : 720.));
    p.pitch = std::clamp(p.pitch + tilt, -28., 90.);
}
bool TurnProgram::valid() const {
    double prev = 0.;
    for (auto& p : points) {
        if (!(p.km >= prev + .09999 && p.km <= 720. && p.pitch >= -28. && p.pitch <= 90.))
            return false;
        prev = p.km;
    }
    return true;
}
double Ascent::fullTwr(double orbiter) const {
    double r = length(p.r);
    double F = stage().thrust(atmosphere(altitude() * 1000.).pressure / 101325.);
    return F / (mass(orbiter) * gravityKm(0) * 1000. / (r * r));
}
void Ascent::setPower(double v) {
    throttle = saturate(v);
    warp = 0;
}
void Ascent::enableGuide(bool yes) {
    guided = yes;
    program = false;
    if (yes)
        axes.hold = Axes::Damping;
    warp = 0;
    if (!running) {
        armed = false;
        throttle = yes ? 1. : 0.;
    }
    pitchRate = yawRate = 0.;
}
void Ascent::configure(double m, double km, double az) {
    if (running)
        return;
    Ascent old = *this;
    setup(m, km, az);
    if (old.customTurn) {
        turn = old.turn;
        customTurn = true;
        forecast = predictTurn(m, turn);
    } else
        tune(m);
    guided = old.guided;
    axes = old.axes;
    armed = old.armed;
    program = old.program;
    throttle = old.throttle;
    warp = old.warp;
}
double Ascent::cutoff() const {
    auto up = unit(p.r);
    return (sqrt(gravityKm(0) / length(p.r)) - length(p.v - up * p.v.Dot(up))) * 1000.;
}
// First-order time for the tangential speed deficit to vanish, derived
// from d|h|/dt = r*a_t and d(sqrt(mu/r))/dt = -0.5*vc*v_r/r.
// Advisory only near insertion. No guidance reads this estimate.
double Ascent::cutoffSeconds(double orbiter) const {
    if (!level || throttle <= 0. || fuel <= 0. || altitude() < 120.)
        return -1.;
    double r = length(p.r), vc = sqrt(gravityKm(0) / r);
    V up = p.r / r;
    double vr = up.Dot(p.v);
    V horizontal = p.v - up * vr;
    double vt = length(horizontal);
    const auto& motor = stage();
    double thrust = motor.thrust(0.) * throttle;
    double closing =
        thrust / mass(orbiter) * propulsiveAxis().Dot(unit(horizontal)) - (vt - .5 * vc) * vr * 1000. / r;
    if (closing <= .01 || vt > vc)
        return -1.;
    double seconds = 1000. * (vc - vt) / closing;
    return seconds * thrust > fuel * g0 * motor.isp(0.) ? -1. : seconds;
}
// Reference trajectory at full throttle and immediate staging. It is a
// preview: it never applies a force, triggers separation or cuts the engine.
Ascent::Trial Ascent::predictTurn(double m, const TurnProgram& law) const {
    Ascent s = *this;
    s.running = true;
    s.armed = false;
    s.manual(true);
    s.turn = law;
    s.throttle = 1.;
    double gap = s.cutoff();
    auto done = Flying;
    while (done == Flying && s.age < 790.) {
        double dt = gap < 120. ? .044 : .17;
        if (!s.level && s.fuel < 640.) {
            double P = atmosphere(s.altitude() * 1000.).pressure / 101325.;
            dt = std::min(dt, s.fuel * g0 * s.stage().isp(P) / s.stage().thrust(P));
            dt = std::max(.0001, dt);
        }
        KeplerState old = s.p;
        done = s.integrate({}, dt, m);
        if (done == Flying && !s.level && s.fuel < 1e-7) {
            s.separate();
            s.throttle = 1.;
        }
        double next = s.cutoff();
        if (next < .001 && gap > 0.) {
            double f = saturate(gap / std::max(.00001, gap - next));
            s.p = {mix(old.r, s.p.r, f), mix(old.v, s.p.v, f)};
            s.age -= (1. - f) * dt;
            gap = 0.;
            break;
        }
        gap = next;
    }
    double r = bodies[3].radiusKm;
    auto e = elements(s.p, gravityKm(0));
    Trial t;
    t.injection = s.p;
    t.maximum = s.maxQ;
    t.elapsed = s.age;
    t.h = s.altitude();
    t.vr = 1000. * unit(s.p.r).Dot(s.p.v);
    t.speed = length(s.p.v) * 1000.;
    t.fuel = s.fuel;
    t.low = e.low - r;
    t.high = e.closed ? e.high - r : 1.e6;
    t.closed = done != Abort && e.closed && t.low > safeHeight(0) && fabs(gap) < .01;
    return t;
}
// Solve only the two broad pitch trims of a nominal gravity turn on
// the pad. Both the knot altitudes and their angles then belong to the pilot.
void Ascent::tune(double m) {
    customTurn = false;
    auto shape = [&](double lo, double hi) {
        TurnProgram path;
        for (int i = 2; i < TurnProgram::count; i++) {
            auto& k = path.points[i];
            double w = smooth((k.km - 86.) / 154.);
            k.pitch = std::clamp(k.pitch + lo * (1. - w) + hi * w, -25., 88.);
        }
        return path;
    };
    double lo = 5.5 + (target - 300.) * .082, hi = 7.8 + (target - 300.) * .018;
    double best = 1.e12;
    for (int i = 0; i < 6; ++i) {
        auto path = shape(lo, hi);
        auto p = predictTurn(m, path);
        double x = p.h - target, y = p.vr;
        double error = hypot(x, y * .16);
        if (error < best) {
            best = error;
            turn = path;
            forecast = p;
        }
        if (error < .12 || p.elapsed < 275.)
            break;
        double d = .12;
        auto a = predictTurn(m, shape(lo + d, hi));
        auto b = predictTurn(m, shape(lo, hi + d));
        double xx = (a.h - p.h) / d, xy = (b.h - p.h) / d, yx = (a.vr - y) / d, yy = (b.vr - y) / d;
        double det = xx * yy - xy * yx;
        if (fabs(det) < .01)
            break;
        lo += std::clamp((xy * y - x * yy) / det, -7., 7.);
        hi += std::clamp((x * yx - xx * y) / det, -8., 8.);
    }
}
void Ascent::savePilot(std::ostream& f) const {
    f << "TURN " << armed << " " << program << " " << customTurn << " " << pitchRate << " " << yawRate;
    for (auto v : turn.points)
        f << " " << v.km << " " << v.pitch;
    f << "\n";
}
bool Ascent::loadPilot(std::istream& f) {
    std::string tag;
    if (!(f >> tag >> armed >> program >> customTurn >> pitchRate >> yawRate) || tag != "TURN" ||
        !(fabs(pitchRate) < 12. && fabs(yawRate) < 12.) || (armed && (running || guided)) ||
        (program && guided))
        return false;
    for (auto& v : turn.points)
        if (!(f >> v.km >> v.pitch))
            return false;
    return turn.valid();
}
double Ascent::altitude() const {
    return length(p.r) - bodies[3].radiusKm;
}
double Ascent::mass(double orbiter) const {
    return orbiter + fuel + stage().empty + (!level ? kit.stack(1).loadedFuel + kit.stack(1).empty : 0.);
}
double Ascent::stageReserve(double orbiter, double pressurePa) const {
    return g0 * stage().isp(pressurePa / 101325.) * log1p(fuel / (mass(orbiter) - fuel));
}
double Ascent::reserve(double orbiter) const {
    double m = mass(orbiter);
    return g0 *
           (stage().impulse * log(m / (m - fuel)) +
            (!level ? kit.stack(1).impulse * log1p(kit.stack(1).loadedFuel / (orbiter + kit.stack(1).empty))
                    : 0.));
}
V Ascent::along() const {
    V up = unit(p.r);
    const V plane = tangent(forward(port().north + heading * rad));
    V dir = plane.Cross(up);
    return length(dir) > .01 ? unit(dir) : rtn(p).along;
}
V Ascent::direction() const {
    if (axes.active)
        return axes.q.turn({0., 0., -1.});
    return unit(p.r) * sin(pitch * rad) + along() * cos(pitch * rad);
}
void Ascent::setup(double orbiter, double km, double az) {
    auto stock = kit;
    int savedRange = rangeId;
    *this = Ascent{};
    rangeId = savedRange;
    kit = stock;
    fuel = kit.stack(0).loadedFuel;
    target = std::clamp(km, 180., 500.);
    heading = bearing(az);
    p.r = {0., bodies[3].radiusKm, 0.};
    p.v = port().spin.Cross(p.r);
    Ascent sim = *this;
    sim.running = true;
    Result result = Flying;
    while (result == Flying && sim.age < 720.)
        result = sim.integrate({}, length(sim.p.v) > 7.4 ? .04 : .17, orbiter);
    auto orbit = elements(sim.p, gravityKm(0));
    predicted = sim.fuel;
    estimate = sim.age;
    reachable = result == Release && orbit.closed && fabs(orbit.low - bodies[3].radiusKm - target) < 3. &&
                fabs(orbit.high - bodies[3].radiusKm - target) < 3.;
}
bool Ascent::separate() {
    if (level != 0)
        return false;
    level = 1;
    vectoring = {};
    exhaustMean = {0., 0., 1.};
    fuel = kit.stack(1).loadedFuel;
    since = 0.;
    if (guided)
        throttle = 1.;
    warp = guided ? warp : 0;
    return true;
}
Ascent::Result Ascent::integrate(const Control& in, double dt, double orbiter) {
    if (!running || dt <= 0.)
        return Flying;
    const double mu = gravityKm(0), R = bodies[3].radiusKm, goal = R + target;
    V up = unit(p.r), spin = port().spin, rel = (p.v - spin.Cross(p.r)) * 1000.;
    double r = length(p.r), h = (r - R) * 1000., vr = p.v.Dot(up) * 1000.;
    double m = mass(orbiter);
    Air air = atmosphere(h);
    airSpeed = length(rel);
    q = .5 * air.density * airSpeed * airSpeed;
    maxQ = std::max(q, maxQ);
    const double thrust = stage().thrust(air.pressure / 101325.);
    const double exhaust = g0 * stage().isp(air.pressure / 101325.);
    const double mach = airSpeed / air.sound;
    const double transonic = 1. / (1. + 16. * (mach - 1.) * (mach - 1.));
    const double area = stage().drag + 3. * transonic;
    const double g = 1000. * mu / (r * r);
    double a = thrust / m;
    double cmd = pitch;
    if (!guided) {
        throttle = saturate(throttle + in.move * dt * (in.sprint ? .086 : .38));
        const bool rotateStack = axes.active || axes.hold != Axes::Damping ||
                                 (in.bodyAxes && (in.tilt || in.turn || in.strafe || in.roll));
        if (rotateStack) {
            rotate(in, dt, m, fuel > 0. ? thrust * throttle : 0., rel);
        } else {
            if (in.tilt)
                program = false;
            double input = in.sprint ? 1.52 : 6.4;
            double targetRate =
                program ? std::clamp((turn.at(h * .001) - pitch) * 4.7, -3.46, 3.46) : in.tilt * input;
            double maxRate = level ? 18.6 : 11.4;
            auto slew = [&](double& rate, double want) {
                rate += std::clamp((want - rate) * (1. - exp(-dt * 9.1)), -dt * maxRate, dt * maxRate);
            };
            slew(pitchRate, targetRate);
            slew(yawRate, std::clamp(in.turn + in.strafe, -1., 1.) * input);
            heading = bearing(heading + yawRate * dt);
            pitch = std::clamp(pitch + pitchRate * dt, -89., 90.);
            if (pitch >= 90. || pitch <= -89.)
                pitchRate = 0.;
        }
    } else {
        a = std::min(cap, a);
        if (!level) {
            // Pitch programme and a pressure limiter. From q=rho*V²/2,
            // limit acceleration along the air path as the density falls.
            double end = std::clamp(31. + (target - 240.) * .10, 19., 58.);
            cmd = 90. - (90. - end) * pow(saturate((airSpeed - 85.) / 1700.), .64);
            if (q > 5000. && h < 45000.) {
                double H = h < 11020. ? 10050. - h * .22 : 6500.;
                double limit =
                    g * vr / airSpeed + area * q / m + airSpeed * (vr / (2. * H) + (34000. / q - 1.) / 6.);
                a = std::min(a, std::max(5., limit));
            }
        } else {
            // Time-to-go from the rocket equation until the acceleration
            // cap, then constant acceleration. Fit a cubic in radius with
            // zero radial velocity at the commanded circular insertion.
            V lateral = (p.v - up * p.v.Dot(up)) * 1000.;
            double vt = length(lateral), targetSpeed = 1000. * sqrt(mu / goal);
            double dv = targetSpeed - vt;
            double dh = 1000. * (goal - r);
            if (dv < .10 && fabs(vr) < 2. && fabs(dh) < 60.)
                return Release;
            if (dv < -.5 && h >= 110000.)
                return Release;
            double need = std::max(0., (targetSpeed * goal - vt * r) / (.5 * (r + goal))) *
                          (1. + .035 * saturate(dv / 2000.));
            double full = std::min(need, exhaust * log(cap / a));
            double go = std::max(.65, -exhaust / a * expm1(-full / exhaust) + (need - full) / cap);
            double lift = (6. * dh / go - 4. * vr) / go + g - vt * vt / (1000. * r);
            if (dv < 60.)
                a = std::min(a, std::max(.01, hypot(1.6 * dv, lift)));
            cmd = asin(std::clamp(lift / a, -.98, .98)) / rad;
        }
        throttle = saturate(a * m / thrust);
        // A takeover after a manual turn must trim the actual three-axis body.
        // Never snap the ship, its roll or its angular velocity to the launch plane.
        if (axes.active) {
            pitch = cmd;
            rotate({}, dt, m, fuel > 0. ? thrust * throttle : 0., rel);
        } else
            pitch += std::clamp(cmd - pitch, -dt * 2.5, dt * 2.5);
    }
    if (fuel <= 0. && (guided || axes.classic))
        throttle = 0.;
    double burn = std::min(fuel, dt * throttle * thrust / exhaust);
    double accel = exhaust * log1p(burn / (m - burn)) / dt;
    // Midpoint force evaluation in inertial axes, including atmospheric
    // corotation. The logarithmic thrust increment is exact for this mass loss.
    const V powered = propulsiveAxis() * accel;
    const V a0 = (powered - up * g - rel * (.5 * air.density * airSpeed * area / m)) * .001;
    const V rmid = p.r + p.v * (.5 * dt), vmid = p.v + a0 * (.5 * dt);
    const V wind = (vmid - spin.Cross(rmid)) * 1000.;
    const double rm = length(rmid);
    const Air mid = atmosphere((rm - R) * 1000.);
    V specific = powered - wind * (.5 * mid.density * length(wind) * area / (m - .5 * burn));
    acceleration = length(specific) / g0;
    p.r += vmid * dt;
    p.v += (specific * .001 - rmid * (mu / (rm * rm * rm))) * dt;
    age += dt;
    since += dt;
    fuel = std::max(0., fuel - burn);
    if (age > 1800. || altitude() < -.0001 || maxQ > 125000. || acceleration > 10.)
        return Abort;
    if (fuel <= 1.e-7) {
        if (level && !axes.locked && (guided || axes.classic))
            return altitude() > safeHeight(0) + 1. ? Release : Abort;
        if (guided && !axes.locked)
            separate();
    }
    return Flying;
}
void Ascent::save(std::ostream& f) const {
    f << "ASCENT " << level << ' ' << warp << ' ' << guided << ' ' << running << ' ' << fuel << ' ' << age
      << ' ' << pitch << ' ' << heading << ' ' << throttle << ' ' << target << ' ' << maxQ << ' ' << q << ' '
      << acceleration << ' ' << since << ' ' << airSpeed << ' ' << predicted << ' ' << estimate << ' '
      << reachable << ' ' << p.r.x << ' ' << p.r.y << ' ' << p.r.z << ' ' << p.v.x << ' ' << p.v.y << ' '
      << p.v.z << '\n';
}
bool Ascent::load(std::istream& f) {
    std::string tag;
    if (!(f >> tag >> level >> warp >> guided >> running >> fuel >> age >> pitch >> heading >> throttle >>
          target >> maxQ >> q >> acceleration >> since >> airSpeed >> predicted >> estimate >> reachable >>
          p.r.x >> p.r.y >> p.r.z >> p.v.x >> p.v.y >> p.v.z) ||
        tag != "ASCENT")
        return false;
    auto valid = [](double x, double max) { return x >= 0. && x <= max; };
    return valid(level, 1) && valid(warp, 3) && valid(fuel, stage().loadedFuel) && valid(age, 1800.) &&
           valid(fabs(pitch), 90.) && valid(heading, 360.) && valid(throttle, 1.) &&
           valid(target - 180., 320.) && valid(maxQ, 125000.) && valid(q, maxQ) && valid(acceleration, 10.) &&
           valid(since, age) && valid(airSpeed, 30000.) && valid(predicted, kit.stack(0).loadedFuel) &&
           valid(estimate, 721.) && valid(altitude() + .00011, 60000.) && valid(length(p.v), 30.) &&
           (running || (!level && age == 0. && length(p.r - V(0., bodies[3].radiusKm, 0.)) < 1e-5));
}

double Game::rangeTime(int index) const {
    if (!powered() && index && RangeDeck::near(earthPad) == index)
        return 42.;
    Geo start = powered() ? launch.port().place : outpost() ? geography(earthPad) : harbour;
    return 110. + flightDistance(start, spaceport(index).place) / 1650.;
}
void Game::moveStack(int index) {
    double elapsed = rangeTime(index);
    earth += elapsed;
    proper += elapsed;
    stepSatellites(elapsed);
    launch.rangeId = index;
}
bool Game::chooseRange(int index) {
    if (system || alpine || index < 1 || index > spaceports || index == launch.rangeId)
        return false;
    if (phase == Phase::Ground) {
        launch.rangeId = index;
        say(launch.port().name);
        return true;
    }
    if (!powered() || launch.running || launch.armed)
        return false;
    moveStack(index);
    flight.epoch = earth;
    launch.configure(flight.mass(), launch.target, launch.heading);
    syncLaunch();
    return true;
}
void Game::startLaunch(bool guided) {
    if (system || alpine || stage < 5 || phase != Phase::Ground || mode != Mode::Foot)
        return;
    attach();
    if (work.payload() > 22000.) {
        say("超出发射架承载上限   /   先卸下载荷");
        return;
    }
    hatchOpen = false;
    hatch = 0.;
    moveStack(selectedRange());
    earthPad = pads[0];
    board();
    external = true;
    launch.running = false;
    launch.kit = flight.kit;
    launch.configure(flight.mass(), 300., 90.);
    launch.enableGuide(guided);
    phase = Phase::Ascent;
    flight.epoch = earth;
    flight.valid = true;
    syncLaunch();
    toastTime = 0.;
}
void Game::syncLaunch() {
    flight.attitude = launch.attitude();
    syncAttitude();
    ship.pos = launch.port().deck + (Quaternion::axis(launch.port().spin * -launch.age).turn(launch.p.r) -
                                     V(0., bodies[3].radiusKm, 0.)) *
                                        1000.;
    velocity = length(launch.p.v);
    flight.velocity = launch.p.v;
}
void Game::releaseStage() {
    if (!powered())
        return;
    if (launch.altitude() < safeHeight(0) + 1.) {
        say("尚未离开大气层   /   延后释放");
        return;
    }
    syncLaunch();
    released = 2.4;
    const auto& port = launch.port();
    flight.omega = launch.axes.active ? launch.axes.omega : V{};
    flight.attitude = port.toOrbit * flight.attitude;
    flight.attitude.normalize();
    flight.velocity = port.toOrbit.turn(launch.p.v);
    phase = Phase::Space;
    ship.pos = core + port.toOrbit.turn(launch.p.r) / orbitalScale(0);
    syncAttitude();
    autoNav = false;
    flight.hold = launch.axes.hold ? 1 : 0;
    flight.warp = 0;
    flight.throttle = 0.;
    auto e = elements(launch.p, gravityKm(0));
    say(e.closed && e.low >= bodies[3].radiusKm + safeHeight(0) ? "轨道器分离   /   O 规划变轨"
                                                                : "轨迹未闭合或近地点过低   /   O 修正轨道");
}
void Game::fireStage() {
    if (!powered())
        return;
    if (launch.axes.locked) {
        say("分级已锁定    L 解锁");
        return;
    }
    if (!launch.running) {
        if (!launch.guided && launch.twr(flight.mass()) < Ascent::liftTwr) {
            launch.armed = !launch.armed;
            launch.warp = 0;
            say(launch.armed ? "已接通点火    提高油门至推重比 1.04 离架" : "已撤销点火");
            return;
        }
        launch.running = true;
        launch.armed = false;
        flight.epoch = earth;
        if (launch.guided)
            launch.throttle = 1.;
        say("点火   /   离架");
    } else if (launch.guided) {
        launch.guided = false;
        launch.warp = 0;
        launch.throttle = 0.;
        say("发动机关机   /   Z 满推    F 恢复制导");
    } else if (!launch.level) {
        launch.separate();
        say(launch.throttle > .0001 ? "一级分离   /   二级点火" : "分级完成   Z 点燃二级");
    } else
        releaseStage();
}
void Game::stepLaunch(const Control& in, double dt) {
    toastTime = std::max(0., toastTime - dt);
    flash = std::max(0., flash - dt * .86);
    if (launch.guided && in.bodyAxes && (in.tilt || in.turn || in.roll || in.strafe || in.move))
        launch.enableGuide(false);
    if (!launch.running && !launch.guided) {
        if (in.move)
            launch.setPower(launch.throttle + in.move * dt * (in.sprint ? .10 : .48));
        if (launch.armed && !launch.axes.locked && launch.twr(flight.mass()) >= Ascent::liftTwr)
            fireStage();
    }
    if (!launch.running) {
        earth += dt;
        proper += dt;
        flight.epoch = earth;
        stepSatellites(dt);
        return;
    }
    bool operating = !launch.guided && (in.strafe || in.tilt || in.turn || in.move || in.roll);
    if (operating)
        launch.warp = 0;
    double factor = Ascent::rate[launch.warp];
    if (in.wait && !operating)
        factor = launch.guided ? 35. : 18.;
    // A held fast-forward must not carry the pilot past a staging point.
    if (!launch.guided) {
        if (!launch.level && launch.fuel < 6100.)
            factor = 1.;
        if (launch.level && length(launch.p.v) > 7.19 && launch.throttle > .01)
            factor = 1.;
    }
    launch.activeWarp = factor;
    double elapsed = dt * factor;
    int n = std::max(1, int(ceil(elapsed / .05)));
    double step = elapsed / n;
    for (int i = 0; i < n; ++i) {
        int prior = launch.level;
        double start = launch.age;
        double beforeFuel = launch.fuel;
        if (flight.propellant < step * 18000. / 2850.)
            launch.axes.gas = false;
        double usedBefore = launch.axes.used;
        auto outcome = launch.integrate(in, step, flight.mass());
        flight.propellant = std::max(0., flight.propellant - (launch.axes.used - usedBefore));
        if (beforeFuel > 1e-7 && launch.fuel <= 1e-7 && launch.axes.locked && launch.guided) {
            launch.enableGuide(false);
            launch.setPower(0.);
        }
        if (beforeFuel > 1e-7 && launch.fuel <= 1e-7 && !launch.guided) {
            launch.warp = 0;
            say(launch.level ? "二级燃尽    空格 释放轨道器" : "一级燃尽   空格 分级");
        }
        double used = launch.age - start;
        proper += used;
        earth += used;
        stepSatellites(used);
        if (launch.level != prior)
            say("一级分离   /   二级点火");
        if (outcome == Ascent::Release) {
            if (launch.axes.locked) {
                launch.enableGuide(false);
                launch.setPower(0.);
                say("到达关机点    L 解锁后释放");
                break;
            }
            releaseStage();
            return;
        }
        if (outcome == Ascent::Abort) {
            external = false;
            dock();
            say(launch.maxQ > 125000. ? "动压超限   /   逃逸舱已回收" : "发射中止   /   逃逸舱已回收");
            return;
        }
    }
    syncLaunch();
}
Game::Tracking Game::trackingView() const {
    auto q = vessel();
    V front = q.turn(-V(0., 0., 1.)), side = q.turn({1., 0., 0.}), up = q.turn({0., 1., 0.});
    double fade = smooth(released / 2.4);
    double distance = 11. + 20. * fade, offset = fade * 9.;
    double angle = .49 + .49 * fade, tilt = -.31;
    if (powered()) {
        double sep = launch.level ? smooth(launch.since / 5.5) : 0.;
        distance = 88. - 52. * sep + 11. * (1. - sep) * smooth((launch.pitch - 35.) / 45.);
        offset = 26. - 17. * sep;
        up = unit(launch.p.r);
        front = launch.along();
        side = front.Cross(up);
        angle = 1.14 - .16 * smooth(launch.age / 300.);
        tilt = -.14 - .195 * smooth(launch.age / 64.);
    }
    if (entering()) {
        up = V(0., 1., 0.);
        front = forward(ship.yaw);
        side = front.Cross(up);
        distance = 13. + descent.canopy * 51.;
        angle = .87;
        tilt = -.30 + descent.canopy * .13;
    }
    if (onThrusters()) {
        up = V(0., 1., 0.);
        front = forward(ship.yaw);
        side = front.Cross(up);
        distance = 14.3 + (luna.mars ? 6.42 * luna.skirt : 0.);
        angle = .71;
        tilt = lowFlight() ? -.42 - .44 * smooth((luna.radar.clearance - 28.) / 450.) : -.39;
    }
    if (!powered() && flight.kit.orbiter())
        distance *= 1.29;
    V focus{};
    if (dropView && phase == Phase::Space) {
        V probe;
        if (surveyPosition(probe)) {
            double blend = smooth((drop.age - .45) / 2.45);
            focus = probe * blend;
            distance += (4.17 - distance) * blend;
            offset *= 1. - blend;
            tilt -= .21 * blend;
        }
    }
    angle += panShip;
    tilt = std::clamp(tilt + tiltShip, -1.50, 1.50);
    const V horizontal = front * cos(angle) + side * sin(angle);
    const double range = distance * zoomShip;
    const double rise = range * (powered() ? .118 + .026 * smooth((launch.pitch - 35.) / 45.) : .118 * fade);
    if (powered() && ship.pos.y < range + 64.) {
        // Solve the orbiting camera's vertical coordinate including its
        // off-centre framing. Near the floating pad cap the elevation of
        // the sightline instead of allowing the eye to go under the sea.
        double centre = ship.pos.y + launch.direction().y * (launch.kit.stackHeight(launch.level) - offset);
        double c = range * horizontal.y + rise * up.y, s = range * up.y - rise * horizontal.y;
        double limit = (centre - 2.2) / std::max(1.e-5, hypot(s, c));
        if (limit < 1.)
            tilt = std::max(-1.5, std::min(tilt, asin(std::max(-1., limit)) - atan2(c, s)));
    }
    V z = horizontal * cos(tilt) + up * sin(tilt);
    V x = unit(z.Cross(up));
    const V y = x.Cross(z);
    if (powered() && ship.pos.y < range + 272.) {
        // Stay on the near side of the first building along the sightline.
        // The skyline's 32 m bins keep each probe local.
        V centre = ship.pos + launch.direction() * (launch.kit.stackHeight(launch.level) - offset);
        V sight = -z - y * (rise / range);
        for (double d = 23.; d < range + 3.; d += 3.) {
            double hi = std::min(d, range);
            if (!cityObstacle(centre + sight * hi, 1.55))
                continue;
            double lo = d - 3.;
            for (int j = 0; j < 5; j++) {
                double mid = .5 * (lo + hi);
                if (cityObstacle(centre + sight * mid, 1.55))
                    hi = mid;
                else
                    lo = mid;
            }
            return {x, y, z, lo, offset, rise * lo / range};
        }
    }
    return {x, y, z, range, offset, rise, focus};
}
} // namespace tide
