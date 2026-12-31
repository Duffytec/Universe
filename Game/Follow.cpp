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

void ScoutPilot::pursuit(const Game& g, bool scan) {
    const auto& t = g.traffic;
    auto& q = g.quad;
    auto& spec = q.spec();
    auto p = g.drone.pos;
    index = resolve(t, subject.unit.skin.key, index);
    if (index < 0) {
        state = Lost;
        return;
    }
    const auto a = t.vehicle(index);
    double range = length(a.centre() - p);
    if (range > 302. || (a.pos - subject.unit.pos).GetSquaredLength() > 7. * 7.) {
        state = Lost;
        return;
    }
    subject = {a, range, t.speed(index)};
    distance = range;
    target = requested = a.centre();
    // Velocity feed-forward on straights. Round the follow offset through
    // turns instead of swinging the reference across an entire junction.
    const V tangent = forward(a.yaw);
    travel = tangent * subject.speed;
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
    double full = spec.sprint * 1.5;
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
