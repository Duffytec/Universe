#pragma once
#include "Scene.h"

namespace tide {
// Perspective test for opaque masonry on the ground pass. Project a
// street onto a vertical plane through the viewing direction. A column
// is covered only if a single solid wall spans its entire angular width.
// In each column keep an inner silhouette and an upper bound on depth.
// Any gap, near-plane case, glass or unsupported projection stays visible.
struct StreetSight {
    static constexpr int slots = 192;
    struct Column {
        double depth, low, high;
    };
    struct Plane {
        V normal, span;
        void set(V n) {
            normal = n;
            span = {std::abs(n.x), std::abs(n.y), std::abs(n.z)};
        }
        bool outside(V p, V h) const { return p.Dot(normal) + h.Dot(span) < -.031; }
    };
    Plane edges[4];
    std::array<Column, slots> skyline;
    V eye, along, side;
    double scale = 0., dx = 0., dz = 0.;
    bool active = false;
    int walls = 0;
    void face(V mid, V half, double low, double high) {
        double d = along.Dot(mid), r = along.Dot(half);
        double near = d - std::abs(r);
        if (near < .6 || near > 217.)
            return;
        double x = side.Dot(mid), z = side.Dot(half);
        double a = slots * .5 + scale * (x - z) / (d - r), b = slots * .5 + scale * (x + z) / (d + r);
        if (a > b)
            std::swap(a, b);
        if (b <= 0. || a >= slots)
            return;
        int start = std::max(0, int(std::ceil(a + .013))), end = std::min(slots, int(std::floor(b - .013)));
        if (start >= end)
            return;
        // The head and foot of the wall are above and below the eye.
        // At the far endpoint both subtend their smallest vertical angle.
        double far = d + std::abs(r) + .183;
        Column mark{far, low / far, high / far};
        ++walls;
        for (int j = start; j < end; ++j)
            if (far < skyline[j].depth)
                skyline[j] = mark;
    }
    template <class Camera> void prepare(const Scene::Urban& city, const Camera& view) {
        active = !view.spherical;
        if (!active)
            return;
        eye = view.pos;
        edges[0].set(view.z * view.sx + view.x);
        edges[1].set(view.z * view.sx - view.x);
        edges[2].set(view.z * view.sy + view.y);
        edges[3].set(view.z * view.sy - view.y);
        walls = 0;
        if (city.walls.empty() || std::abs(view.z.y) > .77 || eye.y < .2)
            return;
        along = unit(V{view.z.x, 0., view.z.z});
        side = {along.z, 0., -along.x};
        dx = std::abs(along.x);
        dz = std::abs(along.z);
        scale = slots * .5 / std::clamp(view.sx * 1.31, 1.15, 2.35);
        skyline.fill({1.e9, 0., 0.});
        V delta = city.origin - eye;
        for (auto item : city.walls) {
            const auto& part = city.parts[item.part];
            V p = delta + V{part.center.x, part.center.y, part.center.z};
            double low = p.y - .5 * part.y.y + .076, high = p.y + .5 * part.y.y - .076;
            if (low >= -.08 || high <= .08 || p.Dot(along) < -57. || p.Dot(along) > 281.)
                continue;
            const auto& block = city.blocks[item.block];
            if (!view.visible(block.center, block.radius))
                continue;
            // Do not extrapolate a wall behind the sea clip plane.
            low = std::max(low, -eye.y);
            V u = V(part.x.x, 0., part.x.z) * .5, v = V(part.z.x, 0., part.z.z) * .5;
            auto wall = [&](V normal, V tangent) {
                double dot = p.Dot(normal);
                if (std::abs(dot) <= normal.Dot(normal) + .16)
                    return;
                V c = p - normal * (dot > 0. ? 1. : -1.);
                double front = c.Dot(view.z) - std::abs(tangent.Dot(view.z)) - p.y * view.z.y;
                if (front + std::min(low * view.z.y, high * view.z.y) < .24)
                    return;
                face(c, tangent * .997, low, high);
            };
            wall(u, v);
            wall(v, u);
        }
    }
    enum Result { Draw, Outside, Hidden };
    Result test(const StreetBlock& block) const {
        if (!active || !block.rx)
            return Draw;
        auto d = block.midpoint() - eye, h = block.extents();
        for (const auto& e : edges)
            if (e.outside(d, h))
                return Outside;
        if (!walls)
            return Draw;
        double mid = along.Dot(d), span = dx * h.x + dz * h.z;
        double near = mid - span;
        if (near < .74)
            return Draw;
        double far = mid + span, w = side.Dot(d), r = dz * h.x + dx * h.z;
        double a = slots * .5 + scale * (w - r) / (w < r ? near : far);
        double b = slots * .5 + scale * (w + r) / (w > -r ? near : far);
        if (a < .01 || b > slots - .01)
            return Draw;
        double bottom = (d.y - h.y) / (d.y < h.y ? near : far);
        double top = (d.y + h.y) / (d.y > -h.y ? near : far);
        int last = int(b + .003);
        for (int k = int(a - .003); k <= last; ++k) {
            const auto& bar = skyline[k];
            if (bar.depth >= near || bar.low >= bottom || bar.high <= top)
                return Draw;
        }
        return Hidden;
    }
};
} // namespace tide
