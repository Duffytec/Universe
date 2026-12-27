#include "World.h"

namespace tide {
namespace {
constexpr double ceiling = 1200.;
const V up(0., 1., 0.);
V horizontal(V p) {
    return {p.x, 0., p.z};
}
double pull(int world, double altitude) {
    double r = bodies[home(world)].radiusKm + altitude * .001;
    return 1000. * gravityKm(world) / (r * r);
}
V aero(const Game& g) {
    // Fictional atmospheres. The air-relative velocity is in the landing
    // tangent frame. A small diurnal wind dies away at the rock surface.
    auto& r = g.luna.radar;
    bool sea = g.system == 1;
    double rho = (sea ? 1.18 : .19) * exp(-r.height / (sea ? 8200. : 6700.));
    V wind = V(2.7 + 1.4 * sin(.13 * g.proper), 0., 1.8 * cos(.33 * g.proper)) *
             (smooth(r.clearance / 38.) * (sea ? 1. : .58));
    V v = r.speed - wind;
    V axis = g.luna.attitude().turn(up);
    double broadside = fabs(axis.Dot(unit(v)));
    double cdA = (.32 + .79 * broadside) * g.flight.kit.body().liftArea;
    return v * (-.5 * rho * cdA * length(v) / g.flight.mass());
}
V assist(const Game& g, V drag) {
    const auto& l = g.luna;
    const auto& a = l.radar;
    const double vmax = g.flight.thrust(g.boost) / g.flight.mass();
    const double b = std::clamp((vmax - a.gravity) * .49, .32, 8.);
    auto relative = horizontal(pads[g.system] - g.ship.pos);
    double distance = length(relative);
    double h = std::max(0., a.clearance);
    // Reserve height while diverting, and follow a speed envelope that
    // includes a braking margin, a flare and a final constant sink rate.
    double room = h - std::min(180., std::max(0., distance - .32) * 1.18);
    double target =
        room < 0. ? std::min(17., -.52 * room) : -std::min({72., sqrt(2. * b * room + .24), .54 + .26 * room});
    double feed = std::min(b, std::max(0., -a.speed.y) * std::min(.26, b / std::max(.6, -target)));
    V drift = unit(relative) * std::min({25., distance * .59, sqrt(3.4 * distance)});
    if (l.leg >= Lander::Rise) {
        target = std::min(67., 9. + .61 * h);
        feed = 0.;
        drift = {};
    }
    double climb =
        std::clamp(a.gravity + (target - a.speed.y) * (h < 80. ? 2.1 : .92) + feed - drag.y, 0., vmax * .993);
    V correction = (drift - horizontal(a.speed)) * 1.46 - horizontal(drag);
    double side = std::min({length(correction), .53 * climb, sqrt(std::max(0., vmax * vmax - climb * climb))});
    return up * climb + unit(correction) * side;
}
} // namespace

// Ground probes use the same gear extents and belly reference as the hull.
// The terrain is queried on demand, never rasterised for a full region.
V Game::landingGround(V p, double yaw, double& grade, bool& unstable) const {
    double offset[] = {.004, .51, .846};
    V centre = p - forward(yaw) * offset[flight.kit.pick[0]];
    double h = floorAt(p), low = h, high = h, dx = 0., dz = 0.;
    auto forwardAxis = forward(yaw) * 1.72, across = right(yaw) * 1.19;
    for (int side : {-1, 1})
        for (int end : {-1, 1}) {
            double height = floorAt(centre + across * side + forwardAxis * end);
            high = std::max(high, height);
            low = std::min(low, height);
            dx += side * height;
            dz += end * height;
        }
    grade = atan(hypot(dx / 4.76, dz / 6.88));
    unstable = high - low > .948 || grade > .30;
    return {p.x, high, p.z};
}
void Game::syncVertical() {
    auto& l = luna;
    auto& r = l.radar;
    r.height = ship.pos.y;
    r.gravity = pull(system, r.height);
    r.radial = up;
    r.lateral = length(horizontal(r.speed));
    r.ground = landingGround(ship.pos, l.heading, r.grade, approach.unstable).y;
    double waterTop = system == 1 ? waterAt(ship.pos) : -1.e8;
    approach.wet = waterTop > r.ground;
    r.ground = std::max(r.ground, waterTop);
    approach.occupied = false;
    for (auto& p : work.pieces) {
        if (p.site != system || p.onboard() || p.p.y + p.top < r.ground ||
            flat(p.p, ship.pos) > p.radius() + 2.84)
            continue;
        approach.occupied = true;
        r.ground = std::max(r.ground, p.p.y + p.top);
    }
    r.clearance = r.height - r.ground;
    auto a = flight.thrust(boost) / flight.mass() - r.gravity;
    double down = std::max(0., -r.speed.y);
    approach.stop = down * .24 + down * down / (2. * std::max(.001, a));
    ship.pitch = l.pitch;
    ship.yaw = l.heading;
    flight.attitude = l.attitude();
    velocity = length(r.speed) * .001;
}
void Game::requestApproach() {
    if (!system || (phase != Phase::Space && phase != Phase::Descending))
        return;
    if (phase == Phase::Descending) {
        startVertical(false);
        return;
    }
    if (approach.requested && autoNav) {
        setGuidance(false);
        say("已取消进近");
        return;
    }
    if (flight.budget(boost) < 730. || flight.thrust(boost) / flight.mass() < pull(system, 0.) * 1.075) {
        say("推进余量不足   /   F 快速着陆");
        return;
    }
    toGate = false;
    setGuidance(true);
    approach.requested = true;
    say("正在接近着陆区   /   进入低空后由你驾驶");
}
void Game::startVertical(bool rising) {
    if (!system)
        return;
    if (rising &&
        (flight.budget(boost) < 550. || flight.thrust(boost) / flight.mass() < 1.075 * pull(system, pad().y))) {
        say("推进余量不足   /   E 轨道接驳");
        return;
    }
    approach.requested = false;
    double resume = phase == Phase::Descending && duration > 0. ? std::clamp(ship.pos.y, 25., 960.) : 960.;
    mode = Mode::Ship;
    phase = Phase::Vertical;
    swim = {};
    vertical = 0.;
    water = {};
    ripples.stop();
    observe(false);
    lookDown = false;
    external = true;
    panShip = tiltShip = duration = released = 0.;
    zoomShip = 1.;
    autoNav = toGate = false;
    flight.reset();
    auto& l = luna;
    l = {};
    l.fuel = flight.propellant;
    l.epoch = earth;
    l.heading = approach.yaw;
    if (rising) {
        ship.pos = pad();
        l.seated = true;
        l.leg = Lander::Rise;
    } else {
        double k = std::sqrt(resume / 960.);
        ship.pos = pads[system] + V(-16. * k * k, resume, 80. * k * k);
        l.radar.speed = {.72 * k, -24. * k, -3.6 * k};
    }
    syncVertical();
    if (!rising) {
        l.nozzle = l.throttle =
            saturate((l.radar.gravity - aero(*this).y) * flight.mass() / flight.thrust(boost));
    }
    say(rising ? "手动起飞    W 加推    F 辅助上升" : "手动进近    W 加推    G 水平制动    F 辅助");
}
void Game::finishVertical() {
    phase = Phase::Space;
    ship.pos = landing;
    toGate = true;
    auto at = unit(aimingPoint() - landing);
    ship.pitch = asin(std::clamp(at.y, -1., 1.));
    ship.yaw = azimuth(at);
    setParking();
    external = lookDown = false;
    approach = {};
    luna = {};
    attach();
    say("已接入停泊轨道   /   O 变轨    G 更换目标");
}
void Game::parkVertical() {
    approach.parking = ship.pos;
    approach.yaw = luna.heading;
    luna = {};
    dock();
}
void Game::verticalCommand(Command c) {
    if (c == Command::Pilot)
        landerControl(Lander::Guide);
    if (c != Command::Recall)
        return;
    if (luna.crash) {
        bool rising = luna.leg >= Lander::Rise;
        flight.propellant = luna.fuel;
        startVertical(rising);
    } else if (luna.seated) {
        if (luna.throttle > .0001 || luna.nozzle > .0001)
            say("关机后才能离座   X");
        else
            parkVertical();
    } else {
        // An explicit rescue action. Do not trap a depleted pilot here.
        luna = {};
        approach = {};
        dock();
        say("救援接驳完成");
    }
}
void Game::stepVertical(const Control& in, double dt) {
    flash = std::max(0., flash - dt);
    toastTime = std::max(0., toastTime - dt);
    auto& l = luna;
    if (l.crash)
        return;
    auto& a = l.radar;
    double delta = l.limit(in, dt);
    l.rate = delta / dt;
    for (double left = delta; left > 1.e-9;) {
        // Resolve actuator lag and all gear contacts even on warp.
        double h = std::min(left, a.clearance > 60. ? 1. / 40. : tick);
        V drag = aero(*this);
        V demand = l.program == Lander::Guide ? assist(*this, drag) : V{};
        V anti = horizontal(a.speed) * 1.45 + horizontal(drag);
        V stabilize = up * a.gravity - unit(anti) * std::min(length(anti), a.gravity * .44);
        V dv = l.impulse(in, h, flight, boost, demand, stabilize) + (drag - up * a.gravity) * h;
        left -= h;
        earth += h * ratio();
        proper += h;
        l.time += h;
        stepSatellites(h);
        if (l.seated && dv.y <= 1.e-7) {
            if (!flight.propellant)
                l.throttle = 0.;
            syncVertical();
            continue;
        }
        l.seated = false;
        ship.pos += (a.speed + dv * .5) * h;
        a.speed += dv;
        syncVertical();
        if (a.clearance <= 0. && (a.speed.y <= 0. || a.clearance < -.01)) {
            l.lastImpact = std::max(0., -a.speed.y);
            l.lastDrift = a.lateral;
            l.nozzle = l.throttle = 0.;
            ship.pos.y = a.ground;
            if (approach.unsafe() || l.lastImpact > 2.7 || l.lastDrift > 1.8 ||
                cos(l.pitch) * cos(l.bank) < .949) {
                l.crash = true;
                l.rate = 1.;
                l.warp = 0;
                flash = .44;
                return;
            }
            parkVertical();
            say("着陆完成    G 手动起飞    E 快速升空");
            return;
        }
        if (ship.pos.y >= ceiling && a.speed.y > 0.) {
            finishVertical();
            return;
        }
    }
}
} // namespace tide
