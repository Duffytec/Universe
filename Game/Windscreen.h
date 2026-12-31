#pragma once
#include "World.h"

namespace tide {
// A planar fit to each stock windscreen at the driver's eye. Coordinates
// are metres right, up and forward, so tilting the camera cannot rotate
// the wipers through the side windows. Door glass has a separate frame.
// 'drop' goes down to the scuttle. 'rise' and 'run' give rake and height.
struct Windscreen {
    double centre, halfWidth, drop, base, rise, run;
    static Windscreen fit(const Game& g) {
        auto skin = g.roadSkin();
        if (skin.sealed()) {
            bool plant = skin.plant(), bus = skin.bus(), upright = plant || bus;
            double centre = plant ? 0. : skin.size().x * .22;
            return {centre,
                    plant ? .626
                    : bus ? 1.233
                          : .928,
                    upright ? .53 : .381,
                    bus     ? 1.223
                    : plant ? 1.08
                            : 1.068,
                    bus     ? 1.169
                    : plant ? 1.11
                            : .779,
                    upright ? .092 : .317};
        }
        // Apex has a deep, low wraparound screen. The inspection vehicle
        // shares the hybrid trim. The last two vans have a near-vertical
        // seat to windscreen line even with quite different glass rakes.
        static constexpr Windscreen front[] = {
            {0., .768, .159, 1.138, .284, 1.292},   {.378, .724, .256, 1.244, .428, 1.073},
            {.4142, .787, .189, 1.239, .311, .532}, {.3985, .842, .288, .977, .409, .507},
            {.4101, .803, .247, 1.149, .385, .491}, {.5116, .923, .165, 1.316, .506, .583},
            {.5268, .921, .228, .912, .498, .243},  {.4142, .78, .178, 1.231, .345, .407},
            {.4142, .78, .229, 1.156, .378, .396}};
        static_assert(std::size(front) == Game::coachCount);
        return front[g.coach];
    }
    double slant() const { return std::hypot(rise, run); }
    bool single() const { return centre < .001; }
    // Short telescoping arms reach the driver's horizon on shallow
    // windscreens but shorten near park to stay inside the A-pillars.
    double parked() const { return std::min(slant() * .996, halfWidth * .968); }
    double extension() const {
        return std::min(slant() * .996 - parked(), halfWidth * (single() ? .224 : .218));
    }
    double reach(double cosine) const { return parked() + extension() * cosine * cosine; }
    double recess() const { return .038 * parked(); }
    double pivot(int k) const { return halfWidth * (single() ? 0. : k == 0 ? -.676 : .017); }
    double park() const { return 1.449; }
    double end() const { return single() ? -1.403 : -.317; }
    double angle(const Wipers& blades) const { return park() + (end() - park()) * blades.travel(); }
    struct Frame {
        V right, up, front;
        V local(V v) const { return {right.Dot(v), up.Dot(v), front.Dot(v)}; }
    };
    static Frame at(const Game& g) {
        V z = forward(g.car.yaw, g.roadPitch + g.motion.pitch), x = right(g.car.yaw);
        double roll = g.roadBank + g.motion.roll;
        x = x * cos(roll) + x.Cross(z) * sin(roll);
        return {x, x.Cross(z), z};
    }
};
} // namespace tide
