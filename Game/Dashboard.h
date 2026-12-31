#pragma once
#include "World.h"

namespace tide {
// Insertion points measured on the highest resolution stock meshes,
// in chassis metres. The HUD uses the same fitted speed window as the
// renderer. Never suppress the HUD on a glance out the side window.
struct Dashboard {
    V centre, side, up, normal;
    double width, height, spacing, trim;
    bool round;
    static constexpr double ratio = 12.7;
    static V spindle(int kind) {
        // Best fit normal of the outer rim of each shipped steering mesh.
        static constexpr double slope[] = {.407, .268, .641, .531, .592, 1.412, 1.006, .651, .624};
        static_assert(std::size(slope) == Game::coachCount);
        return unit({0., slope[kind], 1.});
    }
    struct Display {
        V p;
        double width, height;
    };
    // The open sports car, crossover, sensor car and closed utility shells
    // have no interior mirror. This monitor is measured from the eye point.
    static Display monitor(const Game& g) {
        if (g.roadSkin().sealed()) {
            bool narrow = g.roadSkin().plant();
            return {{narrow ? .401 : .508, narrow || g.roadSkin().bus() ? .249 : .191, -.922}, .331, .091};
        }
        if (g.coach == 0)
            return {{.379, .14, -.694}, .242, .07};
        return {{.38, .149, -.711}, .269, .074};
    }
    static double backup(const Game& g) {
        if (g.cycling() || g.roadSkin().sealed() || g.coach < 2)
            return 0.;
        // The spoke crosses the line of sight during a bend. Fade a
        // compact speed readout in early and keep it through full lock.
        return smooth((std::abs(g.wheelAngle) * ratio - .352) / .369);
    }
    static Dashboard at(const Game& g) {
        const V forwardAxis = forward(g.car.yaw, g.roadPitch + g.motion.pitch);
        V axle = right(g.car.yaw);
        const double roll = g.roadBank + g.motion.roll;
        V x = axle * cos(roll) + axle.Cross(forwardAxis) * sin(roll);
        V y = x.Cross(forwardAxis);
        if (g.roadSkin().sealed()) {
            return {
                g.driverEye() - y * .279 + forwardAxis * .861, x, y, -forwardAxis, .447, .124, 0., 0., false};
        }
        struct Mount {
            V position;
            double incline, width, height, spacing, trim;
        };
        static const Mount fitting[] = {{{.005, .674, -1.158}, .381, .314, .079, 0., 0.},
                                        {{-.002, .907, -.812}, -.026, .247, .117, 0., 0.},
                                        {{-.414, .862, -.296}, .195, .143, .143, .142, .085},
                                        {{-.398, .964, -.454}, .168, .143, .143, .137, .085},
                                        {{-.410, 1.078, -.310}, .186, .144, .144, .141, .084},
                                        {{-.511, 1.364, -1.146}, .210, .141, .141, .132, .088},
                                        {{-.527, 1.387, -1.098}, .163, .141, .141, .127, .087},
                                        {{-.414, .884, -.136}, .200, .144, .144, .142, .087},
                                        {{-.414, .858, -.237}, .196, .145, .145, .141, .086}};
        static_assert(std::size(fitting) == Game::coachCount);
        auto& f = fitting[g.coach];
        V p = f.position;
        V centre = g.car.pos + V{0., g.motion.heave, 0.} + x * p.x + y * p.y - forwardAxis * p.z;
        V up = unit(y + forwardAxis * f.incline);
        V front = x.Cross(up);
        bool round = f.spacing != 0.;
        return {
            centre + front * (round ? .008 : .002), x, up, front, f.width, f.height, f.spacing, f.trim, round};
    }
    template <class Camera> bool readable(const Camera& v, double screen) const {
        if (v.exterior || v.z.Dot(normal) > -.51)
            return false;
        double left, high, right, low;
        V margin = side * (round ? .394 : .224) * width + up * (round ? .29 : .342) * height;
        if (!v.project(centre + margin, right, high) || !v.project(centre - margin, left, low))
            return false;
        double lines = screen * std::abs(high - low) * .5 * (round ? .55 : .754);
        return lines >= 14. && std::abs(left) < .90 && std::abs(right) < .90;
    }
};
} // namespace tide
