#pragma once
#include "Dashboard.h"

namespace tide {
// Local metres in the same pitched and banked chassis as the wheel. Power
// steering can turn the rim several times. The wrists follow a small steering
// correction exactly, then let the rim slide instead of winding up the arms.
struct Steering {
    int rim;
    V hub, normal;
    double turn;
    static double lift(int kind) { return kind == 2 ? .034 : kind == 7 ? .022 : 0.; }
    static Steering road(int kind, V centre, double steer) {
        centre.y += lift(kind);
        return {kind, centre, Dashboard::spindle(kind), -steer * Dashboard::ratio};
    }
    static Steering utility(const MotorSkin& skin, double steer) {
        const bool tall = skin.plant() || skin.bus();
        int k = skin.plant() ? 5 : skin.bus() ? 6 : 4;
        return {k,
                {0., tall ? -.43 : -.437, tall ? -.477 : -.454},
                Dashboard::spindle(k),
                -steer * Dashboard::ratio};
    }
    // The sports rim has a flat crown and foot. All others are close
    // ellipses. Radii are measured to the middle of the grip in metres.
    double radius(double a) const {
        static constexpr double width[] = {.132, .163, .208, .210, .204, .219, .213, .207, .208};
        static constexpr double height[] = {.115, .163, .179, .199, .183, .235, .203, .196, .193};
        static_assert(std::size(width) == Game::coachCount && std::size(height) == Game::coachCount);
        if (rim == 0) {
            static constexpr double samples[] = {.132, .130, .131, .113, .117, .134, .132, .130,
                                                 .130, .135, .133, .108, .111, .145, .144, .136};
            double phase = a * (8. / pi);
            int i = int(floor(phase));
            double u = phase - i;
            return samples[i & 15] * (1. - u) + samples[(i + 1) & 15] * u;
        }
        double x = cos(a) / width[rim], y = sin(a) / height[rim];
        return 1. / sqrt(x * x + y * y);
    }
    struct Grip {
        V palm, side, along, back;
        double release;
        V wrist(int s) const { return palm + side * (s * .026) - along * .048 + back * .072; }
    };
    Grip hold(int s) const {
        V x{1., 0., 0.}, y = normal.Cross(x);
        double d = turn * s, k = std::abs(d);
        double deflect = std::min(k, .36);
        if (k > .36) {
            double span = d > 0. ? .345 : .436;
            deflect += span * tanh((k - .36) / span);
        }
        double tilt = .147 + std::copysign(deflect, d);
        V axis = x * cos(tilt) + y * (s * sin(tilt));
        V along = normal.Cross(axis);
        double phase = (s < 0 ? pi : 0.) + s * tilt - turn;
        double release = smooth((k - .42) / 1.18);
        return {hub + axis * (s * radius(phase)) + normal * (.004 * release), axis, along, normal, release};
    }
    // Select the lower/outside solution of a two-link arm. Move the
    // shoulder slightly forward for a long reach. The glove never detaches.
    static V elbow(V eye, V wrist, int s) {
        V shoulder = eye + V(s * .194, -.194, .081), reach = wrist - shoulder;
        const V line = unit(reach);
        double d = std::clamp(length(reach), .087, .621);
        V pole{.235 * s, -.513, .062};
        V out = unit(pole - line * line.Dot(pole));
        constexpr double upper = .334, forearm = .292;
        double a = (d * d + forearm * forearm - upper * upper) / (2. * d);
        return wrist - line * a + out * sqrt(std::max(.0, forearm * forearm - a * a));
    }
};
} // namespace tide
