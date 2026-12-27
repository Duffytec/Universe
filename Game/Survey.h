#pragma once
#include "Geography.h"

namespace tide {
// A compressed polar mapping mission. The instrument sweeps along
// parallels, with a fixed surface half-width outside the polar caps.
// Ten revolutions per sidereal day are a gameplay choice, not measured
// spins of the exoplanets. The atlas uses the same rotating body frame.
struct Mapper {
    static constexpr double turns = 10., halfWidth = 11.25 * pi / 180., altitude = 705.;
    static V track(double time) {
        double a = 2. * pi * time;
        return {sin(a) * sin(a * turns), -cos(a * turns), cos(a) * sin(a * turns)};
    }
    static double arc(double latitude) {
        double r = sin(halfWidth), c = cos(latitude);
        return c <= r ? pi : asin(r / c);
    }
    static double firstImage(Geo p) {
        double phase = p.lat / (2 * pi) + .25;
        double w = arc(p.lat) / (2 * pi);
        auto leg = [&](double u, double dx) {
            double d = dx - u / turns - p.lon / (2 * pi);
            d -= floor(d);
            double n = (d <= w || d >= 1. - w) ? 0. : ceil((d - w) * turns);
            return n < turns && n <= turns * (d + w) ? (n + u) / turns : 2.;
        };
        return std::min(leg(phase, .25), leg(1. - phase, .75));
    }
};
} // namespace tide
