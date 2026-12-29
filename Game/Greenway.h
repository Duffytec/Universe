#pragma once
#include "Quarters.h"

namespace tide {
// A planted footpath on the common edge of two 96 m lots. Both halves
// resolve to the same owner, even when the player's query crosses the line.
// The layout is regenerated from the block seed. No persistent prop list.
struct Greenway {
    V centre, tangent, across;
    unsigned seed;
    uint8_t climate;
    bool freight;
    double bend;
    static constexpr double halfWidth = 1.181, limit = 4.44;
    static constexpr int count = 9;

    Greenway(const CityPage& page, int i, int face) {
        bool vertical = face < 2;
        if (!(face & 1))
            i -= vertical ? 1 : CityPage::columns;
        const auto& b = *page.at(i);
        tangent = vertical ? V(0., 0., 1.) : V(1., 0., 0.);
        across = vertical ? V(1., 0., 0.) : V(0., 0., 1.);
        centre = page.origin(i) + across * 48.;
        seed = b.seed ^ (vertical ? 0xa511e9b3u : 0xb6f5a1cdu);
        climate = b.climate;
        freight = b.layout == 0;
        bend = (freight ? .217 : 1.365) * ((seed & 2u) ? 1. : -1.);
    }
    double offset(double t) const {
        double x = t / 46.;
        double curve = std::max(0., 1. - x * x);
        return bend * curve * curve * ((seed & 64u) ? 3.06 * x : 1.);
    }
    V path(double t) const { return centre + tangent * t + across * offset(t); }
    bool paved(V p, double margin = 0.) const {
        V d = p - centre;
        double t = d.Dot(tangent);
        return std::abs(t) <= 46. + margin && std::abs(d.Dot(across) - offset(t)) <= halfWidth + margin;
    }
    double benchSide() const { return seed & 1 ? 1. : -1.; }
    V bench() const {
        double t = (seed & 8u) ? 12.9 : -12.9;
        return path(t) + across * (benchSide() * 1.892);
    }
    V tree(int i, double& h, int& species, double& tone, double& turn) const {
        Random rng{seed + unsigned(i) * 0x9e3779b9u};
        double t = (i - 4) * 8.81 + rng.range(-1.58, 1.58);
        double side = (rng.next() < .5 ? -1. : 1.);
        double d = side * rng.range(2.88, 3.28);
        V p = centre + tangent * t + across * std::clamp(offset(t) + d, -limit, limit);
        h = rng.range(5.83, 11.95);
        if (climate == Quarter::Humid)
            h *= 1.16;
        if (climate == Quarter::Dry || freight)
            h *= .757;
        species = climate == Quarter::Cold && rng.next() > .54 ? 0 : 1;
        tone = rng.next();
        turn = rng.range(0., 2. * pi);
        if ((freight || climate == Quarter::Dry) && (i & 1))
            h = 0.;
        return p;
    }
    static double trunk(double height) { return .083 + .0136 * height; }
    // Construct only if close to a shared edge. Sign bit identifies its
    // half and the distance check works on either side of the centreline.
    static int face(V local, bool z) { return (z ? 2 : 0) + ((z ? local.z : local.x) > 0.); }
    static bool touches(const Quarter& b, V local, bool z, double extra) {
        return std::abs(z ? local.z : local.x) >= 48. - limit - extra && (b.courts & (1u << face(local, z)));
    }
};
} // namespace tide
