#include "ParkingSense.h"
#include "Landscape.h"
#include "RangeDeck.h"

namespace tide {
namespace {
using Sense = ParkingSense;
// The detector plane uses local metres, positive x to the right, positive
// z towards the nose. Every target shares the same small set of probes.
struct Heads {
    struct Beam {
        double x, z, dx, dz;
        int zone;
    };
    std::array<Beam, 64> beams;
    int count = 0, steps = 0, side = 0;
    std::array<V, 8> corner;
    Heads(double w, double d, double base, double bend) {
        auto add = [&](double x, double z, double dx, double dz, int zone) {
            beams[count++] = {x, z, dx, dz, zone};
        };
        for (int end : {-1, 1}) {
            for (int i = 0; i < 6; ++i)
                add(w * ((i + .5) / 3. - 1.), d * end, 0., end, (end > 0 ? Sense::Nose : Sense::Tail) + i / 2);
            int groups = d > 4. ? 4 : 2;
            for (int i = 0; i < 4 * groups; ++i)
                add(w * end, d * (1. - (i + .5) / (groups * 2)), end, 0.,
                    (end > 0 ? Sense::Right : Sense::Left) + i / groups);
            for (int sign : {-1, 1}) {
                int sector = (end > 0 ? Sense::LF : Sense::LR) + (sign > 0);
                for (double a : {.322, .785398163397, 1.249})
                    add(w * sign, d * end, sign * std::sin(a), end * std::cos(a), sector);
            }
        }
        // Reverse at the current wheel angle around the rear axle.
        // The outer front corner moves opposite to the steering input.
        if (std::abs(bend) > .016) {
            side = bend > 0. ? -1 : 1;
            for (int i = 1; i <= 8; ++i) {
                double angle = -.2 * i * bend;
                double s = std::sin(angle), c = std::cos(angle);
                double x = (1. - c) / bend + side * w * c + (base + d) * s;
                double z = s / bend - side * w * s + (base + d) * c - base;
                if (x * side > w + .02)
                    corner[steps++] = {x, 0., z};
            }
        }
    }
    void vehicle(Sense::Result& result, V rel, double angle, V box) const {
        // Analytic ray vs. oriented slab. Reject a parallel ray before
        // division. No per-frame BVH, raster pass or GPU readback.
        double c = std::cos(angle), s = std::sin(angle);
        double w = .5 * box.x, d = .5 * box.z;
        for (int i = 0; i < count; ++i) {
            auto& q = beams[i];
            double x = q.x - rel.x, z = q.z - rel.z;
            double near = 0., far = std::min(Sense::reach, result.gap[q.zone]);
            auto slab = [&](double p, double u, double bound) {
                if (std::abs(u) < 1.e-8)
                    return std::abs(p) <= bound;
                double a = (-bound - p) / u, b = (bound - p) / u;
                near = std::max(near, std::min(a, b));
                far = std::min(far, std::max(a, b));
                return near <= far;
            };
            if (slab(x * c - z * s, q.dx * c - q.dz * s, w) && slab(x * s + z * c, q.dx * s + q.dz * c, d))
                result.gap[q.zone] = near;
        }
        for (int i = 0; i < steps; ++i) {
            V p = corner[i] - rel;
            if (std::abs(p.x * c - p.z * s) < w + .084 && std::abs(p.x * s + p.z * c) < d + .084)
                result.swing = side;
        }
    }
};
} // namespace
ParkingSense::Result ParkingSense::scan(const Game& g, double w, double d, double bend) {
    V p = g.car.pos, r = right(g.car.yaw), f = forward(g.car.yaw);
    Heads probes(w, d, g.runningGear().halfBase, g.roadSkin().plant() ? 0. : bend);
    double pitch = std::tan(g.roadPitch), roll = std::tan(g.roadBank);
    // Only static collision probes are cached. Do not keep any references
    // to town pages, borrowed vehicles or the render lists.
    if (g.site() != site || width != w || depth != d || g.earth < clock || g.earth - clock >= .103 ||
        (p - origin).GetSquaredLength() > .074 * .074 || std::abs(wrap(yaw - g.car.yaw)) > .012 ||
        std::abs(slope - pitch) > .018 || std::abs(bank - roll) > .018 || std::abs(curve - bend) > .007 ||
        (fixed.swing && fixed.swing != probes.side)) {
        site = g.site();
        origin = p;
        clock = g.earth;
        yaw = g.car.yaw;
        width = w;
        depth = d;
        curve = bend;
        slope = pitch;
        bank = roll;
        fixed = {};
        bool range = !site && RangeDeck::near(p, 13.);
        auto solid = [&](double x, double z, double radius) {
            V q = p + r * x + f * z;
            q.y += .51 + z * pitch + x * roll;
            if (site)
                return highlandObstacle(site, q, radius);
            return (range && RangeDeck::blocks(q, radius, 104.)) || cityObstacle(q, radius, &g.traffic.fleet) ||
                   fieldObstacle(q, radius);
        };
        // Sweep contiguous short disks against the paged, static collision
        // shapes. Refine only an occupied interval. Render zero extra views.
        for (int i = 0; i < probes.count; ++i) {
            auto& q = probes.beams[i];
            auto& best = fixed.gap[q.zone];
            auto hit = [&](double v, double rad) { return solid(q.x + q.dx * v, q.z + q.dz * v, rad); };
            for (int j = 0; j < 5; ++j) {
                double begin = .54 * j;
                if (begin >= best)
                    break;
                if (!hit(begin + .27, .286))
                    continue;
                double lo = begin, span = .54;
                for (int pass = 0; pass < 3; ++pass) {
                    span *= .5;
                    if (!hit(lo + .5 * span, std::max(.068, .5 * span + .013)))
                        lo += span;
                }
                best = std::min(best, lo + .5 * span);
                break;
            }
        }
        for (int i = 0; i < probes.steps; ++i)
            if (solid(probes.corner[i].x, probes.corner[i].z, .136))
                fixed.swing = probes.side;
    }
    auto result = fixed;
    if (!site) {
        auto consider = [&](V pos, double a, V box) {
            V rel = pos - p;
            double x = rel.Dot(r), z = rel.Dot(f), margin = .5 * std::hypot(box.x, box.z) + reach;
            if (std::abs(x) > margin + w || std::abs(z) > margin + d)
                return;
            double level = rel.y - z * pitch - x * roll;
            if (level > .61 || level + box.y < .42)
                return;
            probes.vehicle(result, {x, 0., z}, wrap(a - g.car.yaw), box);
        };
        auto& flow = g.traffic;
        for (int i = flat(p, initial) < 599. ? 0 : Traffic::count; i < flow.total(); ++i) {
            if (!flow.available(i))
                continue;
            auto car = flow.pose(i);
            if ((p - car.pos).GetSquaredLength() > 14. * 14.)
                continue;
            consider(car.pos, car.yaw, flow.vehicle(i).skin.size());
        }
        for (const auto& parked : flow.fleet.rest)
            if ((p - parked.car.pos).GetSquaredLength() < 19. * 19.)
                consider(parked.car.pos, parked.car.yaw, parked.car.skin.size());
    }
    return result;
}
} // namespace tide
