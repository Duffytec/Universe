#pragma once
#include "Quarters.h"

namespace tide {
// A courtyard faces the pavement. Its local X points to the right, Z
// points into the block. The walk stays clear between Z=-9 and Z=-17.
struct Pocket {
    enum Kind { Play, Court, Grove };
    static constexpr double edge = 9.29, falloff = 3.12, hoop = 7.83;
    static constexpr int slots[] = {2, 6, 7, 11};
    V p, side, out;
    Kind kind;
    uint32_t seed;
    static V outward(int face) {
        double sign = (face & 1) ? 1. : -1.;
        return face < 2 ? V(sign, 0., 0.) : V(0., 0., sign);
    }
    static V offset(int face, int slot) {
        auto n = outward(face);
        double t = (slots[slot] - 6.5) * 6.;
        return n * 27. + (face < 2 ? V{0., 0., t} : V{t, 0., 0.});
    }
    // 10 bits of cell address, two bits each for street, gap and use,
    // and elevation in eighths of a metre. Only accepted sites are stored.
    static uint32_t pack(int cell, int face, int bay, Kind kind, double h) {
        return (uint32_t(cell) << 22) | (face << 20) | (bay << 18) | (kind << 16) |
               uint32_t(std::lround(h * 8.));
    }
    Pocket(const CityPage& page, const Quarter& b) {
        const uint32_t sought = uint32_t(b.cell) << 22;
        auto v = *std::lower_bound(page.squares.begin(), page.squares.end(), sought);
        int face = (v >> 20) & 3u;
        kind = Kind((v >> 16) & 3u);
        seed = b.seed * 0x7f4a7c15u;
        out = outward(face);
        side = {-out.z, 0., out.x};
        p = page.origin(b.cell) + offset(face, (v >> 18) & 3u);
        p.y = (v & 65535u) * .125;
    }
    V local(V q) const {
        V d = q - p;
        return {d.Dot(side), d.y, -d.Dot(out)};
    }
    V point(V q) const { return p + side * q.x + V(0., q.y, 0.) - out * q.z; }
    // Rotate the apparatus and the matching small contact volumes as a unit.
    int turn() const { return kind == Play ? int(seed >> 30) : 0; }
    static V rotate(V q, int turns) {
        if (turns & 1)
            q = {-q.z, q.y, q.x};
        if (turns & 2)
            q = {-q.x, q.y, -q.z};
        return q;
    }
    V model(V q) const { return point(rotate(q, turn())); }
    bool covers(V pos, double margin = 0.) const {
        V q = local(pos);
        double x = std::abs(q.x), z = std::abs(q.z);
        if (x <= 1.04 + margin && q.z >= -17.01 - margin && q.z <= margin)
            return true;
        if (kind == Court)
            return std::max(x, z) <= 8.99 + margin;
        if (x <= 7.5 + margin && z <= 1.67 + margin)
            return true;
        if (kind == Play) {
            if (turn() & 1)
                std::swap(x, z);
            return x <= 5.19 + margin && z <= 4.58 + margin;
        }
        return x <= 2.215 + margin && z <= 6.34 + margin;
    }
    // A continuous earthwork at the perimeter, never on an adjacent street.
    void grade(V pos, double& weight, double& height, bool& built) const {
        V d = pos - p;
        double gap = std::max(std::abs(d.x), std::abs(d.z)) - edge;
        if (gap >= falloff)
            return;
        double f = gap <= 0. ? 1. : smooth(1. - gap / falloff);
        if (weight > 0.)
            height += (p.y - height) * f;
        else
            height = p.y;
        weight += f * (1. - weight);
        built = true;
    }
    V bench(int sign) const { return {(kind == Court ? 8.489 : 6.327) * sign, 0., kind == Court ? .862 : 0.}; }
    int trees() const { return kind == Court ? 4 : kind == Play ? 6 : 8; }
    V tree(int i, double& height, int& species, double& tone, double& turn) const {
        Random rng{seed + unsigned(i) * 0xa511e9b3u};
        double x = (i & 1) ? 1. : -1., z = (i & 2) ? 1. : -1.;
        height = rng.range(5.487, 11.65);
        species = (rng.next() < .21) ? 0 : 1;
        tone = rng.next();
        turn = rng.range(0., 2. * pi);
        if (kind == Court)
            return {8.624 * x, 0., 6.42 * z};
        if (i < 4)
            return {rng.range(5.84, 8.124) * x, 0., rng.range(4.917, 8.079) * z};
        return {rng.range(2.12, 3.42) * x, 0., (i < 6 ? 1. : -1.) * rng.range(6.18, 8.116)};
    }
    // Coarse analytic envelopes follow the model parts. Keep the air
    // under the basket and pergola open, including the upward rotor test.
    template <bool overhead = false> double probe(V pos, double radius, bool landing, double best) const {
        auto q = local(pos);
        if (std::max(std::abs(q.x), std::abs(q.z)) > 9.2 + radius || q.y < -.87 || (q.y > 12. && !landing))
            return best;
        if (kind == Play)
            q = rotate(q, 4 - turn());
        auto within = [&](double x, double z, double w, double d) {
            return std::abs(q.x - x) <= w + radius && std::abs(q.z - z) <= d + radius;
        };
        auto hit = [&](double lo, double hi) {
            if constexpr (overhead) {
                if (lo > 0. && lo >= q.y - .002)
                    best = std::min(best, p.y + lo);
            } else if (landing ? lo <= q.y && hi <= q.y + .46
                               : (lo <= 0. || lo <= q.y + std::min(radius, .24)) && hi > q.y)
                best = std::max(best, p.y + hi);
        };
        if (kind == Court) {
            if (landing && within(0., 0., 8.186, 8.127))
                hit(0., .028);
            if (within(0., hoop, .212, .206))
                hit(0., 3.69);
            if (within(0., hoop - 1.792, .9, .043))
                hit(2.926, 3.976);
            if (within(0., hoop - 2.176, .24, .251))
                hit(2.625, 3.084);
            if (within(0., hoop - .922, .13, .916))
                hit(3.14, 3.641);
        } else if (kind == Play && within(0., -.5, 4.12, 3.12)) {
            if (landing)
                hit(0., .1);
            if (within(-.185, -2.3, 1.56, .249))
                hit(0., 1.145);
            // Ladder, platform, supports, sloping chute and pitched canopy.
            if (within(.94, .6, .862, .359))
                hit(0., .94 + std::clamp(q.x * .678, .12, 1.131));
            if (within(2.4, .6, .627, .639))
                hit(0., 1.2);
            if (within(2.4, .6, .791, .791))
                hit(2.491, 3.355 - std::max(0., std::abs(q.z - .6) - radius) * 1.033);
            if (within(2.4, -1.5, .294, 1.501)) {
                double t = smooth(1. + (q.z + radius) / 2.569);
                hit(.223 + .887 * smooth(1. + (q.z - radius) / 2.569), .563 + .877 * t);
            }
            if (within(2.4, -3., .231, .129))
                hit(0., .559);
            if (within(3.237, .6, .262, .308))
                hit(0., 1.241);
            if (within(2.4, 1.466, .521, .272))
                hit(0., 2.154);
            for (double x : {1.8, 3.})
                for (double z : {0., 1.2})
                    if (within(x, z, .058, .058))
                        hit(0., 2.608);
            for (double x : {-3.76, -.24})
                if (within(x, .6, .107, std::max(.067, 1.063 - .415 * q.y)))
                    hit(0., 2.412);
            if (within(-2., .6, 1.794, .066))
                hit(2.366, 2.48);
            for (double x : {-2.6, -1.4})
                if (within(x, .6, .106, .25))
                    hit(.385, 2.33);
        }
        if (kind == Play)
            q = rotate(q, turn());
        for (int sign : {-1, 1}) {
            V v = bench(sign);
            if (within(v.x, v.z, .343, .901))
                hit(0., .918);
            if (kind == Grove) {
                if (within(v.x, v.z, 1.316, 1.59))
                    hit(2.43, 2.755);
                for (int j : {-1, 1})
                    if (within(v.x, v.z + 1.227 * j, .094, .094))
                        hit(0., 2.57);
            }
        }
        if constexpr (!overhead) {
            if (std::abs(q.z) > 4.46 - radius)
                for (int i = 0; i < trees(); ++i) {
                    int species;
                    double height, tone, turn;
                    V t = tree(i, height, species, tone, turn);
                    if (within(t.x, t.z, .18, .18))
                        hit(0., .743 * height);
                }
        }
        return best;
    }
};
} // namespace tide
