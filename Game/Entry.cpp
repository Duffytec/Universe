#include "World.h"
#include "Landscape.h"
#include <istream>
#include <ostream>
namespace tide {
namespace {
constexpr double rad = pi / 180.;
Geo projected(V r, double epoch, double now) {
    auto n = earthFrame(now).geographic(earthFrame(epoch).global(unit(r)));
    return {atan2(n.z, n.x), asin(std::clamp(n.y, -1., 1.))};
}
double surface(V r, double epoch, double now) {
    V p = groundPoint(projected(r, epoch, now));
    return std::max(-2., surfaceHeight(0, p.x, p.z));
}
} // namespace
void Game::startEntry(KeplerState p) {
    mode = Mode::Ship;
    phase = Phase::Entry;
    flight.transferWarp = 0.;
    flight.returning = flight.lunar = false;
    if (!flight.valid) {
        flight.epoch = earth;
        flight.valid = true;
    }
    descent = {};
    descent.p = p;
    autoNav = false;
    flight.plan.reset();
    flight.throttle = flight.burn = 0.;
    flight.omega = flight.mouse = {};
    flight.warp = 0;
    observe(false);
    external = true;
    zoomShip = 1.;
    panShip = tiltShip = released = 0.;
    syncEntry();
    say("进入大气层   /   F 切换手动    T 快进");
}
// The vehicle visual and cockpit attitude use the moving tangent frame
// during entry and the inertial frame during ascent.
Game::AirAxes Game::airAxes() const {
    auto& p = powered() ? launch.p : descent.p;
    V spin = powered() ? launch.port().spin : groundSpin();
    V wind = p.v - spin.Cross(p.r), pole = unit(spin);
    if (powered())
        return {unit(p.r), pole, wind};
    auto current = earthFrame(earth, location(), gridNorth(ship.pos));
    auto epoch = earthFrame(flight.epoch);
    return {{0., 1., 0.}, current.local(epoch.global(pole)), current.local(epoch.global(wind))};
}
void Game::syncEntry() {
    auto& a = descent;
    auto& p = a.p;
    V up = unit(p.r), air = (p.v - groundSpin().Cross(p.r)) * 1000.;
    a.altitude = (length(p.r) - bodies[3].radiusKm) * 1000.;
    Geo geo = projected(p.r, flight.epoch, earth);
    ship.pos = groundPoint(geo);
    ship.pos.y = a.altitude;
    double surfaceY = a.altitude > 11000. ? 0.0 : std::max(-2., surfaceHeight(0, ship.pos.x, ship.pos.z));
    a.clearance = a.altitude - surfaceY;
    a.speed = length(air);
    a.down = -air.Dot(up);
    auto current = earthFrame(earth, geo, gridNorth(ship.pos));
    auto path = current.local(earthFrame(flight.epoch).global(air));
    double heading = hypot(path.x, path.z) > .8 ? azimuth(path) : ship.yaw;
    // Bank the lift vector around the direction through the air, then
    // rotate to the commanded angle of attack in that banked plane.
    double stable = smooth((a.speed - 24.) / 160.) * (1. - a.canopy);
    double gamma = atan2(path.y, hypot(path.x, path.z));
    flight.attitude = Quaternion::view(heading, gamma * stable) *
                      Quaternion::axis({0., 0., -a.bank * rad * stable}) *
                      Quaternion::axis({a.attack * rad * stable, 0., 0.});
    flight.attitude.normalize();
    flight.velocity = p.v;
    velocity = length(p.v);
    syncAttitude();
}
Entry::Result Game::advanceEntry(const Control& in, double dt) {
    auto& a = descent;
    auto& p = a.p;
    double r = length(p.r), mu = gravityKm(0), m = flight.mass();
    double h = (r - bodies[3].radiusKm) * 1000.;
    double y = h < 11000. ? surface(p.r, flight.epoch, earth) : 0.;
    double agl = h - y;
    if (agl <= 1.52)
        return Entry::Contact;
    V up = unit(p.r), transport = groundSpin().Cross(p.r);
    V air = (p.v - transport) * 1000.;
    double speed = length(air), vr = air.Dot(up);
    if (h > 100020. && vr > 0.)
        return Entry::Skip;
    auto layer = atmosphere(h);
    const double q = .5 * layer.density * speed * speed;
    a.pressure = q;
    a.maximumPressure = std::max(a.maximumPressure, q);
    // Approximate stagnation-point convective heating, W/m². Radius of
    // curvature and coefficient are design assumptions for this game hull.
    a.heat = .000183 * sqrt(layer.density / 1.12) * speed * speed * speed;
    a.peakHeat = std::max(a.peakHeat, a.heat);
    a.heatLoad += a.heat * dt;
    a.age += dt;
    if (a.age > 2400. || q > 111000. || a.heatLoad > 1.35e9 || a.heat > 5.75e6)
        return Entry::Loss;
    double g = mu * 1000. / (r * r);
    double supersonic = smooth((speed - 210.) / 470.);
    auto slew = [&](double& value, double goal, double speed) {
        value += std::clamp(goal - value, -dt * speed, dt * speed);
    };
    if (a.guide) {
        double desired = 11. + supersonic * 24.;
        slew(a.attack, desired, 5.);
        // Modulate the vertical component of lift by banking. Alternate
        // the sign to keep the guided descent near the original plane.
        double descend = -(83. + 127. * saturate(speed / 7400.));
        double v = length(p.v) * 1000., normal = g - (v * v - vr * vr) / (r * 1000.);
        double requested = normal + (descend - vr) * .047;
        double lift = .66 * q * flight.kit.body().liftArea / m;
        double bank = acos(std::clamp(requested / std::max(lift, .01), -.28, 1.)) / rad;
        if (speed < 430. || q < 480.)
            bank = 0.;
        slew(a.bank, bank * (sin(a.age * .030) > 0. ? 1. : -1.), 12.);
    } else {
        a.attack = std::clamp(a.attack + (in.tilt - in.move) * 18. * dt, 6., 52.);
        a.bank = std::clamp(a.bank + (in.strafe + in.turn) * dt * 51., -135., 135.);
    }
    if (speed < 212. && q < 22600. && ((a.guide && agl < 4900.) || a.deploy || agl < 2200.))
        a.deploy = true;
    if (a.deploy && speed < 212. && q < 22600.)
        a.canopy = saturate(a.canopy + dt / 15.);
    // Slow opening reefing below transonic speed limits the initial jerk.
    double haze = smooth(a.canopy);
    haze *= haze;
    // Load-limited reefing: inflation pauses while the lines are loaded.
    double bodyCdA = (.39 + 1.12 * sin(a.attack * rad) + .26 * supersonic) * flight.kit.body().liftArea;
    if (a.canopy > 0. && a.canopy < 1. && q * (bodyCdA + haze * 1900.) > m * 9.80665 * 3.05) {
        a.canopy = std::max(0., a.canopy - dt / 15.);
        haze = smooth(a.canopy);
        haze *= haze;
    }
    double cdA = bodyCdA + haze * 1900.;
    double clA = flight.kit.body().liftArea * .71 * sin(2. * a.attack * rad) * (1. - haze);
    V f = unit(air), right = f.Cross(up);
    if (length(right) < 1.e-5)
        right = rtn(p).along;
    right = unit(right);
    V lifted = unit(right.Cross(f)) * cos(a.bank * rad) + right * sin(a.bank * rad);
    V aero = (-f * cdA + lifted * clA) * (q / m);
    V retro{};
    a.throttle = 0.;
    if (agl < 161. && flight.propellant > 0. && vr < .5) {
        double descend = -std::clamp((agl - 1.5) * .119 + .83, .83, 18.);
        V request = up * ((descend - vr) * 1.45 + g - aero.Dot(up)) - (air - up * vr) * .69;
        double maxA = flight.thrust(boost) / m;
        double accel = std::min({maxA, length(request), flight.propellant * flight.exhaust(boost) / (dt * m)});
        if (request.Dot(up) > 0.) {
            a.throttle = accel / maxA;
            retro = unit(request) * accel;
            flight.propellant = std::max(0., flight.propellant - dt * m * accel / flight.exhaust(boost));
        }
    }
    a.load = length(aero + retro) / 9.80665;
    a.peakLoad = std::max(a.peakLoad, a.load);
    if (a.load > 16.)
        return Entry::Loss;
    // Midpoint corrector on drag and angular gravity. The split between
    // inertial and co-rotating velocity is essential below Mach 1.
    V a0 = aero + retro - up * g;
    V halfR = p.r + p.v * (dt * .5);
    V halfV = p.v + a0 * (dt * .0005);
    V rel = (halfV - groundSpin().Cross(halfR)) * 1000.;
    double density = atmosphere((length(halfR) - bodies[3].radiusKm) * 1000.).density;
    double qm = .5 * density * length(rel);
    V acc = (lifted * (clA * length(rel)) - rel * cdA) * (qm / m) + retro -
            unit(halfR) * (mu * 1000. / halfR.Dot(halfR));
    p.r += halfV * dt;
    p.v += acc * (dt * .001);
    return Entry::Falling;
}
void Game::touchDown() {
    auto& a = descent;
    if (a.down > 43. || a.speed > 60.) {
        returnPad();
        dock();
        say("着陆冲击过大   /   已回收逃逸舱");
        return;
    }
    V contact = ship.pos;
    contact.y = surfaceHeight(0, contact.x, contact.z);
    // Select a local patch for the landing legs. The search stays inside
    // the final tens of metres and never relocates to a different biome.
    double best = 1.e30;
    V selected = contact;
    for (int i = 0; i < 48; ++i) {
        V q = contact + forward(2.39996323 * i) * (.65 * i);
        q.y = std::max(-2., surfaceHeight(0, q.x, q.z));
        if (q.y > -1.8 && (fieldObstacle(q, 3.3) || cityObstacle(q, 3.3)))
            continue;
        double rug = 0.;
        for (int k = 0; k < 4; ++k) {
            V e = q + forward(k * pi * .5) * 3.;
            rug = std::max(rug, std::abs(std::max(-2., surfaceHeight(0, e.x, e.z)) - q.y));
        }
        double cost = rug + .012 * i;
        if (cost < best) {
            best = cost;
            selected = q;
        }
        if (best < .08)
            break;
    }
    bool sea = selected.y <= -1.99;
    earthPad = selected;
    if (sea)
        earthPad.y = -2.42;
    ship.pos = earthPad;
    mode = Mode::Foot;
    phase = Phase::Ground;
    // Dismount beside the vehicle, leaving both the hull and horizon in view.
    V exit = earthPad + V(5.58, 0., 5.21);
    double bestExit = 1.e30;
    for (int i = 0; i < 24; ++i) {
        V trial = earthPad + forward(-2.31 + 2. * pi * i / 24.) * 7.71;
        if (fieldObstacle(trial, .43) || cityObstacle(trial, .43))
            continue;
        double cost = fabs(std::max(-2., floorAt(trial)) - selected.y) + .003 * i;
        if (cost < bestExit) {
            bestExit = cost;
            exit = trial;
        }
    }
    body = {exit, wrap(azimuth(earthPad - exit) + .34), .024};
    body.pos.y = std::max(-3.12, floorAt(body.pos));
    charge = 100.;
    velocity = vertical = 0.;
    swim = {};
    water = {};
    ripples.stop();
    flight.reset();
    external = false;
    attach();
    say(sea ? "海面溅落   /   E 转运至发射场   R 回收" : "着陆完成   /   I 卸货   R 回收");
}
void Game::returnPad() {
    if (outpost()) {
        double elapsed = 110. + flightDistance(geography(earthPad), harbour) / 1650.;
        proper += elapsed;
        earth += elapsed;
        stepSatellites(elapsed);
    }
    earthPad = pads[0];
    attach();
}
void Game::stepEntry(const Control& in, double dt) {
    auto& a = descent;
    toastTime = std::max(0., toastTime - dt);
    bool operating = !a.guide && (in.tilt || in.move || in.turn || in.strafe);
    if (operating)
        a.warp = 0;
    a.activeWarp = in.wait && !operating ? 35. : Entry::rates[a.warp];
    double elapsed = dt * a.activeWarp;
    int n = std::max(1, int(ceil(elapsed / tick - 1.e-8)));
    double step = elapsed / n;
    for (int j = 0; j < n; ++j) {
        auto result = advanceEntry(in, step);
        if (result == Entry::Loss) {
            returnPad();
            dock();
            say("超过再入包线   /   已回收逃逸舱");
            return;
        }
        if (result == Entry::Skip) {
            phase = Phase::Space;
            ship.pos = core + a.p.r / orbitalScale(0);
            flight.velocity = a.p.v;
            flight.attitude = Quaternion::view(azimuth(a.p.v), asin(unit(a.p.v).y));
            syncAttitude();
            velocity = length(a.p.v);
            flight.hold = 2;
            say("跳出大气层   /   检查近地点");
            return;
        }
        if (result == Entry::Contact) {
            syncEntry();
            touchDown();
            return;
        }
        earth += step;
        proper += step;
        stepSatellites(step);
    }
    syncEntry();
}

void Entry::save(std::ostream& f) const {
    f << "ENTRY " << p.r.x << " " << p.r.y << " " << p.r.z << " " << p.v.x << " " << p.v.y << " " << p.v.z
      << " " << age << " " << bank << " " << attack << " " << canopy << " " << throttle << " " << heat << " "
      << peakHeat << " " << heatLoad << " " << pressure << " " << load << " " << peakLoad << " "
      << maximumPressure << " " << warp << " " << guide << " " << deploy << "\n";
}
bool Entry::loadFrom(std::istream& f) {
    std::string label;
    if (!(f >> label >> p.r.x >> p.r.y >> p.r.z >> p.v.x >> p.v.y >> p.v.z >> age >> bank >> attack >> canopy >>
          throttle >> heat >> peakHeat >> heatLoad >> pressure >> load >> peakLoad >> maximumPressure >> warp >>
          guide >> deploy) ||
        label != "ENTRY")
        return false;
    auto range = [](double a, double max) { return 0. <= a && a <= max; };
    return range(length(p.r) - bodies[3].radiusKm + .080, 100.5) && range(length(p.v), 200.) &&
           range(age, 2400.) && range(std::abs(bank), 135.) && attack >= 6. && attack <= 52. &&
           range(canopy, 1.) && range(throttle, 1.) && range(heat, peakHeat) && range(peakHeat, 5.75e6) &&
           range(heatLoad, 1.35e9) && range(pressure, maximumPressure) && range(maximumPressure, 111000.) &&
           range(load, peakLoad) && range(peakLoad, 16.) && warp >= 0 && warp < 4;
}
bool interceptHeight(KeplerState p, double mu, double edge, double span, double& time) {
    if (span < 0. || length(p.r) < edge - 1.e-6)
        return false;
    auto e = elements(p, mu);
    if (e.low > edge)
        return false;
    double end = std::min(e.toLow, span);
    if (!(end > 0.) || length(kepler(p, end, mu).r) > edge)
        return false;
    double lo = 0.;
    // Start above the interface, bracket the inbound root before perigee.
    for (int i = 0; i < 48; ++i) {
        double t = (lo + end) * .5;
        if (length(kepler(p, t, mu).r) > edge)
            lo = t;
        else
            end = t;
    }
    time = end;
    return true;
}
void Game::planReturn() {
    if (flight.lunar)
        return;
    auto& plan = flight.plan;
    plan.reset();
    if (system) {
        plan.insert(15., {-430., 0., 0.});
        return;
    }
    // The Martian entry corridor is steeper. Intercept the thin air
    // over a sub-datum osculating periapsis as in assisted descent.
    const double mu = gravityKm(attractor());
    const double target = flight.martian ? bodies[4].radiusKm - 43.5 : bodies[3].radiusKm + 48.;
    double delay = 20.;
    for (int i = 0; i < 3; i++) {
        auto p = kepler(orbitState(), delay, mu);
        double r = length(p.r), vr = p.v.Dot(unit(p.r)), vt = p.v.Dot(rtn(p).along);
        // Conservation of energy with angular momentum r*vt fixes the
        // tangential speed for a 48 km osculating perigee at this radial rate.
        double v = sqrt((vr * vr + 2. * mu * (1. / target - 1. / r)) /
                        std::max(1.e-9, r * r / (target * target) - 1.));
        plan.reset();
        plan.insert(delay, {std::min(0., 1000. * (v - vt)), 0., 0.});
        double lead = flight.project(orbitState(), attractor(), boost).earliest;
        if (lead + 3. <= delay)
            return;
        delay = ceil(lead) + 6.;
    }
}
bool EntryCourse::matches(const EntryCourse& a) const {
    return now == a.now && epoch == a.epoch && fuel == a.fuel && cargo == a.cargo && boost == a.boost &&
           kit.pick == a.kit.pick && length(atAir.r - a.atAir.r) < 1.e-10 &&
           length(atAir.v - a.atAir.v) < 1.e-12;
}
Footprint forecast(EntryCourse course) {
    Footprint track;
    track.source = course;
    Game sim;
    sim.flight.valid = true;
    sim.flight.epoch = course.epoch;
    sim.flight.kit = course.kit;
    sim.earth = course.now;
    sim.flight.cargo = course.cargo;
    sim.flight.propellant = course.fuel;
    sim.boost = course.boost;
    sim.startEntry(course.atAir);
    track.locations.reserve(144);
    auto& state = sim.descent;
    double distance = 1.e6;
    do {
        if (distance > 36000.) {
            track.locations.push_back(projected(state.p.r, course.epoch, sim.earth).normal());
            distance = 0.;
        }
        track.result = sim.advanceEntry({}, tick);
        if (track.result == Entry::Falling) {
            sim.earth += tick;
            distance += length(state.p.v - groundSpin().Cross(state.p.r)) * 1000. * tick;
        }
    } while (track.result == Entry::Falling);
    sim.syncEntry();
    track.duration = state.age;
    track.heat = state.peakHeat;
    track.peak = state.peakLoad;
    track.fuel = sim.flight.propellant;
    track.height = state.altitude - state.clearance;
    if (track.result == Entry::Contact && (state.down > 43. || state.speed > 60.))
        track.result = Entry::Loss;
    track.locations.push_back(sim.location().normal());
    return track;
}
} // namespace tide
