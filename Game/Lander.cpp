#include "World.h"
#include <istream>
#include <ostream>

namespace tide {
namespace {
constexpr double mu = lunarMu * 1.e9;
constexpr double goal = seleneM + 60000.;
constexpr double captureSpeed = 2.7;
double approach(double x, double y, double rate) {
    return x + std::clamp(y - x, -rate, rate);
}
V planar(V v) {
    return {v.x, 0., v.z};
}
V gravity(V r) {
    return r * (-lunarMu / (r.Dot(r) * length(r)));
}
void coastGravity(KeplerState& s, double dt, V impulse) {
    // Symmetric kick, drift, kick. During an unpowered high warp there is
    // no need to discretise the conic.
    if (impulse.Dot(impulse) == 0. && dt > .45) {
        s = kepler(s, dt, lunarMu);
        return;
    }
    s.v += (gravity(s.r) * dt + impulse) * .5;
    s.r += s.v * dt;
    s.v += (gravity(s.r) * dt + impulse) * .5;
}
} // namespace

void Lander::measure(double now) {
    auto& a = radar;
    auto body = moonFrame(now);
    a.radial = unit(p.r);
    a.normal = body.local(a.radial);
    auto t = moonTangent(a.normal);
    a.local = {body.global(t.x), a.radial, body.global(t.z)};
    a.speed = a.local.local(p.v - lunarSpin(now).Cross(p.r)) * 1000.;
    a.height = length(p.r) * 1000. - seleneM;
    a.ground = moonHeight(a.normal);
    a.clearance = a.height - a.ground;
    a.gravity = mu / (a.radius() * a.radius());
    a.lateral = length(planar(a.speed));
    a.grade = a.clearance > 1400. ? 0. : acos(std::min(1., MoonGround(a.normal).slope(0., 0.).y));
}
void Lander::start(KeplerState state, double now, double tank) {
    *this = Lander{};
    p = restore = state;
    fuel = tank;
    epoch = now;
    measure(now);
    heading = radar.lateral > .1 ? azimuth(planar(radar.speed)) : pi * .5;
    anchor = radar.normal;
}
void Lander::setProgram(Program which) {
    program = which;
    target = {};
    ridge = 0.;
    if (leg >= Rise) {
        leg = Rise;
        if (radar.lateral > 30.)
            heading = azimuth(planar(radar.speed));
        exitAngle = heading;
    } else
        leg = Approach;
}
bool Lander::safe() const {
    auto a = elements(p, lunarMu);
    return a.low >= seleneM * .001 + lunarFloor + 1. && length(p.r) < lunarBoundary - 1.;
}
double Lander::limit(const Control& in, double dt) const {
    if (in.move || in.tilt || in.strafe || in.turn || in.roll || in.jump || seated)
        return dt;
    double warpRate = in.wait ? 2400. : rates[warp];
    double altitude = radar.clearance;
    bool coast = nozzle < .0001 && throttle == 0. && (program != Guide || leg == Drift || leg == CoastUp);
    double cap = altitude < 6.                    ? 1.
                 : altitude < 75.                 ? 5.
                 : altitude < 800.                ? 12.
                 : altitude < 5500.               ? 30.
                 : coast && radar.height > 34000. ? 2400.
                 : coast                          ? 120.
                                                  : 48.;
    // Bound travel to a fraction of radar range, even above isolated peaks.
    double travel = std::max(0., -radar.speed.y) + .48 * radar.lateral + 1.;
    double bound = std::max(dt, .075 * std::max(0., std::min(altitude, radar.height - 11000.)) / travel);
    if (altitude < 12500. || radar.height < 13500.)
        bound = std::max(dt, .075 * std::max(0., altitude) / travel);
    return std::max(dt, std::min({dt * warpRate, dt * cap, bound}));
}
namespace {
V pickSite(V normal) {
    // One bounded radar sweep after braking, never a per-frame grid search.
    MoonGround terrain(normal);
    V best = normal;
    double cost = 1.e8;
    for (int k = 0; k < 254; k++) {
        double d = k > 107 ? 302. + (k - 107) * 15. : k ? 2.0 * pow(double(k), 1.07) : 0.;
        double x = d * cos(2.399963 * k), z = d * sin(2.399963 * k);
        V grade = terrain.slope(x, z);
        double rough = terrain.floor(x + 1.8, z) + terrain.floor(x - 1.8, z) + terrain.floor(x, z + 1.8) +
                       terrain.floor(x, z - 1.8) - 4. * terrain.floor(x, z);
        double risk = length(planar(grade)) + .25 * std::abs(rough) + .044 * std::log1p(d / 72.);
        if (risk < cost) {
            cost = risk;
            best = terrain.normal(x, z);
            if (risk < .106)
                break;
        }
    }
    return best;
}
double ridgeSpeed(V normal, double heading, double accel) {
    // Low launch angles can strike a crater rim several kilometres downrange.
    auto along = moonTangent(normal).global(forward(heading));
    double h = moonHeight(normal), peak = 0.;
    for (int i = 0; i < 66; i++) {
        double distance = 240. + i * 160. + 10. * i * i;
        double a = distance / seleneM;
        double summit = moonHeight(normal * cos(a) + along * sin(a)) - h;
        // Include time to gain vertical speed before the pitch-over.
        double t = sqrt(2. * distance / accel);
        peak = std::max(peak, (summit + std::min(600., distance * .08)) / t);
    }
    return std::clamp(peak * 1.28, 90., 273.);
}
V descend(Lander& l, double maxAccel) {
    const auto& a = l.radar;
    const V lateral = planar(a.speed);
    const double v = a.speed.y, u = a.lateral, h = a.clearance;
    const double effective = a.gravity - u * u / a.radius();
    // First trim the opposite apsis. At 100 km this is a short retrograde
    // burn, followed by a ballistic half-orbit instead of a powered hover.
    if (l.leg == Lander::Approach) {
        auto e = elements(l.p, lunarMu);
        l.leg =
            e.closed && e.low * 1000. > seleneM + 19500. && a.height > 35000. ? Lander::Lower : Lander::Drift;
    }
    if (l.leg == Lander::Lower) {
        auto e = elements(l.p, lunarMu);
        double rp = seleneM + 17500.;
        double target = sqrt(2. * mu * rp / (a.radius() * (a.radius() + rp)));
        double change = length(l.p.v) * 1000. - target;
        if (!e.closed || e.low * 1000. <= rp + 700. || change < .15 || a.height < 34000.)
            l.leg = Lander::Drift;
        else
            return unit(lateral) * (-std::min(maxAccel * .78, std::max(.3, change * 2.6)));
    }
    if (l.leg == Lander::Drift) {
        double stop = std::max(0., -v) * std::max(0., -v) / (2. * std::max(1.5, .70 * maxAccel - 1.67));
        // radial coasting may be fast even with a near-zero angular speed
        if (a.height > std::max(31000., stop * 1.24 + 15500.) &&
            !(v > 2. && length(l.p.v) > sqrt(lunarMu / length(l.p.r))))
            return {};
        l.leg = Lander::Brake;
    }
    // Stay clear of topography during translation. The speed corridor
    // collapses continuously as the last lateral velocity is nulled.
    double floor = smooth((u - 8.) / 315.) * std::max(0., 13100. - a.ground);
    if (h < 4800. && h > 22. && u < 1. && length(l.target) < .2)
        l.target = pickSite(a.normal);
    V delta{};
    if (length(l.target) > .9) {
        delta = planar(moonTangent(a.normal).local(l.target)) * a.radius();
        floor = std::max(floor, std::min(3200., std::max(0., length(delta) - 1.) * 1.32));
    }
    double room = std::max(0., h - floor);
    double b = std::min(5., .36 * maxAccel);
    double terminal = .55 + .166 * room, energy = sqrt(2. * b * room + .24);
    double target = std::min(terminal, energy);
    double feed = terminal < energy ? -.166 * v : -b * v / std::max(.6, energy);
    double correction = (-target - v) * (h < 80. ? 1.85 : .76);
    double up = effective + std::clamp(feed, -1., b) + correction;
    if (floor > 0. && h < floor)
        up = effective + std::clamp(.27 * (floor - h) - 1.45 * v, -1., maxAccel * .78);
    // Don't expend fuel to dive. A tipped lander translates even at zero
    // vertical thrust. Reserve enough for vertical braking where needed.
    up = std::clamp(up, 0., maxAccel * .975);
    double distance = length(delta);
    V chase = unit(delta) * std::min({39., distance * .55, sqrt(5. * distance)});
    V error = chase - lateral;
    double brake = std::min(length(error) * (h < 250. ? 2.5 : 1.08),
                            sqrt(std::max(0., .971 * maxAccel * maxAccel - up * up)));
    if (h > 1800. && u < .25 && up < .05)
        return {};
    V output = V(0., up, 0.) + unit(error) * brake;
    return output;
}

V ascend(Lander& l, double maxAccel) {
    const auto& a = l.radar;
    double r = a.radius(), vr = a.speed.y;
    V current = a.local.local(l.p.v) * 1000.;
    V horizontal = planar(current);
    V direction = length(horizontal) > 70. ? unit(horizontal) : forward(l.exitAngle);
    if (l.leg == Lander::Rise) {
        // Solve the energy equation for the tangential speed that gives
        // the requested apoapsis, while preserving actual radial speed.
        double ratio = r / goal;
        double target =
            sqrt(std::max(0., (2. * mu * (1. / r - 1. / goal) - vr * vr) / std::max(.001, 1. - ratio * ratio)));
        double dv = target - horizontal.Dot(direction);
        if ((dv < .065 || r > goal - 250.) && vr >= 0.)
            l.leg = Lander::CoastUp;
        else {
            // A vertical hop to clear nearby terrain, then a shallow
            // gravity turn. Do not point the engines at the surface again
            // on the way to horizontal flight.
            double radial = a.gravity - horizontal.Dot(horizontal) / r;
            if (l.ridge <= 0.)
                l.ridge = ridgeSpeed(a.normal, l.exitAngle, maxAccel);
            double targetV = std::clamp((goal - r) / 186., 27., l.ridge);
            double up = std::clamp(radial + .42 * (targetV - vr), 0., .76 * maxAccel);
            double available = sqrt(std::max(.001, .88 * maxAccel * maxAccel - up * up));
            double along = std::clamp(dv * 1.75, 0., available) * smooth((a.clearance - 14.) / 92.) *
                           smooth((vr - 5.) / (targetV * .81));
            double blend = saturate(dv / 3.);
            return V(0., up * blend, 0.) + direction * along;
        }
    }
    if (l.leg == Lander::CoastUp) {
        auto e = elements(l.p, lunarMu);
        if (e.closed && vr > 0. &&
            e.toHigh > 10. + .8 * std::abs(sqrt(mu / goal) - length(horizontal)) / maxAccel)
            return {};
        l.leg = Lander::Insert;
    }
    // At the high point kill residual radial drift during the circularising
    // burn. The resulting osculating orbit, including all errors, is kept.
    double speed = sqrt(mu / r);
    double along = std::clamp((speed - length(horizontal)) * 1.14, -maxAccel * .65, maxAccel * .85);
    return direction * along + V(0., std::clamp(-vr * .61, -.66 * maxAccel, .66 * maxAccel), 0.);
}
void aim(Lander& l, V desired, double dt) {
    V v = length(desired) > 1.e-7 ? unit(desired) : V(0., 1., 0.);
    double longitudinal = -v.Dot(forward(l.heading));
    double pitch = atan2(longitudinal, v.y);
    double bank = asin(std::clamp(v.Dot(right(l.heading)), -1., 1.));
    l.pitch = approach(l.pitch, std::clamp(pitch, -1.78, 1.78), dt * .98);
    l.bank = approach(l.bank, std::clamp(bank, -1.56, 1.56), dt * 1.32);
}
} // namespace

// Shared actuator model. Return the thrust delta-v for this
// step, in local metres per second. A guidance request is never an override
// of stick authority, throttle slew, dry mass or available propellant.
V Lander::impulse(const Control& in, double dt, Orbit& orbit, bool fast, V demand, V retro) {
    double thrust = orbit.thrust(fast), maxAccel = thrust / orbit.mass();
    bool manual = in.turn || in.roll || in.tilt || in.strafe;
    if (manual || in.move || in.jump)
        warp = 0;
    if (manual || (program == Guide && (in.move || in.jump)))
        setProgram(Hand);
    double fine = in.sprint ? .19 : 1.;
    if (program == Guide) {
        aim(*this, demand, dt);
        V actual = attitude().turn({0., 1., 0.});
        double alignment = actual.Dot(unit(demand));
        throttle = saturate(length(demand) / maxAccel) * smooth((alignment - .955) / .044);
    } else {
        throttle = saturate(throttle + in.move * dt * fine * .52);
        if (in.jump)
            throttle = saturate(radar.gravity / maxAccel);
        if (program == Retrograde)
            aim(*this, retro, dt);
        else {
            pitch = std::clamp(pitch + in.tilt * dt * fine * .68, -1.78, 1.78);
            bank = std::clamp(bank + in.strafe * dt * fine * .86, -1.56, 1.56);
            heading = wrap(heading + (in.roll + in.turn) * dt * fine * .89);
        }
    }
    nozzle = approach(nozzle, orbit.propellant <= 1.e-7 ? 0. : throttle, dt * 3.8);
    V axis = attitude().turn({0., 1., 0.});
    double dm = std::min(orbit.propellant, nozzle * thrust * dt / orbit.exhaust(fast));
    double dv = -orbit.exhaust(fast) * std::log1p(-dm / orbit.mass());
    orbit.propellant -= dm;
    return axis * dv;
}
void Lander::advance(const Control& in, double dt, Orbit& orbit, bool fast) {
    V demand{};
    if (program == Guide && !in.turn && !in.roll && !in.tilt && !in.strafe && !in.move && !in.jump) {
        double maxAccel = orbit.thrust(fast) / orbit.mass();
        demand = leg >= Rise ? ascend(*this, maxAccel) : descend(*this, maxAccel);
    }
    V change = radar.local.global(impulse(in, dt, orbit, fast, demand, -radar.speed));
    if (seated && change.Dot(radar.radial) < radar.gravity * dt + 1.e-8) {
        // No sideways skating while secured to the landing struts.
        time += dt;
        auto r = moonFrame(epoch + time).global(anchor);
        p.r = r * ((seleneM + radar.ground) * .001);
        p.v = lunarSpin(epoch + time).Cross(p.r);
        return;
    }
    seated = false;
    coastGravity(p, dt, change * .001);
    time += dt;
}
} // namespace tide

