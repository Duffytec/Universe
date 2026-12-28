#pragma once
#include "Basis.h"

namespace tide {
struct PatrolJoint {
    V pivot;
    double pitch = 0.;
    V turn(V p) const {
        double c = std::cos(pitch), s = std::sin(pitch);
        return {p.x, p.y * c - p.z * s, p.z * c + p.y * s};
    }
};
struct PatrolBody {
    V centre;
    struct Side {
        PatrolJoint thigh, shin, foot, arm, hand;
    };
    std::array<Side, 2> sides;
};
// Inverse kinematics for a visual gait, not a balance controller.
PatrolBody servicePose(double travel, double activity);
struct Patrol {
    struct Unit {
        V origin, direction;
        double length = 0., along = 0., stride = 0., pace = 0., limit = 0., turn = 0., wait = 0.;
        int sign = 1;
        V position() const { return origin + direction * along; }
        double yaw() const { return azimuth(direction * sign) + pi * smooth(turn); }
    };
    static constexpr int capacity = 14;
    std::array<Unit, capacity> units{};
    int count = 0;
    V centre{1.e8, 0., 1.e8};
    void update(double dt, double epoch, V anchor, V person, V car);
    bool blocks(V next, V before, double radius) const;

  private:
    void populate(double epoch, V eye, V person, V car);
};
} // namespace tide
