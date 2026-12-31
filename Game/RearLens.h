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
} // namespace tide
