#include "World.h"
#include <istream>
#include <ostream>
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
V groundSpin() {
    double c = cos(harbour.lat);
    return V(sin(gridAngle) * c, sin(harbour.lat), -cos(gridAngle) * c) * turnRate;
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
double Ascent::altitude() const {
    return length(p.r) - bodies[3].radiusKm;
}
double Ascent::mass(double orbiter) const {
    return orbiter + fuel + dry[level] + (!level ? tank[1] + dry[1] : 0.);
}
double Ascent::reserve(double orbiter) const {
    double m = mass(orbiter);
    return g0 * ((level ? 446. : 321.) * log(m / (m - fuel)) +
                 (!level ? 446. * log1p(tank[1] / (orbiter + dry[1])) : 0.));
}
V Ascent::along() const {
    V up = unit(p.r);
    const V plane = tangent(forward(gridAngle + heading * rad));
    V dir = plane.Cross(up);
    return length(dir) > .01 ? unit(dir) : rtn(p).along;
}
V Ascent::direction() const {
    return unit(p.r) * sin(pitch * rad) + along() * cos(pitch * rad);
}
void Ascent::setup(double orbiter, double km, double az) {
    *this = Ascent{};
    target = std::clamp(km, 180., 500.);
    heading = bearing(az);
    p.r = {0., bodies[3].radiusKm, 0.};
    p.v = groundSpin().Cross(p.r);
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
    fuel = tank[1];
    since = 0.;
    throttle = 1.;
    return true;
}
Ascent::Result Ascent::integrate(const Control& in, double dt, double orbiter) {
    if (!running || dt <= 0.)
        return Flying;
    const double mu = gravityKm(0), R = bodies[3].radiusKm, goal = R + target;
    V up = unit(p.r), spin = groundSpin(), rel = (p.v - spin.Cross(p.r)) * 1000.;
    double r = length(p.r), h = (r - R) * 1000., vr = p.v.Dot(up) * 1000.;
    double m = mass(orbiter);
    Air air = atmosphere(h);
    airSpeed = length(rel);
    q = .5 * air.density * airSpeed * airSpeed;
    maxQ = std::max(q, maxQ);
    const double thrust = level ? 1460000. : 8400000. - 600000. * air.pressure / 101325.;
    const double exhaust = g0 * (level ? 446. : 321. - 26. * air.pressure / 101325.);
    const double mach = airSpeed / air.sound;
    const double transonic = 1. / (1. + 16. * (mach - 1.) * (mach - 1.));
    const double area = (level ? 4.3 : 6.5) + 3. * transonic;
    const double g = 1000. * mu / (r * r);
    double a = thrust / m;
    double cmd = pitch;
    if (!guided) {
        throttle = saturate(throttle + in.move * dt * .38);
        heading = bearing(heading + (in.turn + in.strafe) * dt * 5.);
        pitch = std::clamp(pitch + in.tilt * dt * 5., -89., 90.);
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
        pitch += std::clamp(cmd - pitch, -dt * 2.5, dt * 2.5);
        throttle = saturate(a * m / thrust);
    }
    if (fuel <= 0.)
        throttle = 0.;
    double burn = std::min(fuel, dt * throttle * thrust / exhaust);
    double accel = exhaust * log1p(burn / (m - burn)) / dt;
    // Midpoint force evaluation in inertial axes, including atmospheric
    // corotation. The logarithmic thrust increment is exact for this mass loss.
    const V powered = direction() * accel;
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
        if (level)
            return altitude() > safeHeight(0) + 1. ? Release : Abort;
        if (guided)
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
    return valid(level, 1) && valid(warp, 3) && valid(fuel, tank[level]) && valid(age, 1800.) &&
           valid(fabs(pitch), 90.) && valid(heading, 360.) && valid(throttle, 1.) &&
           valid(target - 180., 320.) && valid(maxQ, 125000.) && valid(q, maxQ) && valid(acceleration, 10.) &&
           valid(since, age) && valid(airSpeed, 30000.) && valid(predicted, tank[0]) && valid(estimate, 721.) &&
           valid(altitude() + .00011, 60000.) && valid(length(p.v), 30.) &&
           (running || (!level && age == 0. && length(p.r - V(0., bodies[3].radiusKm, 0.)) < 1e-5));
}

void Game::startLaunch() {
    if (system || alpine || outpost() || stage < 5 || phase != Phase::Ground || mode != Mode::Foot)
        return;
    attach();
    if (work.payload() > 22000.) {
        say("超出发射架承载上限   /   先卸下载荷");
        return;
    }
    board();
    external = true;
    launch.setup(flight.mass());
    phase = Phase::Ascent;
    flight.epoch = earth;
    flight.valid = true;
    syncLaunch();
    toastTime = 0.;
}
void Game::syncLaunch() {
    V dir = launch.direction(), right = unit(launch.along().Cross(unit(launch.p.r)));
    Quaternion q = Quaternion::view(azimuth(dir), asin(std::clamp(dir.y, -1., 1.)));
    V local = q.local(right);
    flight.attitude = q * Quaternion::axis(V(0, 0, atan2(local.y, local.x)));
    flight.attitude.normalize();
    syncAttitude();
    ship.pos =
        launchDeck +
        (Quaternion::axis(groundSpin() * -launch.age).turn(launch.p.r) - V(0., bodies[3].radiusKm, 0.)) * 1000.;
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
    phase = Phase::Space;
    ship.pos = core + launch.p.r / orbitalScale(0);
    autoNav = false;
    flight.hold = 1;
    flight.warp = 0;
    flight.throttle = 0.;
    auto e = elements(launch.p, gravityKm(0));
    say(e.closed && e.low >= bodies[3].radiusKm + safeHeight(0) ? "轨道器分离   /   O 规划变轨"
                                                                : "轨迹未闭合或近地点过低   /   O 修正轨道");
}
void Game::fireStage() {
    if (!powered())
        return;
    if (!launch.running) {
        launch.running = true;
        flight.epoch = earth;
        launch.throttle = 1.;
        say("点火   /   离架");
    } else if (launch.guided) {
        launch.guided = false;
        launch.warp = 0;
        launch.throttle = 0.;
        say("发动机关机   /   W 加速    F 恢复制导");
    } else if (!launch.level) {
        launch.separate();
        say("一级分离   /   二级点火");
    } else
        releaseStage();
}
void Game::stepLaunch(const Control& in, double dt) {
    toastTime = std::max(0., toastTime - dt);
    flash = std::max(0., flash - dt * .86);
    if (!launch.running) {
        earth += dt;
        proper += dt;
        flight.epoch = earth;
        stepSatellites(dt);
        return;
    }
    if (!launch.guided && (in.strafe || in.tilt || in.turn || in.move))
        launch.warp = 0;
    double elapsed = dt * (in.wait && launch.guided ? 35. : Ascent::rate[launch.warp]);
    int n = std::max(1, int(ceil(elapsed / .05)));
    double step = elapsed / n;
    for (int i = 0; i < n; ++i) {
        int prior = launch.level;
        double start = launch.age;
        auto outcome = launch.integrate(in, step, flight.mass());
        double used = launch.age - start;
        proper += used;
        earth += used;
        stepSatellites(used);
        if (launch.level != prior)
            say("一级分离   /   二级点火");
        if (outcome == Ascent::Release) {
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
        distance = 75. - 44. * sep;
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
    angle += panShip;
    tilt = std::clamp(tilt + tiltShip, -1.50, 1.50);
    V z = (front * cos(angle) + side * sin(angle)) * cos(tilt) + up * sin(tilt);
    V x = unit(z.Cross(up));
    return {x, x.Cross(z), z, distance * zoomShip, offset};
}
} // namespace tide
