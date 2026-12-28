#include "Palette.h"
#include "Districts.h"

namespace tide {
void Hud::roadChart(V origin, double span, double cx, double cy, double pane) {
    if (span > 17800.)
        return;
    const double pixel = height / span, margin = span * .29;
    const double visible = std::hypot(std::max(cx, pane - cx), std::max(cy, height - cy)) / pixel;
    const double range = std::min(21900., std::max(570., visible + margin));
    if (streets.range < visible + 28. || streets.range > range * 1.76 ||
        flat(streets.centre, origin) > std::max(39., streets.range - visible - 7.)) {
        streets.centre = origin;
        streets.range = range;
        streets.areas = nearbyTowns(origin, range + 10.);
        streets.roads = regionalRoads(origin, range + 20.);
    }
    auto project = [&](V p) { return V(cx + (p.x - origin.x) * pixel, cy + (p.z - origin.z) * pixel, 0.); };
    const double opacity = 1. - smooth((span - 12400.) / 5400.);
    auto tint = [=](Color c, double alpha) {
        c.a = float(opacity * alpha);
        return c;
    };
    auto stroke = [&](V from, V to, double thick, Color color) {
        V a = project(from), b = project(to);
        if (std::min(a.x, b.x) > pane || std::max(a.x, b.x) < 0 || std::min(a.y, b.y) > height - 57. ||
            std::max(a.y, b.y) < 67.)
            return;
        double lo = 0., hi = 1.;
        auto clip = [&](double p, double q) {
            if (std::abs(p) < .000001)
                return q >= 0.;
            double t = q / p;
            if (p < 0.)
                lo = std::max(lo, t);
            else
                hi = std::min(hi, t);
            return hi > lo;
        };
        double m = thick * .5;
        if (!clip(a.x - b.x, a.x - m) || !clip(b.x - a.x, pane - m - a.x) || !clip(a.y - b.y, a.y - 63. - m) ||
            !clip(b.y - a.y, height - 57. - m - a.y))
            return;
        V p = mix(a, b, lo), q = mix(a, b, hi);
        line(p.x, p.y, q.x, q.y, thick, color);
    };
    // Metres and heading match the ground sampler. Houses disappear before
    // minor streets, then only the regional routes remain.
    if (span < 3300.) {
        for (const auto& town : streets.areas) {
            V off = town.local(origin);
            if (std::abs(off.x) > town.halfX() + visible || std::abs(off.z) > town.halfZ() + visible)
                continue;
            for (int j = -town.nz; j < town.nz; ++j)
                for (int i = -town.nx; i < town.nx; ++i) {
                    if (!town.occupied(i, j))
                        continue;
                    double x = town.xStreet(i), z = town.zStreet(j);
                    double w = town.xStreet(i + 1) - x, d = town.zStreet(j + 1) - z;
                    V block = town.point(x + w * .5, z + d * .5);
                    if (flat(block, origin) > visible + 88.)
                        continue;
                    if (span < 1830.) {
                        auto parcels = blockPlan(town, i, j);
                        double fade = 1. - smooth((span - 1030.) / 800.);
                        for (int k = 0; k < parcels.count; ++k) {
                            auto& lot = parcels.lots[k];
                            if (!lot.floors)
                                continue;
                            auto roof = tint(lot.use == Use::Works ? Color{.65f, .481f, .352f, 1.f}
                                                                   : Color{.387f, .551f, .595f, 1.f},
                                             fade * (.476 + .31 * std::min(1., lot.size.y / 65.)));
                            V run = town.u * (lot.size.x * .5);
                            stroke(lot.base - run, lot.base + run, lot.size.z * pixel, roof);
                        }
                    }
                    auto street = [&](V a, V b, double half) {
                        auto color =
                            tint(Color{.692f, .847f, .826f, 1.f}, .62 * (1. - smooth((span - 1960.) / 1340.)));
                        stroke(a, b, std::max(.81, half * 2. * pixel), color);
                    };
                    if (i)
                        street(town.point(x, z), town.point(x, z + d), 3.58);
                    if (j)
                        street(town.point(x, z), town.point(x + w, z), 3.51);
                    if (i != -1 && !town.occupied(i + 1, j))
                        street(town.point(x + w, z), town.point(x + w, z + d), 3.58);
                    if (j != -1 && !town.occupied(i, j + 1))
                        street(town.point(x, z + d), town.point(x + w, z + d), 3.51);
                }
        }
    }
    for (auto& town : streets.areas) {
        if (flat(town.p, origin) < visible + 970.) {
            const auto main = tint(Color{.821f, .795f, .588f, 1.f}, .88);
            stroke(town.point(-town.halfX(), 0.), town.point(town.halfX(), 0.), std::max(1.15, 9.68 * pixel),
                   main);
            stroke(town.point(0., -town.halfZ()), town.point(0., town.halfZ()), std::max(1.15, 10.12 * pixel),
                   main);
        }
    }
    for (auto& lane : streets.roads) {
        auto color = tint(Color{.993f, .756f, .431f, 1.f}, lane.width > 5.4 ? .92 : .748);
        V tail = unit(lane.b - lane.a) * std::min(1., .5 / pixel);
        stroke(lane.a - tail, lane.b + tail, std::max(lane.width > 5.4 ? 1.84 : 1.23, lane.width * 2. * pixel),
               color);
    }
    if (span < 585.)
        return;
    for (auto& town : streets.areas) {
        V p = project(town.p);
        if (p.x < 62. || p.y < 102. || p.x > pane - 62. || p.y > height - 79.)
            continue;
        auto s = townLabel(town);
        if (s.empty() && span < 1850.)
            continue;
        dot(p.x, p.y, 4.9, palette::panel);
        dot(p.x, p.y, 3.06, tint(palette::amber, .9));
        if (s.empty() || s.size() > 26)
            continue;
        auto w = measure(s, 14.);
        tile(p.x - w * .5 - 6., p.y - 34., w + 12., 22., tint(palette::panel, .84));
        text(s, p.x, p.y - 23., 14., tint(palette::white, .95), .5);
    }
}
} // namespace tide
