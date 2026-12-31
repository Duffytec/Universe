#include "ScoutPilot.h"

namespace tide {
namespace {
// Cache the lane slot, but invalidate it when a streamed circuit is
// replaced or a motor is removed. Never silently chase its successor.
int resolve(const Traffic& traffic, MotorID key, int slot) {
    if (slot >= 0 && slot < traffic.total() && traffic.available(slot) && traffic.key(slot) == key)
        return slot;
    for (int i = 0; i < traffic.total(); ++i)
        if (traffic.available(i) && traffic.key(i) == key)
            return i;
    return -1;
}
} // namespace

const char* ScoutPilot::follow(Game& g, const MotorTarget& pick) {
    if (g.mode != Mode::Drone || !g.canTransfer() || !pick.unit.skin.key.traffic())
        return "请对准行驶中的车辆";
    auto& t = g.traffic;
    int i = resolve(t, pick.unit.skin.key, -1);
    if (i < 0)
        return "车辆已离开";
    auto car = t.vehicle(i);
    auto p = g.drone.pos;
    double range = length(p - car.centre());
    if (!std::isfinite(range) || range > 292. || length(car.pos - pick.unit.pos) > 12.)
        return "车辆已离开跟拍范围";
    if (auto error = preflight(g, range))
        return error;
    release();
    index = i;
    carrier = Mode::Drone;
    state = Climb;
    start = p;
    altitude = p.y;
    subject = {car, range, t.speed(i)};
    target = requested = car.centre();
    distance = range;
    bearing = car.yaw;
    travel = forward(car.yaw) * subject.speed;
    reference = {g.quad.velocity.x, 0., g.quad.velocity.z};
    course = g.quad.heading;
    return nullptr;
}

// A roof launch and a gimbal lock are separate states. Do not switch the
// driver to a rear-facing lens until the quad has climbed out of the body.
const char* ScoutPilot::film(Game& g) {
    if (!g.roadSeat() || g.phase != Phase::Ground)
        return "请先进入地面车辆";
    if (!g.freeDrive && g.stage < 2)
        return "请先解锁无人机    或开启自由驾驶";
    if (!g.freeDrive && g.droneCharge < 4.)
        return "无人机电量低";
    if (!g.paired()) {
        const V size = g.roadSkin().size();
        V launch =
            g.car.pos + V{0., std::max(size.y, g.cycling() ? 1.84 : 1.03) + .46 + std::abs(g.motion.heave), 0.};
        if (!g.clearSurface(launch, launch, Mode::Drone) || launch.y < g.waterAt(launch) + .49)
            return "车顶空间不足    驶至开阔处再试";
        for (int i = 1; i <= 12; ++i) {
            V probe = launch + V{0., .62 * i, 0.};
            if (!g.clearSurface(probe, probe, Mode::Drone))
                return "上方有遮挡    驶至开阔处再试";
        }
        if (g.freeDrive)
            g.droneCharge = 100.;
        g.drone = {launch, g.car.yaw, -.37};
        g.quad.start(g.drone);
        V speed = forward(g.car.yaw) * g.velocity + right(g.car.yaw) * g.motion.lateral;
        g.quad.velocity = speed * std::min(1., 59. / std::max(.1, length(speed)));
        g.wing = Game::Wing::Launch;
    } else {
        if (g.quad.stopped || g.quad.top().y < .44)
            return "暂时无法跟拍    Y 收回";
        g.quad.select(Quad::Height, g.drone);
        g.wing = Game::Wing::Tracking;
    }
    release();
    chaseOwn = true;
    carrier = Mode::Drone;
    state = Climb;
    start = g.drone.pos;
    altitude = start.y;
    StreetMotor car{g.roadSkin(), g.car.pos, g.car.yaw};
    target = requested = car.centre();
    distance = length(target - start);
    subject = {car, distance, g.velocity};
    bearing = g.car.yaw;
    travel = forward(bearing) * g.velocity + right(bearing) * g.motion.lateral;
    course = g.quad.heading;
    reference = {g.quad.velocity.x, 0., g.quad.velocity.z};
    return nullptr;
}
// In manual camera flight the road controller remains in charge. Without
// a route the vehicle brakes to a stop, including on a slope.
Control ScoutPilot::split(const Game& g, Control input, bool driving) {
    if (!g.flyingCamera())
        return input;
    Control coast{};
    coast.wait = driving && input.wait;
    if (!driving)
        coast.brake = 1.;
    return coast;
}
void ScoutPilot::alongside(Game& g, const Control& wheels, const Control& sticks, double dt) {
    if (!g.paired() || !current(g)) {
        g.recallCamera();
        release();
        g.step(wheels, dt);
        return;
    }
    auto air = g.flyingCamera() ? sticks : update(g, {}, dt);
    g.step(wheels, dt);
    if (!g.paired()) {
        g.recallCamera();
        release();
        return;
    }
    g.flyQuad(air, dt);
    auto d = g.drone.pos - g.car.pos;
    double gap = length(d);
    bool flat = !g.freeDrive && g.droneCharge <= 2.;
    bool contact = g.quad.impact > .2 || g.quad.top().y < .34;
    bool lost = !moving() || gap > 300. || (g.wing == Game::Wing::Launch && age > 10.);
    if (flat || contact || lost) {
        g.recallCamera();
        release();
        g.say(flat      ? "无人机电量低    切回驾驶视角"
              : contact ? "飞行受阻    切回驾驶视角"
                        : "跟拍超出范围    切回驾驶视角");
        return;
    }
    if (g.wing == Game::Wing::Launch && d.y > 6. && gap > 8. && g.quad.blend > .95) {
        g.wing = Game::Wing::Tracking;
        g.say("伴飞    鼠标环绕    滚轮调距    V 手飞    Y 收回");
    }
}
void ScoutPilot::pursuit(const Game& g, bool scan) {
    const auto& t = g.traffic;
    auto& q = g.quad;
    auto& spec = q.spec();
    auto p = g.drone.pos;
    if (!chaseOwn) {
        index = resolve(t, subject.unit.skin.key, index);
        if (index < 0) {
            state = Lost;
            return;
        }
    }
    const auto a = chaseOwn ? StreetMotor{g.roadSkin(), g.car.pos, g.car.yaw} : t.vehicle(index);
    double range = length(a.centre() - p);
    if (range > 302. || (!chaseOwn && (a.pos - subject.unit.pos).GetSquaredLength() > 7. * 7.)) {
        state = Lost;
        return;
    }
    subject = {a, range, chaseOwn ? g.velocity : t.speed(index)};
    distance = range;
    target = requested = a.centre();
    // Velocity feed-forward on straights. Round the follow offset through
    // turns instead of swinging the reference across an entire junction.
    const V tangent = forward(a.yaw);
    travel = tangent * subject.speed;
    if (chaseOwn)
        travel += right(a.yaw) * g.motion.lateral;
    // Slew the camera boom around the subject even for a sudden half-turn.
    // Bound reference acceleration separately from the rotor controller.
    // Obstacle braking below always has priority over this smoothing.
    boom += std::clamp(standOff - boom, -.45, .45);
    double step = std::min(.067, .52 / boom);
    bearing = wrap(bearing + std::clamp(wrap(a.yaw + side - bearing) * .29, -step, step));
    V error = target - forward(bearing) * boom - p;
    error.y = 0.;
    V delta = travel + error * .58 - reference;
    V desired = reference + delta * std::min(1., .33 / std::max(.001, length(delta)));
    double request = length(desired);
    V direction = request > .015 ? desired / request : tangent;
    double along = q.velocity.Dot(direction);
    // Probe the stopping corridor at 8 Hz. High-speed passes look further
    // ahead than a waypoint hover. No artificial warp to a faster vehicle.
    V drift{q.velocity.x, 0., q.velocity.z};
    double groundspeed = length(drift);
    V probe = direction;
    if (groundspeed > 3. && along < groundspeed * .998) {
        auto blend = std::clamp(.5 + (groundspeed - along) * .032, .5, .96);
        probe = unit(drift * (blend / groundspeed) + direction * (1. - blend));
    }
    double reach = std::clamp(29. + groundspeed * (.9 + groundspeed * .25), 36., 132.);
    double cap = airClearance(g, scan, probe, reach, target.y + 13.5 + standOff * .37 + elevation);
    if (cap < 0.)
        return;
    input.direct = true;
    input.sprint = true;
    double full = spec.dash();
    speed = std::min({request, full, cap});
    reference = direction * speed;
    state = cap < std::min(request, full) ? Climb : Cruise;
    if (flat(target, p) > 2.)
        course = azimuth(target - p);
    input.turn = std::clamp(wrap(course - q.heading) * .68, -.46, .46);
    input.move = speed * direction.Dot(forward(q.heading)) / full;
    input.strafe = speed * direction.Dot(right(q.heading)) / full;
    input.lift /= 1.85;
}

void Quad::frame(V sight, const Pilot& drone, double dt) {
    if (sight.GetSquaredLength() < .01 || mode != Height || stopped) {
        blend = std::max(0., blend - 3.8 * dt);
        return;
    }
    if (blend <= 0.) {
        lensYaw = drone.yaw;
        lensTilt = drone.pitch;
        focal = 1.;
    }
    // Slew-limited independent gimbal. The physical body is still rotated
    // only by the four rotors. Avoid a yaw flip directly above the roof.
    double span = std::hypot(sight.x, sight.z);
    if (span > .65)
        lensYaw = wrap(lensYaw + std::clamp(wrap(azimuth(sight) - lensYaw), -3.8 * dt, 3.8 * dt));
    lensTilt += std::clamp(atan2(sight.y, span) - lensTilt, -2.7 * dt, 2.7 * dt);
    // Keep distant traffic legible without changing the field of view
    // every time the subject turns. Optical zoom narrows the render frustum.
    double desired = std::clamp(length(sight) / 20., 1., 4.2);
    focal += std::clamp(desired - focal, -1.9 * dt, 1.9 * dt);
    blend = std::min(1., blend + 3.4 * dt);
}

Quaternion Quad::optics(double pitch) const {
    Quaternion fixed = q * Quaternion::axis({pitch, 0., 0.});
    if (fpv || blend <= 0.)
        return fixed;
    auto aim = Quaternion::view(lensYaw, lensTilt);
    if (blend >= 1.)
        return aim;
    double t = smooth(blend);
    double u = fixed.w * aim.w + fixed.v.Dot(aim.v) < 0. ? t - 1. : 1. - t;
    Quaternion result{fixed.w * u + aim.w * t, fixed.v * u + aim.v * t};
    result.normalize();
    return result;
}
} // namespace tide
