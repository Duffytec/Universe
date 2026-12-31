#include "Landscape.h"
#include "RoofDock.h"
#include "Workshop.h"
#include "Viaduct.h"
#include "Promenade.h"
#include <vector>
#include <array>
#include <cstdint>

#include "Wharf.h"
#include "Fleet.h"
namespace tide {
namespace {
// A city column contains a few simple convex solids. The grid is built once
// and shared by the follow camera, vehicles, assembly and landing probes.
// A four-metre halo lets tiny probes query one cell without any dedup pass.
struct Solid {
    float x, z, halfX, halfZ, bottom, top;
    bool circle;
    bool cycle = false;
    bool vacant(const Fleet* fleet) const { return cycle && fleet && fleet->cycled({x, bottom, z}); }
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
    void tower(const CityLot& lot) {
        const auto& c = lot.centre;
        const auto& s = lot.size;
        Waterfront profile(lot);
        auto solid = [&](const Mass& box) {
            if (box.size.x > 0.)
                add(c.x + box.base.x, c.z + box.base.z, box.size.x * .5, box.size.z * .5, c.y + box.roof(),
                    c.y + box.base.y);
        };
        bool imported = lot.side == CityLot::Workshop || lot.side == CityLot::Highrise;
        for (int i = 0; i < profile.count; ++i) {
            const auto& part = profile.parts[i];
            solid(part);
            if (imported)
                continue;
            double top = c.y + part.roof() + Waterfront::coping;
            add(c.x + part.base.x, c.z + part.base.z, part.size.x * .5 + Waterfront::border,
                part.size.z * .5 + Waterfront::border, top, top - Waterfront::band);
        }
        solid(profile.lift);
        solid(profile.plant);
        double roof = c.y + s.y;
        if (profile.antenna > 0.) {
            add(c.x, c.z, .289, .289, roof + profile.antenna, roof, true);
            add(c.x, c.z, .433, .433, roof + profile.antenna, roof + profile.antenna - .698, true);
        }
        if (profile.lobby) {
            add(c.x, c.z, s.x * .5 + .225, s.z * .5 + .225, c.y + 3.35);
            add(c.x, c.z, s.x * .5 + 1., s.z * .5 + 1., c.y + 3.705, c.y + 3.395);
        }
        if (profile.landing)
            for (int side : {-1, 1}) {
                add(c.x + side * (s.x * .5 + .878), c.z, .755, 2.735, c.y + 3.159, c.y + 3.061);
                add(c.x, c.z + side * s.z * .31, s.x * .26, .345, roof + .46, roof);
                add(c.x + side * s.x * .268, c.z, .565, s.z * .225, roof + .957, roof);
            }
    }
    Skyline() {
        for (int k = 0; k < 12; k++)
            tower(harbourLot(k));
        for (int j = 0; j < 4; j++)
            for (int i = -12; i <= 10; i++)
                if (auto lot = backLot(i, j); lot.size.x)
                    tower(lot);
        for (int i = 0; i < 44; ++i)
            for (int side : {-1, 1})
                if (auto lot = bankLot(i, side); lot.size.x)
                    tower(lot);
        Esplanade::visit([&](const Esplanade::Part& item) {
            V size = item.span(), p = item.base;
            add(p.x, p.z, size.x * .5, size.z * .5, p.y + size.y, p.y,
                item.kind == Esplanade::Tree || item.kind == Esplanade::Lantern);
            solids.back().cycle = item.kind == Esplanade::Cycle;
            if (item.kind == Esplanade::Lantern) {
                // The short outreach points over the walk, clear of traffic.
                V lamp = p + forward(item.yaw) * .629;
                bool side = item.yaw != 0.;
                add(lamp.x, lamp.z, side ? .721 : .185, side ? .185 : .721, lamp.y + 6.07, lamp.y + 5.764);
            }
        });
        // The metro runs on a slab. Keep the navigable space below it
        // distinct from its upper walking surface and the moving cars.
        add(-97., -81., 102.5, 3., 8.68, 7.32);
        add(-97., -81., 102.5, 1.34, 8.791, 8.674);
        for (int s : {-1, 1})
            add(-97., -81. + s * 2.9, 102.5, .126, 9.71, 8.62);
        for (double x : {-198., 4.}) {
            add(x, -81., .894, 1.353, 6.478, -.817);
            add(x, -81., 1.339, 2.947, 7.32, 6.323);
            add(x, -81., .337, 1.226, 9.881, 8.68);
        }
        for (double x : {-53., -142.}) {
            add(x, -81., 1.37, 5.35, .389, -9.);
            for (int side : {-1, 1})
                for (int j = 0; j < 9; ++j) {
                    double h = (54. - .389) / 9.;
                    double a = .389 + j * h;
                    double z = 3.64 - 1.77 * (a + .5 * h + 5.) / 59.;
                    add(x, -81. + side * z, 1.021, 1.117, a + h, a);
                }
            add(x, -81., 1.15, 2.935, 54.5, 53.5);
            add(x, -81., .275, .28, 54.935, 54.465);
        }
        for (int j = 0; j <= 10; ++j) {
            double x = -197. + j * 20.;
            add(x, -83.83, .075, .081, 15.14, 8.68);
            add(x, -82.03, .053, 1.816, 14.388, 14.272);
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
bool cityObstacle(V p, double radius, const Fleet* fleet) {
    if (!inCity(p, radius))
        return districtObstacle(p, radius, fleet);
    if (homeBerth().probe(p, radius, false, fleet) > -1.e5)
        return true;
    return skyline().test(p, radius, [&](const Solid& s) {
        return s.top > .15 && p.y < s.top && p.y + std::min(radius, .24) > s.bottom && !s.vacant(fleet);
    });
}
// A service bay sits flush on each stepped roof. Resolve its lot by
// lattice coordinate without projecting or searching every roof.
int roofCharger(V p, V& centre) {
    if (!inCity(p, 0.))
        return districtCharger(p, centre);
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
double cityCeiling(V p, double radius) {
    if (std::abs(p.x) > 412. + radius || std::abs(p.z) > 301. + radius)
        return bridgeCeiling(p, radius);
    double h = 1.e6;
    if (p.y > 237.)
        return h;
    skyline().test(p, radius, [&](const Solid& s) {
        if (s.bottom >= p.y - .002)
            h = std::min(h, double(s.bottom));
        return false;
    });
    return h;
}
double citySupport(V p, const Fleet* fleet) {
    double h = -1.e6;
    if (!inCity(p, 0.))
        return districtSupport(p, fleet);
    h = homeBerth().probe(p, 0., true, fleet);
    skyline().test(p, 0., [&](const Solid& s) {
        if (s.top <= p.y + .46 && !s.vacant(fleet))
            h = std::max(h, double(s.top));
        return false;
    });
    return h;
}
} // namespace tide
