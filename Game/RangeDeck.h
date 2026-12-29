#pragma once
#include "Ascent.h"

namespace tide {
// Shared extents for chart pick, shuttle stop, deck contact and scene.
// The landing and launch pontoons are separated by a narrow gangway.
struct RangeDeck {
    static constexpr double top = 1.155, halfX = 18.5, halfZ = 18.;
    static constexpr double apronX = 47., apronZ = 6., bridgeZ = 8.5;
    static constexpr double rampX = 41., rampRun = 14., rampRise = 4.4;
    // Straight safety rails, leaving the service bridge and sea ramp open.
    struct Rail {
        double x, z, dx, dz;
    };
    static constexpr Rail rails[]{{28.79, -11.65, 0., 17.95}, {28.79, 10.7, 0., 12.95},
                                  {65.21, -11.65, 0., 35.3},  {28.79, -11.65, 36.42, 0.},
                                  {28.79, 23.65, 10.01, 0.},  {43.2, 23.65, 22.01, 0.}};
    static int near(V p, double pad = 0.) {
        // All five sites are well outside the hand-built starting coast.
        // Discard this part of the projection before touching port data.
        if (std::abs(p.x) < 120000. && std::abs(p.z) < 120000.)
            return 0;
        for (int k = 1; k <= spaceports; k++) {
            const auto& origin = spaceport(k).deck;
            if (std::abs(p.x - origin.x - apronX * .5) < 47. + pad &&
                std::abs(p.z - origin.z - 10.) < 29. + pad)
                return k;
        }
        return 0;
    }
    static int target(Geo point) {
        V p = groundPoint(point);
        int id = near(p, 100.);
        return id && flat(p, spaceport(id).deck) < 102. ? id : 0;
    }
    static V cradle(int id) {
        auto p = spaceport(id).deck;
        return {p.x + apronX, top, p.z + apronZ};
    }
    static double surface(V p, double fallback) {
        int index = near(p);
        if (!index)
            return fallback;
        p -= spaceport(index).deck;
        if ((std::abs(p.x) < 12.75 && std::abs(p.z) < 17.25) ||
            (std::abs(p.x - apronX) < halfX && std::abs(p.z - apronZ) < halfZ) ||
            (p.x >= 12.7 && p.x <= apronX - halfX + .01 && std::abs(p.z - bridgeZ) < 2.2))
            return top;
        double d = p.z - (apronZ + halfZ);
        if (d >= 0. && d <= rampRun && std::abs(p.x - rampX) < 2.2)
            return top - d * (rampRise / rampRun);
        return fallback;
    }
    static bool blocks(V location, double radius, double tower) {
        int index = near(location, radius);
        if (!index)
            return false;
        V d = location - spaceport(index).deck;
        auto box = [&](double x, double z, double w, double l, double h) {
            return location.y < h + radius && std::abs(d.x - x) < w + radius && std::abs(d.z - z) < l + radius;
        };
        if (box(-.65, -10.65, 5.85, 6.11, tower) || box(0., 0., 6.32, 3.77, 4.18) ||
            box(60., -4., 3.52, 6.48, 7.45) || box(33., -4., 2.94, 6.33, 6.7))
            return true;
        if (box(20.63, bridgeZ - 2.2, 7.97, .079, 2.23) || box(20.63, bridgeZ + 2.2, 7.97, .079, 2.23))
            return true;
        if (location.y < 2.28 + radius) {
            for (const auto& r : rails)
                if (box(r.x + .5 * r.dx, r.z + .5 * r.dz, .066 + .5 * r.dx, .066 + .5 * r.dz, 2.28))
                    return true;
            if (box(-12.47, 0., .05, 13.21, 2.25) || box(12.47, -3.33, .05, 9.95, 2.25) ||
                box(12.47, 12.1, .05, 1.12, 2.25))
                return true;
            double u = d.z - (apronZ + halfZ);
            if (u > -.15 && u < rampRun && std::abs(std::abs(d.x - rampX) - 2.09) < radius + .057 &&
                location.y < top + 1.096 - u * rampRise / rampRun + radius)
                return true;
        }
        if (box(61., -8., .42, .42, 16.29) || box(59., -1.8, 1.26, 1.26, 10.16))
            return true;
        return box(-11.4, 12.5, .52, .52, 12.6) || box(11.4, 12.5, .52, .52, 12.6);
    }
};
} // namespace tide
