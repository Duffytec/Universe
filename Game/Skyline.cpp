#include "Landscape.h"
#include "Workshop.h"
#include <vector>
#include <array>
#include <cstdint>

#include "Wharf.h"
namespace tide {
namespace {
// A city column contains a few simple convex solids. The grid is built once
// and shared by the follow camera, vehicles, assembly and landing probes.
// A four-metre halo lets tiny probes query one cell without any dedup pass.
struct Solid {
    float x, z, halfX, halfZ, bottom, top;
    bool circle;
    bool covers(V p, double r) const {
        double dx = std::abs(p.x - x), dz = std::abs(p.z - z);
        if (dx > halfX + r || dz > halfZ + r)
            return false;
        if (circle)
            return dx * dx + dz * dz <= (halfX + r) * (halfX + r);
        dx = std::max(0., dx - halfX);
        dz = std::max(0., dz - halfZ);
        return dx * dx + dz * dz <= r * r;
    }
};
struct Skyline {
    static constexpr int columns = 28, rows = 20;
    static constexpr double halo = 4.;
    std::vector<Solid> solids;
    std::array<std::vector<uint16_t>, columns * rows> bins;
    static int col(double x) { return int(floor(x / 32.)) + columns / 2; }
    static int row(double z) { return int(floor(z / 32.)) + rows / 2; }
    void add(double x, double z, double a, double b, double top, double bottom = -9., bool round = false) {
        uint16_t id = uint16_t(solids.size());
        solids.push_back({float(x), float(z), float(a), float(b), float(bottom), float(top), round});
        for (int j = std::max(0, row(z - b - halo)); j <= std::min(rows - 1, row(z + b + halo)); ++j)
            for (int i = std::max(0, col(x - a - halo)); i <= std::min(columns - 1, col(x + a + halo)); ++i)
                bins[j * columns + i].push_back(id);
    }
    void tower(CityLot lot, bool podium, bool lobby) {
        auto s = lot.size, c = lot.centre;
        for (int i = 0; i < floorTiers(s.y); ++i) {
            V size = tierSize(s, i);
            double top = c.y + (i + 1) * size.y;
            add(c.x, c.z, size.x * .5, size.z * .5, top, c.y + i * size.y);
            add(c.x, c.z, size.x * .5 + .30, size.z * .5 + .30, top + .055, top - .895);
        }
        double roof = c.y + s.y;
        add(c.x, c.z, s.x * .22, s.z * .27, roof + 1.8, roof - .2);
        if (s.y > 70.)
            add(c.x, c.z, .327, .327, roof + 13.325, roof, true);
        if (lobby) {
            add(c.x, c.z, s.x * .5 + .225, s.z * .5 + .225, c.y + 3.35);
            add(c.x, c.z, s.x * .5 + 1., s.z * .5 + 1., c.y + 3.705, c.y + 3.395);
        }
        if (podium)
            for (int side : {-1, 1}) {
                add(c.x + side * (s.x * .5 + .878), c.z, .755, 2.735, c.y + 3.159, c.y + 3.061);
                add(c.x, c.z + side * s.z * .31, s.x * .26, .345, roof + .46, roof);
                add(c.x + side * s.x * .268, c.z, .565, s.z * .225, roof + .957, roof);
            }
    }
    void spire(CityLot lot) {
        auto c = lot.centre;
        double r = lot.size.x, h = lot.size.y, y = c.y;
        for (int i = 0; i < 18; i++) {
            double start = y + i * h / 18., rad = r * (1. - .019 * i);
            add(c.x, c.z, rad, rad, start + h / 18., start, true);
            double ring = rad + (i % 5 == 4 ? 2. : 1.);
            add(c.x, c.z, ring, ring, start + (i % 5 == 4 ? 1.18 : .39), start, true);
        }
        add(c.x, c.z, r * .36, r * .36, y + h + 6., y + h, true);
        add(c.x, c.z, .30, .30, y + h + 26., y + h, true);
        add(c.x, c.z, .56, .56, y + h + 26., y + h + 25., true);
    }
    Skyline() {
        for (int k = 0; k < 12; k++) {
            CityLot t = harbourLot(k);
            if (k == 5 || k == 8)
                add(t.centre.x, t.centre.z, t.size.x * .5, t.size.z * .5, t.size.y);
            else
                tower(t, true, true);
        }
        for (int j = 0; j < 4; j++)
            for (int i = -12; i <= 10; i++) {
                CityLot t = backLot(i, j);
                if (!t.size.x)
                    continue;
                if (isSpire(i, j))
                    spire(t);
                else
                    tower(t, false, j < 2);
            }
        for (int i = 0; i < 44; ++i)
            for (int side : {-1, 1})
                if (auto lot = bankLot(i, side); lot.size.x)
                    tower(lot, false, false);
        for (int j = 0; j < 20; j++) {
            double x = -162. + j * 11.;
            if (std::abs(x - 14.) < 10.)
                continue;
            add(x, -133., 5.4, 3.75, 3.62);
            add(x, -133., 5.7, 4.75, 3.88, 3.54);
        }
        // Permanent racks outlive any equipment the player recycles.
        const auto& panel = nodes[1];
        add(panel.pos.x, panel.pos.z - 1.23, .573, 4.741, panel.base);
        for (int i : {-2, -1, 1})
            add(panel.pos.x, panel.pos.z + i * 2.46, .568, 1.053, panel.base + panel.size.y, panel.base);
        add(nodes[0].pos.x, nodes[0].pos.z, 1.16, .625, nodes[0].base);
        add(5.24, -20.48, .293, .394, 1.617);
        for (int j : {3, 4, 6}) {
            auto& n = nodes[j];
            bool side = j != 3;
            add(n.pos.x, n.pos.z, (side ? n.size.z : n.size.x) * .46, (side ? n.size.x : n.size.z) * .46,
                n.base);
        }
        for (int i = 0; i < 22; i++) {
            double z = i * 8.6 - 101.;
            add(7.12, z, .84, 1.72, .48);
            add(7.1, z, .169, .169, 5.8, 0., true);
            if (z >= -91. && z <= 71.)
                add(21.7, z, .167, .167, 5.5, 0., true);
            if (i % 2 == 0) {
                add(8., z + 3.9, .143, .143, 5.9, 0., true);
                add(8., z + 3.9, .19, .19, .66, 0., true);
                add(9.28, z + 3.9, 1.39, .112, 6.52, 5.86);
            }
        }
    }
    template <class Hit> bool test(V p, double r, Hit hit) const {
        auto check = [&](const Solid& solid) { return solid.covers(p, r) && hit(solid); };
        if (r > halo) {
            for (auto& s : solids)
                if (check(s))
                    return true;
        } else {
            int x = col(p.x), z = row(p.z);
            if (x < 0 || x >= columns || z < 0 || z >= rows)
                return false;
            for (auto i : bins[z * columns + x])
                if (check(solids[i]))
                    return true;
        }
        return false;
    }
};
const Skyline& skyline() {
    static const Skyline data;
    return data;
}
bool inCity(V p, double r) {
    return std::abs(p.x) < 412. + r && std::abs(p.z) < 301. + r && p.y < 260.;
}
} // namespace
bool cityObstacle(V p, double radius) {
    if (!inCity(p, radius))
        return districtObstacle(p, radius);
    if (homeBerth().probe(p, radius, false) > -1.e5)
        return true;
    return skyline().test(p, radius, [&](const Solid& s) {
        return s.top > .15 && p.y < s.top && p.y + std::min(radius, .24) > s.bottom;
    });
}
// A service bay sits flush on each stepped roof. Resolve its lot by
// lattice coordinate without projecting or searching every roof.
int roofCharger(V p, V& centre) {
    if (p.x < 24. || p.x > 104. || p.z < -88. || p.z > 63. || p.y < 14. || p.y > 84.)
        return -1;
    int id = int(std::lround((p.x - 35.) / 29.)) + 3 * int(std::lround((p.z + 77.) / 43.));
    if (id == 5 || id == 8)
        return -1;
    auto site = harbourLot(id);
    V spot = site.centre + V(0., site.size.y + 1.8, 0.);
    if (p.y < spot.y - .25 || p.y > spot.y + 19. || flat(p, spot) > 10.6)
        return -1;
    centre = spot;
    return id;
}
double citySupport(V p) {
    double h = -1.e6;
    if (!inCity(p, 0.))
        return districtSupport(p);
    h = homeBerth().probe(p, 0., true);
    skyline().test(p, 0., [&](const Solid& s) {
        if (s.top <= p.y + .46)
            h = std::max(h, double(s.top));
        return false;
    });
    return h;
}
} // namespace tide