namespace tide {
void Game::moonTrial(double altitude) {
    if (earth == 0.)
        earth = proper = 7.5 * 86400.;
    stage = 5;
    boost = work.turbo = true;
    system = 0;
    mode = Mode::Ship;
    phase = Phase::Space;
    flight.reset();
    flight.kit.pick = {1, 1, 2, 0, 0};
    flight.propellant = flight.kit.capacity();
    flight.epoch = earth;
    focus = moonId;
    // The practice orbit has its apsidal burn over the far side and
    // descends above the day hemisphere. No position is prescribed later.
    const auto axes = earthFrame(earth);
    const auto moon = lunarState(earth, earth);
    const auto ob = moonFrame(earth);
    V n = ob.global(moonNormal({-3.50, .105}));
    V d = unit(ob.y.Cross(n));
    double r = seleneM * .001 + altitude;
    ship.pos = core + (moon.r + axes.local(n) * r) / orbitalScale(0);
    flight.velocity = axes.local(d) * sqrt(lunarMu / r);
    flight.valid = flight.lunar = true;
    descendRock();
}
void Game::moonPractice(int preset) {
    // Called only by the title-screen training session. A reset never
    // changes the suspended save or skips the transfer in normal play.
    *this = Game();
    taken = 31;
    work.store = components(5400., 1200.);
    moonTrial();
    if (preset == 0)
        return;
    const V site = pickSite(moonNormal({-65.4406 * pi / 180., -4.33 * pi / 180.}));
    const auto frame = moonFrame(earth);
    const auto plane = moonTangent(site);
    const auto r = frame.global(site) * ((seleneM + moonHeight(site) + (preset == 1 ? 400. : 25.)) * .001);
    const V velocity = preset == 1 ? V(4.7, -9.5, 0.) : V(0., -1.35, 0.);
    const auto v = lunarSpin(earth).Cross(r) + frame.global(plane.global(velocity)) * .001;
    luna.start({r, v}, earth, flight.propellant);
    luna.nozzle = luna.throttle = std::min(1., luna.radar.gravity * flight.mass() / flight.thrust(boost));
    syncLander();
    say(preset == 1 ? "进近   /   抬头制动   Shift 微调   F 辅助"
                    : "接地   /   下沉 1.35 m/s    空格 保持推重比");
}

bool Game::descendRock() {
    if (deep() && localOrbit().primary == moonGravity)
        resumeOrbit();
    if (phase != Phase::Space || !flight.valid || !flight.lunar)
        return false;
    if (flight.plan.armed) {
        say("请先解除变轨计划");
        return false;
    }
    auto local = orbitState();
    if (length(local.r) > seleneM * .001 + 6400. || length(local.v) > 12.) {
        say("先进入低月轨道   /   下降高度上限 6400 km");
        return false;
    }
    auto f = earthFrame(flight.epoch);
    luna.start({f.global(local.r), f.global(local.v)}, earth, flight.propellant);
    flight.reset();
    phase = Phase::Lander;
    autoNav = toGate = false;
    focus = moonId;
    external = true;
    lookDown = false;
    observe(false);
    zoomShip = 1.;
    panShip = tiltShip = released = duration = 0.;
    syncLander();
    double reserve = flight.budget(boost);
    say(reserve < 2000.   ? "推进剂偏低   /   着陆可能失败   L 回轨"
        : reserve < 4600. ? "余量可能只够单程   /   L 回轨    F 辅助下降"
                          : "下降引擎待命   /   G 逆速   W 加推   F 辅助下降   L 回轨");
    return true;
}
void Game::syncLander() {
    if (!landingRock())
        return;
    auto& a = luna.radar;
    if (!luna.seated)
        luna.anchor = a.normal;
    ship = {{0., std::max(0., a.clearance), 0.}, luna.heading, luna.pitch};
    velocity = length(luna.p.v);
    flight.attitude = luna.attitude();
}
bool Game::exitLander() {
    if (!landingRock() || luna.crash || luna.seated)
        return false;
    if (!luna.safe() && length(luna.p.r) < lunarBoundary - 1.) {
        say("抬高近月点到 11 km 以上再切换");
        return false;
    }
    auto f = earthFrame(earth);
    auto moon = lunarState(earth, earth);
    flight.reset();
    flight.valid = flight.lunar = true;
    flight.epoch = earth;
    flight.velocity = f.local(luna.p.v);
    ship.pos = core + (moon.r + f.local(luna.p.r)) / orbitalScale(0);
    V along = unit(flight.velocity);
    flight.attitude = Quaternion::view(azimuth(along), asin(std::clamp(along.y, -1., 1.)));
    syncAttitude();
    velocity = length(luna.p.v);
    phase = Phase::Space;
    zoomShip = 1.;
    tiltShip = panShip = 0.;
    luna = {};
    lookDown = external = false;
    toGate = false;
    say("月球轨道   /   O 变轨    L 下降");
    return true;
}
void Game::landerControl(Lander::Program which) {
    if (!onThrusters() || luna.crash)
        return;
    if (luna.program == which)
        which = Lander::Hand;
    luna.setProgram(which);
    luna.warp = 0;
    if (lowFlight()) {
        say(which == Lander::Guide
                ? (luna.leg >= Lander::Rise ? "辅助爬升   /   目标 1200 m" : "辅助着陆   /   操纵即可接管")
            : which == Lander::Retrograde ? "水平制动   /   油门由你控制"
                                          : "手动接管   /   空格配平");
        return;
    }
    say(which == Lander::Guide        ? (luna.leg >= Lander::Rise ? "辅助上升   /   目标高度 60 km"
                                                                  : "辅助下降   /   操纵油门或姿态即可接管")
        : which == Lander::Retrograde ? "逆速姿态   /   手动油门"
                                      : "手动接管   /   X 关机");
}
void Game::retryTouchdown() {
    if (!landingRock() || !luna.crash)
        return;
    auto old = moonFrame(luna.epoch);
    auto now = moonFrame(earth);
    auto state = luna.restore;
    state.r = now.global(old.local(state.r));
    state.v = now.global(old.local(state.v));
    flight.propellant = luna.fuel;
    bool rise = luna.leg >= Lander::Rise;
    luna.start(state, earth, flight.propellant);
    if (rise) {
        luna.seated = true;
        luna.leg = Lander::Rise;
    }
    syncLander();
    say("已恢复本次点火前状态");
}
void Game::approachRock(const Control& in, double dt) {
    auto& l = luna;
    flash = std::max(0., flash - dt);
    toastTime = std::max(0., toastTime - dt);
    if (l.crash)
        return;
    double elapsed = l.limit(in, dt);
    l.rate = elapsed / dt;
    for (double left = elapsed; left > 1.e-9;) {
        const bool ballistic =
            l.nozzle < 1.e-6 && l.throttle == 0. && !in.move && !in.jump &&
            (l.program != Lander::Guide || l.leg == Lander::Drift || l.leg == Lander::CoastUp);
        double h = std::min(left, ballistic && l.radar.height > 35000. ? 10. : .0833333333333333);
        if (l.radar.clearance < 120.)
            h = std::min(h, .025);
        // Do not span ignition with a large Kepler step.
        if (l.leg == Lander::CoastUp && h > .1 && elements(l.p, lunarMu).toHigh < 42.)
            h = .08333333333;
        if (l.program == Lander::Guide && l.leg == Lander::Drift && h > .1) {
            double v = std::min(l.radar.speed.y, 0.);
            double stop = v * v / (2. * std::max(1.5, .7 * flight.thrust(boost) / flight.mass() - 1.67));
            if (l.radar.height < std::max(36000., stop * 1.5 + 22000.) - v * 12.)
                h = .0833333333333333;
        }
        l.advance(in, h, flight, boost);
        earth += h;
        proper += h;
        stepSatellites(h);
        left -= h;
        l.measure(earth);
        auto& r = l.radar;
        if (!l.seated && r.clearance <= 0.) {
            l.lastImpact = -r.speed.y;
            l.lastDrift = r.lateral;
            l.nozzle = l.throttle = 0.;
            l.anchor = r.normal;
            if (l.lastImpact > captureSpeed || r.lateral > 1.8 || r.grade > .39 ||
                cos(l.pitch) * cos(l.bank) < .949) {
                l.crash = true;
                flash = .48;
                say("着陆架过载   /   R 重试");
                syncLander();
                return;
            }
            parkRock();
            return;
        }
        if (length(l.p.r) >= lunarBoundary - 1.) {
            exitLander();
            return;
        }
        if (l.program == Lander::Guide && l.leg == Lander::Insert && std::abs(r.speed.y) < .16 && l.safe()) {
            auto e = elements(l.p, lunarMu);
            if (e.closed && e.eccentricity < .00019) {
                exitLander();
                return;
            }
        }
    }
    syncLander();
}
} // namespace tide

