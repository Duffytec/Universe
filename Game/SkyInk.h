#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace tide {
// The same projected segments drive visible lines and pointer picking.
// All coordinates are in virtual screen pixels. The high-precision orbital
// state and the projected body centres are never moved to fit captions.
struct SkyInk {
    struct Rect {
        double x, y, w, h;
        double cx() const { return x + .5 * w; }
        double cy() const { return y + .5 * h; }
        bool overlaps(Rect b, double gap = 0.) const {
            return x + w + gap > b.x && b.x + b.w + gap > x && y + h + gap > b.y && b.y + b.h + gap > y;
        }
        bool contains(Rect b) const { return b.x >= x && b.x + b.w <= x + w && b.y >= y && b.y + b.h <= y + h; }
    };
    struct Segment {
        float x, y, u, v;
        uint16_t step, body;
    };
    static_assert(sizeof(Segment) == 20);
    std::vector<Segment> lines;
    int pending = -1;
    double pressX = 0., pressY = 0.;
    Rect page{};
    std::array<Rect, 36> taken{};
    int count = 0;
    void begin(Rect bounds, int capacity) {
        page = bounds;
        count = 0;
        lines.clear();
        if (lines.capacity() < size_t(capacity))
            lines.reserve(capacity);
    }
    void occupy(Rect b) {
        if (count < int(taken.size()))
            taken[count++] = b;
    }
    bool clear(Rect b, double pad = 1.) const {
        if (!page.contains(b))
            return false;
        for (int i = 0; i < count; i++)
            if (b.overlaps(taken[i], pad))
                return false;
        return true;
    }
    // Annular search, nearest clear slot first. Prefer the outer side of the
    // orbit and a short unbroken leader. Obscured bodies still have a label
    // and a separate, permanent entry in the planet selector.
    Rect caption(double x, double y, double radius, double w, double ox, double oy) {
        const double sx = x < ox ? -1. : 1., sy = y < oy ? -1. : 1.;
        const double h = 24.;
        const bool side = std::abs(y - oy) > 38. && std::abs(x - ox) * 1.32 > std::abs(y - oy);
        for (int ring = 0; ring < 5; ++ring) {
            double rx = radius + 13. + ring * 24. + w * .5, ry = radius + 14. + ring * 22. + h * .5;
            for (int i = 0; i < 8; ++i) {
                constexpr int horizontal[] = {1, 0, 1, 1, -1, 0, -1, -1};
                constexpr int vertical[] = {0, 1, 1, -1, 1, -1, 0, -1};
                constexpr int polar[] = {1, 5, 2, 3, 4, 7, 0, 6};
                int j = std::abs(y - oy) <= 38. ? polar[i] : !side && i < 2 ? 1 - i : i;
                double dx = sx * horizontal[j], dy = sy * vertical[j];
                if (dy == 0. && ring < 3 && std::abs(y - oy) < 38.)
                    continue;
                double pull = dx && dy ? .774 : 1.;
                Rect box{x + dx * rx * pull - w * .5, y + dy * ry * pull - h * .5, w, h};
                if (clear(box, 3.)) {
                    occupy(box);
                    return box;
                }
            }
        }
        return {};
    }
    // Return a body ID, never a thrust or navigation command. Ignore the
    // header and the date rail. Reject most segments with a cheap AABB.
    int orbitAt(double x, double y) const {
        if (!page.contains({x, y, 0., 0.}))
            return -1;
        int id = -1;
        double best = 5.5 * 5.5;
        for (const auto& a : lines) {
            if (x < std::min(a.x, a.u) - 5.5 || x > std::max(a.x, a.u) + 5.5 || y < std::min(a.y, a.v) - 5.5 ||
                y > std::max(a.y, a.v) + 5.5)
                continue;
            double dx = a.u - a.x, dy = a.v - a.y, n = dx * dx + dy * dy;
            if (n < 1.e-9)
                continue;
            double t = std::clamp(((x - a.x) * dx + (y - a.y) * dy) / n, 0., 1.);
            double u = x - a.x - t * dx, v = y - a.y - t * dy, d = u * u + v * v;
            if (d < best) {
                best = d;
                id = a.body;
            }
        }
        return id;
    }
    void press(double x, double y) {
        pending = orbitAt(x, y);
        pressX = x;
        pressY = y;
    }
    bool within(double x, double y) const {
        double dx = x - pressX, dy = y - pressY;
        return dx * dx + dy * dy <= 16.;
    }
    int release(double x, double y) {
        int id = pending;
        pending = -1;
        return id >= 0 && within(x, y) && orbitAt(x, y) == id ? id : -1;
    }
};
} // namespace tide
