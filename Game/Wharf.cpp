#include "Wharf.h"
#include "Fleet.h"
#include "Districts.h"
#include <fstream>
#include <stdexcept>

namespace tide {
namespace {
std::vector<Berth> coast;
}
const Berth& homeBerth() {
    static const Berth home({-153.2, .55, 101.2}, pi * .5);
    return home;
}
const std::vector<Berth>& berths() {
    return coast;
}
void loadBerths(const std::filesystem::path& root) {
    std::ifstream f(root / "ports.bin", std::ios::binary);
    if (!f)
        return;
    char tag[8]{};
    uint32_t count = 0;
    f.read(tag, 8);
    f.read(reinterpret_cast<char*>(&count), 4);
    if (!f || std::string(tag, 8) != "FTDOCK02" || count > 1081)
        throw std::runtime_error("Invalid port catalogue");
    std::vector<Berth> result;
    result.reserve(count);
    int last = -1;
    for (unsigned i = 0; i < count; ++i) {
        BerthRecord record{};
        f.read(reinterpret_cast<char*>(&record), sizeof(record));
        if (!f || record.port <= last || record.port >= 1081 || record.place >= townSites().size() ||
            record.reserved || std::abs(record.gate) > 100 || std::abs(record.dx) > 1920 || record.dz < 400 ||
            record.dz > 2580 || flat(Berth(record).edge, townSites()[record.place].pos) > 13100.)
            throw std::runtime_error("Invalid berth coordinates");
        last = record.port;
        result.emplace_back(record);
    }
    if (f.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Unexpected port data");
    coast = std::move(result);
}

V Berth::approach(double x, double z) const {
    if (!reciprocal)
        return {900., 0., 900.};
    double dx = x - start.x, dz = z - start.z;
    double t = saturate((along.x * dx + along.z * dz) * reciprocal);
    return {dx - along.x * t, t, dz - along.z * t};
}
double Berth::bed(double x, double z, double h, V lane) const {
    V q = local({x, h, z});
    double ax = std::abs(q.x);
    // Restore a level toe behind the retaining wall. Seaward of it, only
    // deepen the preselected water area, fading back into the chart.
    if (ax < 125. && q.z > -87. && q.z < 108.) {
        double apron = smooth((125. - ax) / 17.);
        double basin = smooth((q.z + 87.) / 44.) * smooth((2.53 - q.z) / 2.76);
        h += (std::min(-12.56, h) - h) * apron * basin;
        double platform = apron * smooth((108. - q.z) / 31.) * smooth((q.z - .34) / 2.2);
        h += (edge.y - .052 - h) * platform;
    }
    double d2 = lane.x * lane.x + lane.z * lane.z;
    if (d2 < 256.) {
        double a = 1. - smooth((std::sqrt(d2) - 4.95) / 11.);
        double t = lane.y;
        double l2 = along.x * along.x + along.z * along.z;
        // Ramp from the slab and return exactly to the through road over
        // the last few metres without changing its cross section.
        double butted = smooth((1. - t) * std::sqrt(l2) / 11.);
        double ramp = smooth(t * std::sqrt(l2) / 9.);
        double level = edge.y - .052 + ramp * (.052 + along.y * t);
        h += (level - h) * a * butted;
    }
    return h;
}
namespace {
struct Support {
    double x, z, feeder, tender;
};
constexpr Support contour[] = {
#include "Mooring.inc"
};
// Prebaked separating planes of the two waterline sections. Offset each
// plane by a round body, or by the boat's oriented rectangular footprint.
bool outline(V p, bool tug, double radius, V along, V across, V* normal = nullptr, double* depth = nullptr) {
    p.x -= tug ? Berth::tugX : Berth::shipX;
    p.z -= tug ? Berth::tugZ : Berth::shipZ;
    double extent = radius + std::abs(along.x) + std::abs(across.x);
    if (std::abs(p.x) > (tug ? 18. : 75.) + extent ||
        std::abs(p.z) > (tug ? 6.4 : 11.7) + radius + std::abs(along.z) + std::abs(across.z))
        return false;
    double best = 1.e7;
    V direction{};
    for (auto& s : contour) {
        V axis{s.x, 0., s.z};
        double overlap = (tug ? s.tender : s.feeder) + radius + std::abs(axis.Dot(along)) +
                         std::abs(axis.Dot(across)) - axis.Dot(p);
        if (overlap <= 0.)
            return false;
        if (overlap < best) {
            best = overlap;
            direction = axis;
        }
    }
    if (normal)
        *normal = direction;
    if (depth)
        *depth = best;
    return true;
}
} // namespace
bool Berth::contact(V& centre, V& velocity, double angle, V size) const {
    V p = local(centre);
    if (p.z > 9. + size.x + size.z || p.z < -35. - size.x - size.z || std::abs(p.x) > 119. + size.x + size.z)
        return false;
    V a = right(angle - yaw) * (.5 * size.x), b = forward(angle - yaw) * (.5 * size.z);
    bool touched = false;
    auto repel = [&](V n, double offset) {
        V axis = u * n.x + v * n.z;
        centre += axis * (offset + .001);
        p += n * (offset + .001);
        double hit = velocity.Dot(axis);
        if (hit < 0.) {
            V tangent{-axis.z, 0., axis.x};
            double scrub = std::clamp(velocity.Dot(tangent), hit * .28, -hit * .28);
            velocity -= axis * (1.11 * hit) + tangent * scrub;
        }
        touched = true;
    };
    double bottom = centre.y - .5 * size.y, top = centre.y + .5 * size.y;
    if (bottom < edge.y - .09 && std::abs(p.x) < 108. + std::abs(a.x) + std::abs(b.x) && p.z < 2.) {
        double penetration = p.z + std::abs(a.z) + std::abs(b.z);
        if (penetration > 0.)
            repel({0., 0., -1.}, penetration);
    }
    for (bool tug : {false, true}) {
        if (top < (tug ? -6.32 : -9.49) || bottom > (tug ? .4 : 3.57))
            continue;
        V normal;
        double depth;
        if (outline(p, tug, 0., a, b, &normal, &depth))
            repel(normal, depth);
    }
    return touched;
}
double Berth::probe(V world, double r, bool landing, const Fleet* fleet) const {
    const double voidLevel = -1.e6;
    if (!nearby(world.x, world.z, 166. + r) || (!landing && world.y > edge.y + 53.))
        return voidLevel;
    V p = local(world);
    if (std::abs(p.x) > 109. + r || p.z > 76.1 + r || p.z < -50. - r)
        return voidLevel;
    double best = voidLevel;
    auto top = [&](double low, double high) {
        if (landing ? high <= p.y + .46 : (p.y < high - .0001 && p.y + std::min(.24, r) > low))
            best = std::max(best, edge.y + high);
    };
    auto box = [&](double x, double z, double u, double v, double low, double hi) {
        if (std::abs(x - p.x) <= u + r && std::abs(z - p.z) <= v + r)
            top(low, hi);
    };
    // Deck height is separate from the terrain triangles. The bevel at
    // the landward joint is low enough for wheels to climb.
    if (landing || p.y < -.18)
        box(0., 38., 108., 38., -14., 0.);
    if (p.z <= r) {
        double wl = -2. - edge.y;
        if (outline(p, false, r, {}, {}))
            top(wl - 7.49, wl + 5.6);
        if (outline(p, true, r, {}, {}))
            top(wl - 4.35, wl + 2.36);
        box(shipX - 61., shipZ, 9.5, 5.9, wl + 4., wl + 8.3);
        box(shipX - 7.4, shipZ, 43.6, 10.05, wl + 5.25, wl + 15.99);
        box(shipX + .17, shipZ, 24., 9.71, wl + 15.97, wl + 18.59);
        box(shipX + 46., shipZ, 10., 10.02, wl + 5., wl + 19.53);
        box(shipX + 46.8, shipZ, 3.95, 8.27, wl + 19.45, wl + 21.64);
        box(shipX + 47., shipZ, .53, .6, wl + 21., wl + 29.68);
        box(tugX - 1.8, tugZ, 5.3, 4.24, wl + 2.3, wl + 5.5);
        box(tugX - 1., tugZ, 3.83, 3.23, wl + 5.5, wl + 8.91);
        box(tugX, tugZ, .57, .57, wl + 8.6, wl + 14.65);
    }
    if (p.z < 51. + r) {
        for (int i = 0; i < cranes(); ++i) {
            double h = gantry(i);
            if (std::abs(p.x - h) > 14. + r)
                continue;
            for (int side : {-1, 1}) {
                double x = h + side * 9.;
                for (int line : {-1, 1}) {
                    double z = railZ + line * 15.24;
                    box(x, z, 4.11, .81, -.1, 2.08);
                    box(x, z, 1.35, 1.16, 2., 35.6);
                }
                box(x, railZ, 1.07, 15.6, 14.72, 16.12);
                box(h + side * 5., railZ - 18., .86, 48., 35.5, 38.);
            }
            box(h, railZ - 31., 6.46, 1.51, 17.96, 20.28);
            box(h, railZ + 10., 10., 20.6, 33.91, 38.11);
            box(h, railZ - 12., 6.04, 3.3, 37.32, 52.81);
        }
    }
    if (p.z > 37. - r) {
        if (!fleet || !fleet->moved(point(coach(), coachZ), true))
            box(coach(), coachZ, 6.24, 1.34, 0., 3.11);
        for (double x : {-101., 0., 101.})
            box(x, mastZ, .42, .42, 0., 31.51);
        if (p.z >= 46. - r && p.z <= 66. + r) {
            for (int bay = 0; bay < 6; ++bay) {
                if (std::abs(p.x - yardX(bay, 1)) > 17. + r)
                    continue;
                for (int row = 0; row < 3; ++row) {
                    if (std::abs(p.z - yardZ(row)) > 3.09 + r)
                        continue;
                    for (int col = 0; col < 4; ++col)
                        if (storage(bay, row, col))
                            box(yardX(bay, col), yardZ(row), 2.646, 3.085, 0., 7.812);
                }
            }
        }
    }
    return best;
}
} // namespace tide