namespace tide {
void Game::parkRock() {
    auto& l = luna;
    auto& r = l.radar;
    lookDown = l.seated = false;
    l.throttle = l.nozzle = 0.;
    l.landed = true;
    l.warp = 0;
    l.pitch = l.bank = 0.;
    l.program = Lander::Hand;
    l.p.r = r.radial * ((seleneM + r.ground) * .001);
    l.p.v = lunarSpin(earth).Cross(l.p.r);
    mode = Mode::Foot;
    phase = Phase::Ground;
    external = false;
    flight.reset();
    ship = {{}, l.heading, 0.};
    roadCar = car;
    auto side = right(l.heading);
    car = {side * 6. + forward(l.heading) * 1.8, l.heading, 0.};
    car.pos.y = floorAt(car.pos);
    body = {side * 4.2 - forward(l.heading) * 1.2, wrap(l.heading - .97), -.14};
    body.pos.y = floorAt(body.pos);
    velocity = vertical = bob = gait = 0.;
    motion = {};
    panSurface = tiltSurface = wheelAngle = steering = wheelSpin = turnRate = lateralG = longG = roadPitch =
        roadBank = 0.;
    charge = 100.;
    swim = {};
    snowField.clear();
    say("接地   /   C 月球车   K 取样   E 登船");
}
void Game::exploreRock(const Control& in, double dt) {
    if (factory)
        return;
    auto& l = luna;
    bool driving = mode == Mode::Car;
    toastTime = std::max(0., toastTime - dt);
    flash = std::max(0., flash - dt);
    double elapsed = in.wait && !driving && std::abs(vertical) < 1.e-7 ? dt * 3600. : dt;
    proper += elapsed;
    earth += elapsed;
    stepSatellites(elapsed);
    if (elapsed > dt)
        return;
    if (!freeDrive)
        charge = std::max(0., charge - dt * (in.sprint ? .29 : .132));
    if (charge <= 0.) {
        boardRock(Command::Recall);
        return;
    }
    V start = body.pos, old = car.pos;
    const double gravity = lunarMu * 1.e9 / pow(seleneM + l.radar.ground, 2.);
    if (driving) {
        driveGround(car, in, 0., 1., dt);
        l.suspension -= gravity * dt;
        double floor = floorAt(car.pos);
        double y = old.y + l.suspension * dt;
        if (y <= floor) {
            double rise = (floor - old.y) / dt;
            l.suspension = std::clamp(rise, -3., std::max(0., std::abs(velocity) * .28));
            y = floor;
        }
        car.pos.y = y;
        look(0., in.tilt * dt * 1.27);
    } else {
        look(in.turn * dt * 1.8, in.tilt * dt * 1.35);
        V wish = forward(body.yaw) * in.move + right(body.yaw) * in.strafe;
        wish = wish * ((in.sprint ? 4.64 : 2.24) / std::max(1., length(wish)));
        double support = floorAt(start);
        bool planted = start.y < support + .022 && vertical <= 0.;
        if (planted) {
            V error = wish - l.drift;
            l.drift += error * std::min(1., dt * 2.8 / std::max(.0001, length(error)));
            if (in.jump)
                vertical = 2.06;
        }
        moveGround(l.drift * dt);
        double moved = flat(start, body.pos);
        if (moved < length(l.drift) * dt * .33)
            l.drift *= std::exp(-dt * 22.);
        vertical -= gravity * dt;
        body.pos.y += vertical * dt;
        support = floorAt(body.pos);
        if (body.pos.y <= support) {
            body.pos.y = support;
            vertical = 0.;
            bob += moved * 3.7;
            gait += (saturate(moved / dt * .47) - gait) * (1. - exp(-dt * 12.));
        }
    }
    snowStep(start, old, dt);
}
void Game::boardRock(Command c) {
    auto& l = luna;
    if (c == Command::Battery) {
        moonBeacon = !moonBeacon;
        say(moonBeacon ? "工作灯已开启" : "工作灯已关闭");
        return;
    }
    if (landingRock()) {
        if (c == Command::Recall) {
            if (l.seated && !l.crash) {
                if (l.nozzle > .0001 || l.throttle > .0001)
                    say("关机后才能离座   X");
                else
                    parkRock();
            } else
                retryTouchdown();
        }
        if (c == Command::Pilot)
            landerControl(Lander::Guide);
        return;
    }
    if (c == Command::Recall) {
        mode = Mode::Foot;
        velocity = vertical = 0.;
        body = {right(l.heading) * 4.2 - forward(l.heading) * 1.2, wrap(l.heading - .97), -.14};
        body.pos.y = floorAt(body.pos);
        charge = 100.;
        l.drift = {};
        motion = {};
        car = {right(l.heading) * 6. + forward(l.heading) * 1.8, l.heading, 0.};
        car.pos.y = floorAt(car.pos);
        steering = turnRate = roadBank = roadPitch = lateralG = longG = panSurface = tiltSurface =
            l.suspension = 0.;
        say("人员和月球车已返回着陆架");
    } else if (c == Command::Car) {
        if (mode == Mode::Car && (std::abs(velocity) > .55 || car.pos.y - floorAt(car.pos) > .21)) {
            say("按住空格停车再离座");
            return;
        }
        if (mode == Mode::Foot && (flat(car.pos, body.pos) > 5.4 || std::abs(vertical) > .2)) {
            say("靠近月球车再上车");
            return;
        }
        mode = mode == Mode::Car ? Mode::Foot : Mode::Car;
        if (mode == Mode::Foot) {
            V next = car.pos - right(car.yaw) * 1.8;
            if (flat(next, V{}) < 3.8)
                next = car.pos + right(car.yaw) * 1.8;
            body = {next, car.yaw, -.12};
            body.pos.y = floorAt(next);
            say("离开月球车");
        } else
            say("月球车   /   W S 驱动    A D 转向    空格 制动    C 离座");
        l.drift = {};
        motion = {};
        steering = turnRate = roadBank = roadPitch = lateralG = longG = panSurface = tiltSurface = 0.;
        velocity = vertical = l.suspension = 0.;
    } else if (c == Command::Use && mode == Mode::Foot) {
        if (flat(body.pos, {}) > 6.8 || std::abs(vertical) > .5) {
            say("靠近着陆架登船");
            return;
        }
        if (flat(car.pos, {}) > 18.) {
            say("请先把月球车开回着陆架 18 m 内");
            return;
        }
        V n = moonFrame(earth).global(l.anchor);
        V r = n * ((seleneM + moonHeight(l.anchor)) * .001);
        car = roadCar;
        phase = Phase::Lander;
        mode = Mode::Ship;
        external = true;
        panShip = tiltShip = 0.;
        zoomShip = 1.;
        l.start({r, lunarSpin(earth).Cross(r)}, earth, flight.propellant);
        l.seated = true;
        l.leg = Lander::Rise;
        l.heading = pi * .5;
        snowField.clear();
        syncLander();
        say(flight.budget(boost) < 1900. ? "返航余量偏低    R 离座"
                                         : "返回级待命   /   W 起飞   ↓ 前倾   F 辅助入轨   R 离座");
    } else if (c == Command::Drone)
        say("真空环境   /   旋翼无法产生升力");
    else if (c == Command::Collect && mode == Mode::Foot) {
        if (std::abs(vertical) > .1 || charge < 3.) {
            say("采样需要站稳并有足够电量");
            return;
        }
        // Keys from the 3 m Moon-fixed grid occupy a reserved band outside
        // the extent of the small Proxima site (top bits 10).
        Geo p = location();
        uint64_t code = UINT64_C(0xa350000000000000) | (uint64_t((p.lon + pi) * seleneM / 3.) << 22) |
                        uint64_t((p.lat + pi * .5) * seleneM / 3.);
        auto it = std::lower_bound(work.mined.begin(), work.mined.end(), code);
        if (it != work.mined.end() && *it == code) {
            say("此处已采样   /   移动 3 m");
            return;
        }
        if (work.mined.size() >= 65536 || flight.cargo + 3.2 > 22000.) {
            say("采样舱已满");
            return;
        }
        work.mined.insert(it, code);
        // Approximate game mixture of modelled elements, 2 L loosely packed.
        Matter scoop{{.352, .352, 0., 0., 1.472, 0., .736, 0., 0., .096, 0., .192}};
        flight.cargo += scoop.mass();
        work.store.add(scoop);
        charge -= 2.5;
        say("月壤   2.0 L   /   返回质量增加 3.2 kg");
    }
}
} // namespace tide

