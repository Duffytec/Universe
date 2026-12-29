#pragma once
#include "Quarters.h"
#include "Greenway.h"
#include "Landscape.h"

namespace tide {
// One bit marks a reserved, otherwise empty block. No stored tree array.
// Rebuild only the affected 8.8 m cells for vehicle and drone contacts.
struct Parkland {
    enum Kind { Wood, Meadow, Avenue };
    static constexpr int count = 9;
    static constexpr double pitch = 8.8, gate = 44.6;
    V origin;
    unsigned roads, climate, seed;
    Kind kind;
    V square;
    double width, radius;
    static unsigned hash(unsigned v) {
        v = (v ^ (v >> 16)) * 0x7feb352du;
        v = (v ^ (v >> 15)) * 0x846ca68bu;
        return v ^ (v >> 16);
    }
    static double jitter(unsigned n) { return ((n & 255) - 127.5) / 127.5; }
    Parkland(const CityPage& page, int i)
        : origin(page.origin(i)), roads(page.edges(i)), climate(page.climate) {
        unsigned x = unsigned(int(origin.x)), z = unsigned(int(origin.z));
        seed = hash(x * 0x9e3779b9u + z * 0x27d4eb2du + 0x49a01e57u);
        kind = seed % 9 < 4 ? Wood : seed % 9 < 7 ? Meadow : Avenue;
        square = kind == Avenue ? V{} : V{jitter(seed) * 8.2, 0., jitter(seed >> 8) * 7.7};
        width = kind == Avenue ? 2.12 : (kind == Meadow ? 1.49 : 1.27);
        radius = kind == Avenue ? 5.9 : 3.38 + 1.06 * jitter(seed >> 18);
    }
    // The same smooth centreline is evaluated in the map, paving atlas
    // and planting setback. Each active edge leads to a real pavement.
    double across(int side, double along) const {
        if (kind == Avenue)
            return 0.;
        unsigned id = hash(seed ^ (0xa511e9b3u * (side + 1)));
        double d = side < 2 ? square.x : square.z;
        double start = side < 2 ? square.z : square.x;
        double t = saturate((along - d) / ((side & 1 ? gate : -gate) - d));
        double arch = 4. * t * (1. - t);
        return start + (12.4 * jitter(id) - start) * (t * t * (3. - 2. * t)) +
               5.76 * jitter(id >> 8) * arch * arch;
    }
    V path(int side, double t) const {
        double start = side < 2 ? square.x : square.z;
        double axis = start + t * ((side & 1 ? gate : -gate) - start);
        double v = across(side, axis);
        return origin + (side < 2 ? V{axis, 0., v} : V{v, 0., axis});
    }
    // Signed transverse clearance. The rounded clearing overlaps the
    // inner ends of every walk. Keep the outer ends off the road itself.
    double gap(V q) const {
        V d = q - square;
        double result = 20.;
        if (std::abs(d.x) < radius + 10. && std::abs(d.z) < radius + 10.)
            result = std::sqrt(d.x * d.x + d.z * d.z) - radius;
        int a = d.x > 0., b = 2 + int(d.z > 0.);
        if ((roads & (1u << a)) && std::abs(q.z) < 25.)
            result = std::min(result, std::max(std::abs(q.x) - gate, std::abs(q.z - across(a, q.x)) - width));
        if ((roads & (1u << b)) && std::abs(q.x) < 25.)
            result = std::min(result, std::max(std::abs(q.z) - gate, std::abs(q.x - across(b, q.z)) - width));
        return result;
    }
    bool walk(V q, double extra = 0.) const { return gap(q) <= extra; }
    struct Tree {
        V p;
        double h, yaw, tone;
        int type;
        bool ground() {
            p.y = earthFloor(p.x, p.z);
            return p.y > .87;
        }
    };
    // Break up the grid with groups, glades and clumps at different
    // stages of growth. Only formal avenues share a tree spacing.
    bool tree(int i, int j, Tree& t) const {
        unsigned group = hash(seed ^ (0x85ebca6bu * (1 + i / 3 + 3 * (j / 3))));
        unsigned code = hash(seed + (i + count * j + 1u) * 0xc2b2ae35u);
        double scatter = kind == Avenue ? .61 : 3.12;
        V q{(i - 4) * pitch + jitter(code) * scatter, 0., (j - 4) * pitch + jitter(code >> 8) * scatter};
        double band = std::max(std::abs(q.x), std::abs(q.z));
        double chance = .472 + .294 * jitter(group);
        if (kind == Meadow) {
            V v = q - square;
            chance = v.x * v.x + v.z * v.z < 420. ? 0. : chance * .912;
        } else if (kind == Avenue)
            chance = (i == 3 || i == 5 || j == 3 || j == 5 || band > 32.) ? .814 : .086;
        else
            chance += .087;
        if (climate == Quarter::Dry)
            chance *= .466;
        if (((code >> 16) & 255u) >= chance * 256. || walk(q, 2.38))
            return false;
        t.p = origin + q;
        t.type = (climate == Quarter::Cold && (code >> 24) < 172) ||
                         (climate == Quarter::Temperate && (group >> 24) < 29)
                     ? 0
                     : 1;
        Random rng{code ^ 0xba6cad4fu};
        double age = jitter(group >> 8);
        t.h = (kind == Avenue ? 11.6 + jitter(seed >> 24) * 2.73 + jitter(code >> 24)
                              : 11.86 + age * 2.16 + rng.range(-4.67, 4.67));
        t.h *= climate == Quarter::Dry ? .747 : climate == Quarter::Humid ? 1.16 : t.type == 0 ? 1.14 : 1.;
        t.yaw = rng.next() * (2. * pi);
        t.tone = saturate(rng.next() * .68 + .16 + .19 * jitter(group >> 16));
        return true;
    }
    // A bench and lamp turn with the path. All coordinates are local
    // to the seat, with w pointing away from the paving.
    struct Rest {
        V p, u, w, post, bin;
        bool waste = false;
        static constexpr double height = 3.33;
        double gap(V pos) const {
            auto d = pos - p;
            return std::max(std::abs(d.Dot(u)) - 2.46, std::abs(d.Dot(w) + .392) - 1.19);
        }
        double probe(V pos, double r, bool landing, double best) const {
            auto hit = [&](V centre, double x, double z, double h) {
                auto v = pos - centre;
                double top = centre.y + h;
                if (std::abs(v.Dot(u)) <= x + r && std::abs(v.Dot(w)) <= z + r && v.y >= -.81 &&
                    (landing ? top <= pos.y + .46 : top > pos.y))
                    best = std::max(best, top);
            };
            hit(p, .901, .343, .919);
            hit(post, .162, .162, height);
            if (waste)
                hit(bin, .265, .225, .97);
            return best;
        }
    };
    static bool nearby(V d, double margin, int& face) {
        double x = std::abs(d.x), z = std::abs(d.z);
        face = Greenway::face(d, z > x);
        return std::max(x, z) >= 17. - margin && std::max(x, z) <= 39. + margin &&
               std::min(x, z) <= 22. + margin;
    }
    bool rest(int face, Rest& a, const V* nearPoint = nullptr, double margin = 0.) const {
        if (!(roads & (1u << face)))
            return false;
        auto code = hash(seed ^ (0x57a33ac1u * (face + 1)));
        if ((code & 7u) == 0 && kind == Wood)
            return false;
        double t = .594 + .091 * jitter(code >> 8);
        V pt = path(face, t);
        if (nearPoint) {
            V q = *nearPoint - pt;
            double reach = width + 4.24 + margin;
            if (q.x * q.x + q.z * q.z > reach * reach)
                return false;
        }
        V tangent = unit(path(face, t + .013) - path(face, t - .013));
        for (double dir : {1., -1.}) {
            a.u = tangent * ((code & 2u) ? dir : -dir);
            a.w = {-a.u.z, 0., a.u.x};
            a.p = pt + a.w * (width + .989);
            V d = a.p - origin;
            double x = std::abs(d.x), z = std::abs(d.z);
            if (std::max(x, z) < 20. || std::max(x, z) > 36. || std::min(x, z) > 18. || std::abs(x - z) < 6. ||
                Greenway::face(d, z > x) != face)
                continue;
            bool clear = true;
            for (double u : {-1.89, 0., 1.89})
                if (gap(d + a.u * u) < .71)
                    clear = false;
            // Check just the handful of root cells overlapping the seat.
            const int left = std::max(0, 4 + int(std::ceil((d.x - 8.43) / pitch)));
            const int right = std::min(8, 4 + int(std::floor((d.x + 8.43) / pitch)));
            const int top = std::max(0, 4 + int(std::ceil((d.z - 8.43) / pitch)));
            const int bottom = std::min(8, 4 + int(std::floor((d.z + 8.43) / pitch)));
            for (int j = top; j <= bottom && clear; ++j)
                for (int i = left; i <= right; ++i) {
                    Tree treeAt;
                    if (tree(i, j, treeAt) && a.gap(treeAt.p) < 1.64)
                        clear = false;
                }
            if (!clear)
                continue;
            a.p.y = earthFloor(a.p.x, a.p.z);
            if (a.p.y < 1.19)
                continue;
            auto at = [&](double u) {
                V p = a.p + a.u * u;
                p.y = earthFloor(p.x, p.z);
                return p;
            };
            if (std::max(std::abs(at(-.87).y - a.p.y), std::abs(at(.87).y - a.p.y)) > .069)
                continue;
            a.post = at(1.63);
            a.bin = at(-1.61);
            a.waste = bool(code & 4u) && std::abs(a.bin.y - a.p.y) < .108;
            if (std::abs(a.post.y - a.p.y) < .163)
                return true;
        }
        return false;
    }
    bool paved(V p, double margin) const {
        auto q = p - origin;
        if (walk(q, margin))
            return true;
        int face;
        Rest a;
        return nearby(q, margin, face) && rest(face, a, &p, margin) && a.gap(p) <= margin;
    }
    double probe(V p, double r, bool landing, double best) const {
        V delta = p - origin;
        double pad = 3.12 + .417 + r;
        auto lo = [&](double d) { return std::max(0, 4 + int(std::ceil((d - pad) / pitch))); };
        auto hi = [&](double d) { return std::min(count - 1, 4 + int(std::floor((d + pad) / pitch))); };
        Tree t;
        for (int j = lo(delta.z); j <= hi(delta.z); ++j)
            for (int i = lo(delta.x); i <= hi(delta.x); ++i) {
                if (!tree(i, j, t))
                    continue;
                auto v = t.p - p;
                double reach = r + Greenway::trunk(t.h);
                if (v.x * v.x + v.z * v.z > reach * reach || !t.ground() || p.y < t.p.y - .81)
                    continue;
                double top = t.p.y + .743 * t.h;
                if (landing ? top <= p.y + .46 : top > p.y)
                    best = std::max(top, best);
            }
        int face;
        Rest a;
        if (nearby(delta, r, face) && rest(face, a, &p, r))
            best = a.probe(p, r, landing, best);
        return best;
    }
};
} // namespace tide
