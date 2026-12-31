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
    V cabinBack = normal;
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
            // Keep the camera screen on the cabin side of the raked
            // pickup windscreen at the same angular size.
            if (!narrow && !g.roadSkin().bus())
                return {{.40132, .15089, -.72838}, .26149, .07189};
            return {{narrow ? .401 : .508, .249, -.922}, .331, .091};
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
    static Quaternion fork(const Game& g) { return Quaternion::axis(unit({0., 1., .323}) * (-g.wheelAngle)); }
    static V frontHub() { return {0., .352, -.56}; }
    static Dashboard at(const Game& g) {
        V forwardAxis = forward(g.car.yaw, g.roadPitch + g.motion.pitch * (g.cycling() ? .42 : 1.));
        V axle = right(g.car.yaw);
        const double roll = g.roadBank + g.motion.roll;
        V x = axle * cos(roll) + axle.Cross(forwardAxis) * sin(roll);
        V y = x.Cross(forwardAxis);
        if (g.cycling()) {
            auto q = fork(g);
            auto frame = [&](V p) { return x * p.x + y * p.y - forwardAxis * p.z; };
            V hub = frontHub();
            V c = g.car.pos + V{0., g.motion.heave, 0.} + frame(hub + q.turn(V(0., 1.165, -.302) - hub));
            V r = frame(q.turn({1., 0., 0.})), u = frame(q.turn(unit({0., 1., -.794})));
            return {c, r, u, r.Cross(u), .178, .058, 0., 0., false};
        }
        if (g.roadSkin().sealed()) {
            return {
                g.driverEye() - y * .279 + forwardAxis * .861, x, y, -forwardAxis, .447, .124, 0., 0., false};
        }
        struct Mount {
            V position;
            double incline, width, height, spacing, trim;
        };
        static const Mount fitting[] = {{{.005, .674, -1.158}, .381, .314, .079, 0., 0.},
                                        // Mount on the scuttle, below the camera stalk. The old centre
                                        // console is directly behind the driver's wrist under left lock.
                                        {{.077, 1.128, -.912}, .218, .26, .107, 0., 0.},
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
        const V driverBack = -forwardAxis;
        if (g.coach == 1) {
            V back = driverBack - x * .315;
            x = unit(y.Cross(back));
            forwardAxis = y.Cross(x);
        }
        V up = unit(y + forwardAxis * f.incline);
        V front = x.Cross(up);
        bool round = f.spacing != 0.;
        return {centre + front * (round ? .008 : .002),
                x,
                up,
                front,
                f.width,
                f.height,
                f.spacing,
                f.trim,
                round,
                driverBack};
    }
    template <class Camera> bool readable(const Camera& v, double screen) const {
        if (v.exterior || v.z.Dot(normal) > -.51 || v.z.Dot(cabinBack) > -.51)
            return false;
        // Measure both vertical edges in screen pixels. Measuring the
        // diagonal gives different answers when rolling left versus right.
        const V dx = side * ((round ? .394 : .224) * width), dy = up * ((round ? .29 : .342) * height);
        for (V edge : {centre + dx, centre - dx}) {
            double x0, x1, y0, y1;
            if (!v.project(edge + dy, x0, y0) || !v.project(edge - dy, x1, y1) ||
                std::max(std::abs(x0), std::abs(x1)) > .90)
                return false;
            double lines = screen * .5 * hypot((x1 - x0) * v.sx / v.sy, y1 - y0);
            if (lines * (round ? .55 : .754) < 14.)
                return false;
        }
        return true;
    }
};
} // namespace tide