namespace tide {
void Lander::save(std::ostream& f) const {
    auto vec = [&](V v) { f << v.x << " " << v.y << " " << v.z << " "; };
    f << "DESCENT ";
    for (V v : {p.r, p.v, restore.r, restore.v, anchor, target, drift})
        vec(v);
    f << fuel << " " << epoch << " " << time << " " << throttle << " " << nozzle << " " << pitch << " " << bank
      << " " << heading << " " << exitAngle << " " << lastImpact << " " << lastDrift << " " << rate << " "
      << warp << " " << int(program) << " " << int(leg) << " " << seated << " " << crash << " " << suspension
      << " " << ridge << "\n";
}
bool Lander::load(std::istream& f, double now) {
    int prog, step;
    std::string label;
    if (!(f >> label) || label != "DESCENT")
        return false;
    for (V* v : {&p.r, &p.v, &restore.r, &restore.v, &anchor, &target, &drift})
        if (!(f >> v->x >> v->y >> v->z))
            return false;
    if (!(f >> fuel >> epoch >> time >> throttle >> nozzle >> pitch >> bank >> heading >> exitAngle >>
          lastImpact >> lastDrift >> rate >> warp >> prog >> step >> seated >> crash >> suspension >> ridge))
        return false;
    auto range = [](double x, double lo, double hi) { return x >= lo && x <= hi; };
    auto position = [&](KeplerState p) {
        return range(length(p.r), 1700., lunarBoundary + 25.) && length(p.v) < 120.;
    };
    if (!position(p) || !position(restore) || std::abs(length(anchor) - 1.) > 1.e-6 ||
        !(length(target) < 1.e-9 || std::abs(length(target) - 1.) < 1.e-7) || length(drift) > 5. ||
        !range(fuel, 0., 13700.001) || !range(epoch, 0., now + .01) || !range(time, 0., now + .01) ||
        !(landed ? epoch + time <= now + 1. : std::abs(epoch + time - now) < 1.) || !range(throttle, 0., 1.) ||
        !range(nozzle, 0., 1.) || !range(pitch, -1.79, 1.79) || !range(bank, -1.57, 1.57) ||
        std::abs(heading) > pi + .01 || std::abs(exitAngle) > pi + .01 || !range(rate, 0., 2401.) ||
        !range(lastImpact, -1.e5, 1.e5) || !range(lastDrift, 0., 1.e5) || !range(warp, 0, 5) ||
        !range(prog, Hand, Guide) || !range(step, Approach, Insert) || !range(suspension, -128., 128.) ||
        !range(ridge, 0., 300.) || (seated && (landed || crash || step < Rise)) || (landed && crash))
        return false;
    program = Program(prog);
    leg = Leg(step);
    measure(landed ? epoch + time : now);
    return length(radar.normal - anchor) < .0001;
}
} // namespace tide
