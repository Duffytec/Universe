#pragma once
#include "World.h"

namespace tide {
// A stabilized short-range lens just beyond the rear bumper. The casing
// follows the road slope, the guides use wheelbase and body dimensions.
struct RearLens {
    static constexpr int probes = 32;
    static constexpr double offset = .072, pitch = .58;
    double height, halfWidth, clearance, bend, overhang, length;
    V pos, rightAxis, up, back;
    static V envelope(MotorSkin skin);
    static bool live(const Game& g) {
        return g.kit.bumper && g.roadSeat() && !g.airborneCamera() && !g.cycling() && g.sensing() &&
               !g.kit.lidar() && g.kit.mount == 2;
    }
    explicit RearLens(const Game& g) {
        const auto skin = g.roadSkin();
        const auto size = envelope(skin);
        auto gear = g.runningGear();
        height = std::clamp(.54 * size.y, .754, 1.247);
        halfWidth = size.x * .5;
        clearance = size.y;
        length = size.z;
        overhang = skin.plant() ? length : std::max(0., length - gear.halfBase);
        // Short extrapolation of actual track velocity for the pivot drive.
        // A neutral pivot does not have a reverse course.
        bend = skin.plant() ? (g.velocity < -.35 ? std::clamp(g.turnRate / g.velocity, -.238, .238) : 0.)
                            : std::tan(g.wheelAngle) / (gear.halfBase * 2.);
        back = -forward(g.car.yaw, g.roadPitch);
        V side = right(g.car.yaw);
        rightAxis = side * cos(g.roadBank) + back.Cross(side) * sin(g.roadBank);
        up = back.Cross(rightAxis);
        pos = g.car.pos + up * height + back * (length + offset);
    }
};
// Constant work per nearby vehicle, once per rear camera refresh. No
// pair table, collision world, extra camera texture or CPU pixel scans.
// All inputs are local metre and metre/second values, before projection.
struct Passing {
    V p, ahead, side, half;
    double speed;
    int mask = 0;
    explicit Passing(const Game& g)
        : p(g.car.pos), ahead(forward(g.car.yaw)), side(right(g.car.yaw)), half(g.roadSkin().size() * .5),
          speed(g.velocity) {}
    void test(V pos, double heading, V size, V velocity) {
        V rel = pos - p;
        if (rel.GetSquaredLength() > 54. * 54.)
            return;
        double x = rel.Dot(side), z = rel.Dot(ahead);
        if (std::abs(x) < 1.05 || std::abs(x) > 6.1 || z > 8.4 || std::abs(rel.y) > 2.08 + .048 * std::abs(z))
            return;
        V facing = forward(heading);
        double a = facing.Dot(ahead), s = std::abs(facing.Dot(side));
        if (a < .77)
            return;
        // Project each hull along the player's driving direction. The
        // adjacent lane can still be occupied beside a long truck.
        double breadth = .5 * (a * size.x + s * size.z), length = .5 * (a * size.z + s * size.x);
        if (z - length > half.z * .33 || std::abs(x) - breadth > half.x + 2.45)
            return;
        double gap = -z - half.z - length;
        if (gap > 3.45) {
            // A closing vehicle matters before it reaches the blind area.
            double gain = velocity.Dot(ahead) - speed;
            if (gain < 1.6 || gap > 1.82 * gain)
                return;
            double future = x + velocity.Dot(side) * gap / gain;
            if (future * x < 0. || std::abs(future) - breadth > half.x + 2.45)
                return;
        }
        mask |= x < 0. ? 1 : 2;
    }
    static int sides(const Game& g) {
        if (g.velocity < -.3)
            return 0;
        Passing view(g);
        const auto& road = g.traffic;
        for (auto& a : road.fleet.rest) {
            V d = a.car.pos - view.p;
            if (d.GetSquaredLength() < 54. * 54. &&
                (a.coast.GetSquaredLength() > .1 || g.motion.signals.side()))
                view.test(a.car.pos, a.car.yaw, a.car.skin.size(), a.coast);
        }
        for (int i = flat(view.p, initial) < 580. ? 0 : Traffic::count; i < road.total() && view.mask != 3;
             ++i) {
            if (!road.available(i))
                continue;
            auto car = road.pose(i);
            if ((car.pos - view.p).GetSquaredLength() < 54. * 54.)
                view.test(car.pos, car.yaw, road.vehicle(i).skin.size(), forward(car.yaw) * road.speed(i));
        }
        return view.mask;
    }
};
} // namespace tide
