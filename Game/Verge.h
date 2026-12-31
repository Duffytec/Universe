#pragma once
#include "Greenway.h"
#include "Fleet.h"
#include "Streetfront.h"
#include "Landscape.h"

namespace tide {
// The last six metres of the lot carry a planted verge and occasional
// boundary wall. The pavement itself stays clear. Fourteen six-metre
// bays fit in a ushort; each result lives only for the current query.
struct Verge {
    enum Style { Open, Rail, Stucco, Brick, Garden };
    static constexpr int count = 14;
    static constexpr double pitch = 6., half = 3., wallLine = 42., treeLine = 41.351, lampLine = 44.54;
    static constexpr double lampRadius = .19, lampHeight = 6.49, wallRadius = .155;
    V origin, outward, axis;
    unsigned seed;
    uint16_t fences = 0, lamps = 0, trees = 0, stalls = 0;
    uint8_t climate;
    Style style = Open;
    double height = 0.;
    static double slot(int k) { return (k - 6.5) * pitch; }
    V position(int k, double distance) const { return origin + axis * slot(k) + outward * distance; }
    static bool touches(V d, double radius) {
        double edge = std::max(std::abs(d.x), std::abs(d.z));
        return edge >= treeLine - .671 - radius && edge <= lampLine + lampRadius + radius;
    }
    Verge(const Quarter& b, V p, int face) : origin(p), climate(b.climate) {
        V normal = face < 2 ? V(1., 0., 0.) : V(0., 0., 1.);
        axis = V(normal.z, 0., normal.x);
        outward = normal * ((face & 1) ? 1. : -1.);
        seed = (b.seed ^ ((face + 1) * 0x9e3779b9u)) * 0x7feb352du;
        seed ^= seed >> 16;
        uint16_t clear = (1u << count) - 1;
        unsigned publicWalk = 0;
        // Reserve all accesses, bays, parked vehicles, and the full
        // width of loading aprons when they reach the street boundary.
        for (int i = 0; i < 4; ++i) {
            const auto& a = b.plots[i];
            if (!a.storeys)
                continue;
            bool runsToDoor = b.approach(i) == unsigned(face);
            double mid = face < 2 ? a.z : a.x;
            bool works = a.layer == 2 || a.layer == 3;
            double w = .5 * (face < 2 ? a.depth : a.width);
            double end = (face < 2 ? a.x : a.z) * ((face & 1) ? 1. : -1.) + .5 * (face < 2 ? a.width : a.depth);
            const bool shop = Streetfront(b, b.address(i)).face(a, 1u << face, face).retail;
            if (shop) {
                if (end < 39.18 && a.storeys <= 4) {
                    for (int k = 1; k < count - 1; ++k) {
                        double off = std::abs(slot(k) - mid);
                        if (off > 3.63 && off < w - 1.37 && ((seed >> (k + 1)) & 3u) != 0)
                            stalls |= 1u << k;
                    }
                }
                // The entire shopfront opens onto the sidewalk. Keep
                // street lamps in the kerb strip but no private railings,
                // garden walls or trunks in the display threshold.
                for (int k = 0; k < count; ++k)
                    if (std::abs(slot(k) - mid) < w + half + .46)
                        publicWalk |= 1u << k;
            }
            double extra = 0.;
            if (runsToDoor) {
                extra = works ? 6.38 : a.layer >= 6 ? 3.07 : 2.3;
                if ((works && end + 18. >= treeLine - 1.2) || (a.storeys > 4 && end < 34.) || end > 35.54)
                    extra = std::max(extra, w + 2.87);
                if (shop && a.storeys <= 4)
                    extra = 3.58;
                // Reserve only the parking side of a low-rise forecourt.
                // The other half may still have a tree, bench or mailbox.
                if (a.storeys <= 4 && end <= 33.6 && w >= 5.28 && Streetfront::motorCourt(b, i)) {
                    double sign = (b.seed & 1u ? 1. : -1.) * ((face == 0 || face == 3) ? -1. : 1.);
                    for (int k = 0; k < count; ++k) {
                        double d = (slot(k) - mid) * sign;
                        if (d >= 2.605 - half - 1.0 && d < w + half + 1.0)
                            clear &= ~(1u << k);
                    }
                }
            } else if (end >= treeLine - 3.9)
                extra = w + 3.51;
            if (extra <= 0.)
                continue;
            int lo = std::clamp(int(std::floor((mid - extra + 42.) / pitch)), 0, count);
            int hi = std::clamp(int(std::ceil((mid + extra + 42.) / pitch)), 0, count);
            clear &= ~((1u << hi) - (1u << lo));
        }
        stalls &= clear;
        if (!clear)
            return;
        const bool yard = b.layout == 0;
        const bool arid = b.climate == Quarter::Dry;
        // Alternate posts on opposite sides. A driveway may take the
        // original bay, in which case use at most one neighbouring bay.
        for (int k = (face & 1) ? 1 : 5; k < count; k += 8) {
            int at = k;
            if (!(clear & (1u << at)))
                at = (clear & (1u << (k - 1))) ? k - 1 : k + 1;
            if (at < count && (clear & (1u << at)))
                lamps |= 1u << at;
        }
        stalls &= ~lamps;
        clear &= ~publicWalk;
        int wall = (b.seed >> 15) % 11;
        if ((seed & 15u) > 1u && wall > 1) {
            style = yard       ? Rail
                    : arid     ? (wall < 7 ? Stucco : Brick)
                    : wall < 5 ? Garden
                    : wall < 7 ? Rail
                    : wall < 9 ? Brick
                               : Stucco;
            height = (style == Rail     ? (yard ? 1.477 : 1.049)
                      : style == Garden ? .472
                      : arid            ? 1.46
                                        : .818) +
                     double((b.seed >> 20) & 7u) * .043;
            fences = clear & ((clear << 1) | (clear >> 1));
            if ((seed & 32u) && !yard)
                fences &= 0x1ffe;
        }
        if (yard && ((seed >> 8) & 3u))
            return;
        int spacing = arid || yard ? 4 : 2;
        if (!arid && ((seed >> 23) & 3u) == 1)
            spacing = 3;
        for (int k = (seed >> 14) % spacing; k < count; k += spacing) {
            if ((clear & (1u << k)) && ((seed >> k) & 7u) != 0)
                trees |= 1u << k;
        }
    }
    static bool ground(V& p) {
        p.y = earthFloor(p.x, p.z);
        return p.y > .2;
    }
    // One small bay in the street furniture zone. Leave the central
    // door, kerb and entrance to the adjacent block free. Use the same
    // foundation check for rendering, foot contact and wheel clearance.
    bool furnishing(int k, Fixture& item) const {
        if (!(stalls & (1u << k)))
            return false;
        using K = FixtureKind;
        constexpr K stock[] = {K::Seat, K::Cycle, K::Bin, K::Seat, K::Mail, K::Bin, K::Cycle, K::Seat};
        const auto kind = stock[(seed >> (16 + (k % 11))) & 7u];
        uint8_t turn = outward.z < 0. ? 0 : outward.x > 0. ? 1 : outward.z > 0. ? 2 : 3;
        if (kind == K::Cycle)
            turn = (turn + 1) & 3;
        V p = position(k, treeLine);
        if (!ground(p))
            return false;
        item = {kind, p, turn};
        V size = item.dimensions();
        double run = .47 * (axis.x * size.x + axis.z * size.z);
        for (int j : {-1, 1}) {
            V foot = p + axis * (j * run);
            if (std::abs(earthFloor(foot.x, foot.z) - p.y) > .071)
                return false;
        }
        return true;
    }
    V tree(int k, double& h, double& tone, double& yaw, int& kind) const {
        Random rng{seed + unsigned(k) * 0x846ca68bu};
        auto p = position(k, treeLine) + axis * rng.range(-.95, .95);
        p += outward * rng.range(-.171, .172);
        h = rng.range(5.93, 9.77) * (climate == Quarter::Dry ? .76 : climate == Quarter::Humid ? 1.106 : 1.);
        tone = rng.next();
        yaw = rng.range(0., pi * 2.);
        kind = climate == Quarter::Cold && ((seed >> 25) & 3u) == 1 ? 0 : 1;
        return p;
    }
    bool panel(int k, V& a, V& b) const {
        auto p = position(k, wallLine);
        a = p - axis * half;
        b = p + axis * half;
        if (!ground(a) || !ground(b) || std::abs(a.y - b.y) >= 1.43)
            return false;
        // Aligned with the two-metre mesh. Checking its two interior
        // knots bounds the entire interpolated run, even on a cut bank.
        for (double t : {1. / 3., 2. / 3.}) {
            auto q = mix(a, b, t);
            if (std::abs(q.y - earthFloor(q.x, q.z)) > .179)
                return false;
        }
        return true;
    }
    // Resolve the same piecewise-linear top line used by the instanced
    // walls. Never walk the whole street when a wheel is near one bay.
    double probe(V p, double radius, bool landing, double best, const Fleet* fleet = nullptr) const {
        const V delta = p - origin;
        double across = delta.Dot(outward), along = delta.Dot(axis);
        if (across < treeLine - .671 - radius || across > lampLine + lampRadius + radius ||
            std::abs(along) > 42. + radius + wallRadius)
            return best;
        int l = std::max(0, int(std::floor((along - radius - wallRadius + 42.) / pitch)));
        int r = std::min(count - 1, int(std::floor((along + radius + wallRadius + 42.) / pitch)));
        auto touch = [&](double h, double top) {
            if (p.y < h - .81)
                return;
            if (landing ? top <= p.y + .46 : top > p.y)
                best = std::max(best, top);
        };
        for (int k = l; k <= r; ++k) {
            auto bit = 1u << k;
            if ((fences & bit) && std::abs(across - wallLine) < radius + wallRadius) {
                V a, b;
                if (panel(k, a, b)) {
                    auto t = saturate(.5 + (along - slot(k)) / pitch);
                    double y = a.y + (b.y - a.y) * t;
                    touch(y, y + height);
                }
            }
            auto d = along - slot(k);
            if ((stalls & bit) && std::abs(across - treeLine) < radius + .53 && std::abs(d) < radius + 1.) {
                Fixture item;
                if (furnishing(k, item) &&
                    !(item.kind == FixtureKind::Cycle && fleet && fleet->cycled(item.pos))) {
                    V gap = p - item.pos, box = item.dimensions();
                    if (std::abs(gap.x) <= box.x * .5 + radius && std::abs(gap.z) <= box.z * .5 + radius)
                        touch(item.pos.y, item.pos.y + box.y);
                }
            }
            if ((lamps & bit) && d * d + (across - lampLine) * (across - lampLine) <
                                     (radius + lampRadius) * (radius + lampRadius)) {
                V post = position(k, lampLine);
                if (ground(post))
                    touch(post.y, post.y + lampHeight);
            }
            if ((trees & bit) && std::abs(across - treeLine) < radius + .61) {
                double h, tone, yaw;
                int kind;
                V trunk = tree(k, h, tone, yaw, kind);
                double width = Greenway::trunk(h) + radius;
                if (flat(trunk, p) < width && ground(trunk))
                    touch(trunk.y, trunk.y + .743 * h);
            }
        }
        return best;
    }
};
} // namespace tide
