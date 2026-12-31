#include "Palette.h"
#include "Suburbs.h"
#include "Quarters.h"
#include "Pocket.h"
#include "Parkland.h"
#include "Verge.h"
#include "Forecourt.h"
#include "RoofDock.h"
#include "Wharf.h"
#include "Promenade.h"
#include <cstdio>

namespace tide {
// Premultiply the actual projected plot rectangles by pixel coverage.
// At district scale a single cached byte per texel replaces tens of
// thousands of tiny quads every frame. Rebuild only with the chart.
void Hud::DistrictChart::bakeLots() {
    if (blocks.empty() || range < 1200.)
        return;
    const double span = std::min(12800., std::max(4096., 2. * range));
    inverse = 1. / span;
    lots.resize(edge * edge);
    const double scale = edge * inverse;
    for (auto& page : blocks) {
        for (auto& block : page->blocks) {
            V q = page->origin(block.cell) - centre;
            if (std::max(std::abs(q.x), std::abs(q.z)) > span * .5 + 64.)
                continue;
            for (auto& b : block.plots) {
                if (!b.storeys)
                    continue;
                double x = edge * .5 + (q.x + b.x) * scale, z = edge * .5 + (q.z + b.z) * scale;
                double l = x - b.width * scale * .5, r = x + b.width * scale * .5, t = z - b.depth * scale * .5,
                       d = z + b.depth * scale * .5;
                int col = std::max(0, int(std::floor(l))), end = std::min(edge, int(std::ceil(r)));
                double tone = std::min(248., 152. + b.storeys * 9.);
                for (int j = std::max(0, int(std::floor(t))); j < std::min(edge, int(std::ceil(d))); ++j) {
                    double h = std::min(d, j + 1.) - std::max(t, double(j));
                    auto ptr = lots.data() + j * edge;
                    for (int k = col; k < end; ++k) {
                        double w = std::min(r, k + 1.) - std::max(l, double(k));
                        ptr[k] = uint8_t(std::min(255., ptr[k] + tone * h * w + .5));
                    }
                }
            }
        }
    }
}
void Hud::mapStroke(V a, V b, double thick, Color color, double pane) {
    // Retain the whole strip inside the viewport. Insetting the centre
    // line by half its thickness removed the ends of broad avenues and
    // rooftops, leaving their much thinner lane markings floating in space.
    constexpr double top = 63.;
    const double bottom = height - 57., half = (thick + 1. / scale) * .5;
    double x0 = std::min(a.x, b.x) - half, x1 = std::max(a.x, b.x) + half;
    double y0 = std::min(a.y, b.y) - half, y1 = std::max(a.y, b.y) + half;
    if (x0 >= pane || x1 <= 0. || y0 >= bottom || y1 <= top || color.a <= .001f)
        return;
    if (x0 >= 0. && x1 <= pane && y0 >= top && y1 <= bottom) {
        line(a.x, a.y, b.x, b.y, thick, color);
        return;
    }
    const double d = std::hypot(b.x - a.x, b.y - a.y);
    if (d < .001)
        return;
    // Clip only partial quads. z carries the signed edge coordinate
    // for the same antialiasing shader as Hud::line. Each clip plane
    // adds at most one vertex to a convex polygon.
    V n{(a.y - b.y) * half / d, (b.x - a.x) * half / d, 1.};
    a.z = b.z = 0.;
    V local[2][8] = {{a + n, a - n, b - n, b + n}};
    V *src = local[0], *dst = local[1];
    int count = 4;
    auto cut = [&](auto distance) {
        int out = 0;
        V prev = src[count - 1];
        double p = distance(prev);
        for (int i = 0; i < count; ++i) {
            V cur = src[i];
            double q = distance(cur);
            if ((p < 0. && q > 0.) || (p > 0. && q < 0.))
                dst[out++] = mix(prev, cur, p / (p - q));
            if (q >= 0.)
                dst[out++] = cur;
            prev = cur;
            p = q;
        }
        std::swap(src, dst);
        count = out;
        return count >= 3;
    };
    if (x0 < 0. && !cut([](V p) { return p.x; }))
        return;
    if (x1 > pane && !cut([pane](V p) { return pane - p.x; }))
        return;
    if (y0 < top && !cut([=](V p) { return p.y - top; }))
        return;
    if (y1 > bottom && !cut([bottom](V p) { return bottom - p.y; }))
        return;
    const float tag = -.99f + float(std::min(20., half * scale)) * .001f;
    auto vertex = [&](int i) { return Point{float(src[i].x), float(src[i].y), tag, float(src[i].z), color}; };
    auto first = vertex(0), prev = vertex(1);
    for (int i = 2; i < count; ++i) {
        auto cur = vertex(i);
        points.insert(points.end(), {first, prev, cur});
        prev = cur;
    }
}
// Axis-aligned district parcels can be much larger than the viewport at
// foot scale. Clip their two edges separately, even with the centre offscreen.
bool Hud::neighbourhoodPlan(V origin, double span, double cx, double cy, double pane) {
    double px = height / span;
    const double alpha = 1. - smooth((span - 1700.) / 1570.);
    const double blockDetail = 1. - smooth((span - 496.) / 435.);
    const double near = 1. - smooth((span - 187.) / 275.);
    double top = 63., bottom = height - 57.;
    auto project = [&](V p) { return V{cx + (p.x - origin.x) * px, cy + (p.z - origin.z) * px, 0.}; };
    auto ink = [&](Color c, double opacity) {
        c.a = float(alpha * opacity);
        return c;
    };
    auto fill = [&](V p, double x, double z, Color c) {
        V q = project(p);
        double l = std::max(0., q.x - x * px), r = std::min(pane, q.x + x * px);
        double t = std::max(top, q.y - z * px), b = std::min(bottom, q.y + z * px);
        if (r > l && b > t && c.a > .001f)
            tile(l, t, r - l, b - t, c);
    };
    // Half widths in local metres. Most chart geometry is rectilinear
    // and needs one clipped quad, including each narrow walk or lane.
    auto slab = [&](V p, V axis, double x, double z, Color c) {
        if (axis.x == 0.)
            std::swap(x, z);
        fill(p, x, z, c);
    };
    auto fits = [&](V p, double r) { return p.x > r && p.x < pane - r && p.y > top + r && p.y < bottom - r; };
    const auto path = ink({.809f, .843f, .796f, 1.f}, blockDetail * .582);
    const auto curb = ink({.736f, .817f, .775f, 1.f}, blockDetail * .256);
    const auto dark = ink({.082f, .132f, .154f, 1.f}, blockDetail * .68);
    const auto green = ink({.301f, .606f, .447f, 1.f}, .85);
    // One antialiased quad per tree instead of a triangle fan. The
    // negative second UV selects a disc, independent of the font atlas.
    auto crown = [&](V p, double h, double tone, int kind) {
        double radius = std::max(1.27, std::min(2.26, h * (kind == 0 ? .132 : .204)) * px);
        V q = project(p);
        if (!fits(q, radius))
            return;
        auto c =
            ink({.142f + .073f * float(tone), .426f + .113f * float(tone), .312f + .052f * float(tone), 1.f},
                near * .902);
        double r = radius + 1.;
        tile(q.x - r, q.y - r, 2 * r, 2 * r, c, -.9f, -.985f, .8f, .95f);
    };
    const auto garden = [&](const Pocket& park) {
        fill(park.p, 9.21, 9.21, green);
        slab(park.point({0., 0., -8.5}), park.out, 8.5, 1.08, path);
        if (park.kind == Pocket::Court) {
            slab(park.p, park.side, 7.5, 7., ink({.817f, .531f, .368f, 1.f}, .853));
            if (px > .81) {
                slab(park.point({0., 0., 4.1}), park.out, 2.9, 2.45, green);
                slab(park.point({0., 0., 6.01}), park.side, .88, .28, path);
            }
        } else {
            slab(park.p, park.side, 7.5, 1.64, path);
            if (park.kind == Pocket::Play)
                slab(park.model({0., 0., -.5}), park.turn() & 1 ? park.out : park.side, 4.12, 3.12,
                     ink({.934f, .749f, .438f, 1.f}, .884));
            else
                slab(park.point({0., 0., 3.17}), park.out, 3.17, 2.19, path);
        }
        if (near > .012)
            for (int i = 0; i < park.trees(); ++i) {
                double h, t, u;
                int type;
                V p = park.point(park.tree(i, h, type, t, u));
                crown(p, h, t, type);
            }
    };
    auto frontage = [&](V centre, const Forecourt& access) {
        for (int i = 0; i < access.count; ++i) {
            auto& a = access.pads[i];
            using Finish = Forecourt::Finish;
            V c = centre + V{a.x, 0., a.z};
            bool lot = a.surface == Finish::ParkingX || a.surface == Finish::ParkingZ;
            auto col = lot || a.surface == Finish::Asphalt                            ? dark
                       : a.surface == Finish::Paver || a.surface == Finish::Flagstone ? curb
                                                                                      : path;
            fill(c, a.hx, a.hz, col);
            if (!lot || near < .01)
                continue;
            bool along = a.surface == Finish::ParkingX;
            const double w = along ? a.hx : a.hz, d = along ? a.hz : a.hx;
            V axis = along ? V{1., 0., 0.} : V{0., 0., 1.};
            constexpr double pitch = 8. / 3.;
            double start = c.Dot(axis) - w, end = start + 2. * w;
            // The parking shader uses the absolute 8/3 metre grid.
            for (double at = std::ceil(start / pitch) * pitch; at <= end; at += pitch)
                slab(c + axis * (at - c.Dot(axis)), axis, std::max(.056, .389 / px), d * .842,
                     ink({.941f, .901f, .799f, 1.f}, near * .71));
        }
    };
    auto plan = [&](const CityPage& page, const Quarter& block, V centre) {
        if (page.garden(block.cell))
            garden(Pocket(page, block));
        auto roads = page.edges(block.cell);
        struct Entry {
            V p, outward;
            double half;
        };
        Entry doors[4];
        if (blockDetail > .002) {
            for (int side = 0; side < 4; ++side) {
                auto n = Pocket::outward(side);
                if (roads & (1u << side))
                    slab(centre + n * 44., n, 1.19, 44., curb);
                if (near > .015 && block.verge && (roads & (1u << side))) {
                    Verge v(block, centre, side);
                    for (int i = 0; i < Verge::count; ++i) {
                        if (v.trees & (1u << i)) {
                            double h, t, yaw;
                            int kind;
                            V p = v.tree(i, h, t, yaw, kind);
                            crown(p, h, t, kind);
                        }
                    }
                }
                if ((side & 1) && (block.courts & (1u << side))) {
                    Greenway way(page, block.cell, side);
                    slab(way.centre, way.tangent, 46., 4.15,
                         ink({.217f, .536f, .359f, 1.f}, blockDetail * .63));
                    if (near > .015)
                        for (int i = 0; i < Greenway::count; ++i) {
                            double h, t, yaw;
                            int kind;
                            V p = way.tree(i, h, kind, t, yaw);
                            if (h > 0.)
                                crown(p, h, t, kind);
                        }
                    V start = project(way.path(-46.));
                    for (int k = 1; k <= 12; ++k) {
                        V end = project(way.path(-46. + 92. * k / 12.));
                        mapStroke(start, end, std::max(1.1, 2.36 * px), path, pane);
                        start = end;
                    }
                }
            }
            for (int i = 0; i < 4; ++i)
                if (block.plots[i].storeys) {
                    Forecourt access(block, i, roads);
                    frontage(centre, access);
                    if (near > .01)
                        doors[i] = {centre + access.door + access.outward * .514, access.outward,
                                    access.aisle * .51};
                }
        }
        for (int k = 0; k < 4; ++k) {
            const auto& b = block.plots[k];
            if (!b.storeys)
                continue;
            const V p = centre + V{double(b.x), 0., double(b.z)};
            const double x = b.width * .5, z = b.depth * .5;
            auto q = project(p);
            if (q.x < -(x + 4.) * px || q.x > pane + (x + 4.) * px || q.y < top - (z + 4.) * px ||
                q.y > bottom + (z + 4.) * px)
                continue;
            auto body =
                b.layer >= 2 && b.layer < 4 ? Color{.724f, .582f, .445f, 1.f} : Color{.456f, .601f, .637f, 1.f};
            if (blockDetail <= .002) {
                fill(p, x, z, ink(body, b.layer >= 2 && b.layer < 4 ? .591 : .656));
                continue;
            }
            auto lot = block.lot(centre, k);
            // Height cue is a fixed cartographic shadow. The registered
            // footprint never moves with time of day or camera heading.
            double shift = std::min(3.45, .182 * lot.size.y);
            fill(p + V{shift * .514, 0., shift}, x, z, dark);
            auto roof = body;
            if (lot.roof.form != RoofSpec::Level) {
                constexpr Color palette[] = {{.777f, .538f, .439f, 1.f}, {.374f, .487f, .562f, 1.f},
                                             {.759f, .682f, .526f, 1.f}, {.567f, .594f, .591f, 1.f},
                                             {.353f, .521f, .638f, 1.f}, {.669f, .456f, .367f, 1.f},
                                             {.364f, .559f, .516f, 1.f}, {.682f, .715f, .687f, 1.f}};
                roof = palette[lot.roof.finish];
            }
            double mix = blockDetail * .81;
            body.r += float((roof.r - body.r) * mix);
            body.g += float((roof.g - body.g) * mix);
            body.b += float((roof.b - body.b) * mix);
            fill(p, x, z, ink(body, .656 + .206 * blockDetail));
            double hair = std::max(.078, .423 / px);
            fill(p - V{0., 0., z - hair}, x, hair, path);
            fill(p - V{x - hair, 0., 0.}, hair, z, path);
            if (lot.roof.form != RoofSpec::Level) {
                RoofFrame profile(lot);
                V ridge = profile.turned ? V{0., 0., 1.} : V{1., 0., 0.};
                V across = profile.turned ? V{-1., 0., 0.} : V{0., 0., 1.};
                double end = profile.span * .5 - .36;
                double run = profile.bays == 1 ? profile.run - .38 : profile.run;
                for (int i = 0; i < profile.bays; ++i) {
                    auto c = p + across * profile.centre(i);
                    slab(c + across * (run * .5), ridge, end, run * .5,
                         ink({.071f, .116f, .162f, 1.f}, blockDetail * .248));
                    if (near > .012)
                        slab(c, ridge, end * (profile.hip ? .51 : .967), hair * .85,
                             ink({.903f, .926f, .893f, 1.f}, near * .707));
                }
            } else {
                auto mass = structure(lot);
                for (int i = 1; i < mass.count(); ++i) {
                    auto& a = mass.masses[i];
                    fill(p + a.base, .5 * a.size.x, .5 * a.size.z,
                         ink({.729f, .795f, .802f, 1.f}, blockDetail * .472));
                }
                if (RoofDock::candidate(lot)) {
                    RoofDock dock(lot, mass);
                    if (dock.id >= 0) {
                        V c = project(p + dock.deck);
                        double radius = std::max(3.55, RoofDock::half * px * .886);
                        if (fits(c, radius + 2.)) {
                            dot(c.x, c.y, radius, dark, 16);
                            circle(c.x, c.y, radius, ink({.467f, .964f, .823f, 1.f}, blockDetail * .959), 1.56,
                                   18);
                            if (radius >= 10.)
                                text(std::to_string(RoofDock::number(dock.id)), c.x, c.y,
                                     std::min(15., radius * 1.09), palette::white, .5);
                        }
                        if (near > .01)
                            for (int j = -1; j <= 1; ++j)
                                fill(p + dock.bank + V{0., 0., j * RoofDock::spacing}, .5 * RoofDock::width,
                                     .5 * RoofDock::depth, dark);
                    }
                }
            }
            if (near > .01) {
                const auto& d = doors[k];
                slab(d.p, d.outward, .514, d.half, ink({.967f, .837f, .556f, 1.f}, near * .939));
            }
        }
    };
    // Visit only the grid cells overlapping this clipped viewport. This
    // avoids walking every block in a 3 km page at the tightest zoom.
    auto cell = [](double d) { return std::clamp(int(std::floor(d / CityPage::step)), 0, CityPage::columns); };
    for (auto& page : streets.blocks) {
        V base = origin - page->corner;
        int x0 = cell(base.x - cx / px - 9.), x1 = cell(base.x + (pane - cx) / px + 9.) + 1;
        int z0 = cell(base.z + (top - cy) / px - 9.), z1 = cell(base.z + (bottom - cy) / px + 9.) + 1;
        for (int z = z0; z < std::min(CityPage::columns, z1); ++z)
            for (int x = x0; x < std::min(CityPage::columns, x1); ++x) {
                int bin = x + z * CityPage::columns;
                if (auto b = page->at(bin))
                    plan(*page, *b, page->origin(bin));
                else if (page->park(bin)) {
                    Parkland grove(*page, bin);
                    fill(grove.origin, 44., 44., ink({.186f, .427f, .318f, 1.f}, .728));
                    if (blockDetail > .02)
                        for (int face = 0; face < 4; ++face)
                            if (grove.roads & (1u << face)) {
                                int steps = grove.kind == Parkland::Avenue ? 1 : near > .012 ? 11 : 4;
                                V a = project(grove.path(face, 0.));
                                for (int n = 1; n <= steps; ++n) {
                                    V b = project(grove.path(face, double(n) / steps));
                                    // Width is measured across the grid axis in
                                    // the paving atlas. Share the two cross-section
                                    // vertices at each bend to avoid wedge gaps.
                                    double thickness = std::max(1., 2. * px * grove.width);
                                    double h = .5 * (thickness + 1. / scale);
                                    if (fits(a, h) && fits(b, h)) {
                                        double u = face < 2 ? 0. : h, v = face < 2 ? h : 0.;
                                        float tag = -.99f + float(std::min(20., h * scale)) * .001f;
                                        Point l{float(a.x + u), float(a.y + v), tag, 1, path};
                                        Point r{float(a.x - u), float(a.y - v), tag, -1, path};
                                        Point s{float(b.x - u), float(b.y - v), tag, -1, path};
                                        Point t{float(b.x + u), float(b.y + v), tag, 1, path};
                                        points.insert(points.end(), {l, r, s, s, t, l});
                                    } else
                                        mapStroke(a, b, thickness, path, pane);
                                    a = b;
                                }
                                if (near > .11) {
                                    Parkland::Rest seat;
                                    if (grove.rest(face, seat)) {
                                        mapStroke(project(seat.p - seat.u * .92),
                                                  project(seat.p + seat.u * .92), std::max(1., px * .713), dark,
                                                  pane);
                                    }
                                }
                            }
                    if (near > .01) {
                        V q = project(grove.origin + grove.square);
                        double r = px * grove.radius + 1.;
                        if (fits(q, r))
                            tile(q.x - r, q.y - r, 2 * r, 2 * r, path, -.9f, -.985f, .8f, .95f);
                    }
                    if (near > .012)
                        for (int j = 0; j < Parkland::count; ++j)
                            for (int i = 0; i < Parkland::count; ++i) {
                                Parkland::Tree t;
                                if (grove.tree(i, j, t) && t.ground())
                                    crown(t.p, t.h, t.tone, t.type);
                            }
                }
            }
    }
    if (blockDetail <= .002)
        return false;
    auto street = ink({.563f, .717f, .724f, 1.f}, .624 + .269 * blockDetail);
    for (const auto& link : streets.local) {
        V v = link.b - link.a;
        V p = (link.a + link.b) * .5;
        double d = std::abs(v.x) + std::abs(v.z);
        slab(p, v, d * .5 + link.width, link.width, street);
    }
    if (near <= .01)
        return true;
    // Reuse the exact corner connectivity and right-of-way bits from the
    // surface shader. Only the nearest 96 m grid of cells receives paint.
    auto spacing = CityPage::step;
    V centre{std::round(origin.x / spacing) * spacing, 0.,
             std::round((origin.z - townOffset) / spacing) * spacing + townOffset};
    Junctions nodes;
    for (auto& page : streets.blocks)
        nodes.project(*page, centre);
    nodes.markings(centre);
    const auto white = ink({.959f, .958f, .893f, 1.f}, .706 * near);
    const auto stripe = ink({.988f, .907f, .754f, 1.f}, .79 * near);
    for (int z = 0; z < nodes.side; ++z)
        for (int x = 0; x < nodes.side; ++x) {
            auto signs = nodes.grid[z * nodes.side + x];
            if (!signs[0])
                continue;
            auto p = centre + V{(x - nodes.side / 2) * spacing, 0., (z - nodes.side / 2) * spacing};
            V q = project(p);
            if (q.x < -50. * px || q.x > pane + 50. * px || q.y < top - 50. * px || q.y > bottom + 50. * px)
                continue;
            for (int j = 0; j < 4; ++j)
                if (signs[0] & (1u << j)) {
                    V n = Pocket::outward(j);
                    V side = V{n.z, 0., -n.x};
                    bool through = signs[1] & (j < 2 ? 1 : 2), cross = signs[1] & 8,
                         stop = (signs[1] & 4) && (cross || !through);
                    if (cross) {
                        for (int i = -3; i <= 3; ++i)
                            slab(p + n * 6.06 + side * (.774 * i), n, 1.537, .216, white);
                    }
                    if (stop)
                        slab(p + n * (cross ? 8.68 : 5.44) + side * 1.419, n, std::max(.167, .349 / px), 1.285,
                             white);
                    if (through || stop) {
                        double half = std::max(.062, .316 / px);
                        double start = stop ? (cross ? 8.68 : 5.44) : 5.44;
                        if (stop)
                            slab(p + n * (start + 3.075), n, 3.075, half, stripe);
                        if (through)
                            for (int k = stop ? 3 : 1; k < 8; ++k)
                                slab(p + n * (k * 6.4), n, 1.19, half, stripe);
                    }
                }
        }
    return true;
}

void Hud::roadChart(V origin, double span, double cx, double cy, double pane, const Display& ui, const Game& g,
                    double morph, double globeRadius, V east, V north, V front) {
    const auto& trip = ui.road;
    if (span >= 2250000. && !trip.active())
        return;
    const double pixel = height / span, margin = span * .29;
    const double visible = std::hypot(std::max(cx, pane - cx), std::max(cy, height - cy)) / pixel;
    const double range = std::min(21900., std::max(570., visible + margin));
    auto project = [&](V p) { return V(cx + (p.x - origin.x) * pixel, cy + (p.z - origin.z) * pixel, 0.); };

    if (span > 17800.) {
        auto projection = [&](V p, V n) {
            V globe(cx + globeRadius * n.Dot(east), cy - globeRadius * n.Dot(north), n.Dot(front));
            auto local = project(p);
            local.z = 1.;
            return mix(globe, local, morph);
        };
        // Only project retained samples. Reuse this buffer for label
        // placement and both strokes of the route, including the zoom blend.
        routeShape.clear();
        if (trip.active() && trip.lengths.back() * pixel >= 13.) {
            double error = .41 / pixel;
            for (const auto& q : trip.outline)
                if (q.error >= error)
                    routeShape.push_back(projection(trip.line[q.point], {q.globe.x, q.globe.y, q.globe.z}));
        }
        // Cache normals, not city pages or meshes. Place the largest centres
        // first and keep room for the crosshair, compass and route callouts.
        if (span < 2250000. || (trip.active() && span < 9400000.)) {
            struct Key {
                int id;
                F normal;
            };
            static const auto marks = [] {
                std::vector<Key> out;
                const auto& data = townSites();
                out.reserve(data.size());
                for (size_t i = 0; i < data.size(); ++i)
                    out.push_back({int(i), floats(data[i].location.normal())});
                std::stable_sort(out.begin(), out.end(),
                                 [&](const Key& a, const Key& b) { return data[a.id].rank > data[b.id].rank; });
                return out;
            }();
            struct Box {
                double l, t, r, b;
                bool overlaps(Box o) const { return l <= o.r && r >= o.l && t <= o.b && b >= o.t; }
            };
            std::array<Box, 26> occupied;
            int count = 0;
            auto avoid = [&](double x, double y, double w, double h) {
                occupied[count++] = {x - w, y - h, x + w, y + h};
            };
            avoid(cx, cy, 19., 18.);
            avoid(pane - 50., 128., 36., 36.);
            avoid(92., height - 106., 83., 37.);
            V player = projection(g.active().pos, g.location().normal());
            if (player.z > 0.) {
                avoid(player.x, player.y, 18., 18.);
                avoid(player.x + (player.x + 164. < pane ? 93. : -93.),
                      player.y + (player.y > 153. ? -37. : 37.), 63., 20.);
            }
            if (trip.active()) {
                V q = trip.line.back();
                auto d = projection(q, geography(q).normal());
                if (d.z > 0.)
                    avoid(d.x, d.y, 13. + measure(trip.destination, 15.) * .5, 37.);
            }
            int rank = span > 3400000.   ? 13
                       : span > 2250000. ? 12
                       : span > 1400000. ? 10
                       : span > 710000.  ? 8
                       : span > 360000.  ? 5
                                         : 0;
            for (const auto& mark : marks) {
                const auto& place = townSites()[mark.id];
                if (place.rank < rank || count == int(occupied.size()))
                    break;
                auto n = mark.normal;
                if (morph == 1. &&
                    (std::abs(place.pos.x - origin.x) > visible || std::abs(place.pos.z - origin.z) > visible))
                    continue;
                auto p = projection(place.pos, {n.x, n.y, n.z});
                if (p.z <= 0. || p.x < 13. || p.x > pane - 13. || p.y < 95. || p.y > height - 83.)
                    continue;
                if (flat(place.pos, g.active().pos) * pixel < 24. ||
                    (trip.active() && flat(place.pos, trip.line.back()) < 1700.))
                    continue;
                auto name = placeName(place);
                const double size = place.rank >= 13 ? 16. : 14.;
                double w = measure(name, size);
                if (w > 148. || name.empty())
                    continue;
                Box box;
                double x = 0.;
                for (double dir : {1., -1.}) {
                    double left = p.x + (dir > 0. ? 10. : -10. - w);
                    if (left < 7. || left + w > pane - 7.)
                        continue;
                    Box area{std::min(p.x, left) - 9., p.y - 16., std::max(p.x, left + w) + 9., p.y + 16.};
                    if (std::any_of(occupied.begin(), occupied.begin() + count,
                                    [&](Box b) { return b.overlaps(area); }))
                        continue;
                    Box letters{left - 4., p.y - 12., left + w + 4., p.y + 12.};
                    bool cross = false;
                    for (size_t i = 1; i < routeShape.size(); ++i) {
                        V a = routeShape[i - 1], b = routeShape[i];
                        if (a.z > 0. && b.z > 0. &&
                            letters.overlaps({std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x),
                                              std::max(a.y, b.y)})) {
                            cross = true;
                            break;
                        }
                    }
                    if (!cross) {
                        box = area;
                        x = left;
                        break;
                    }
                }
                if (!x)
                    continue;
                occupied[count++] = box;
                bool hot = false;
                if (ui.roadMode(g) && !ui.search) {
                    hot = hotspot(box.l, box.t, box.r - box.l, 32., townPin + int(ui.roadPins.size()));
                    ui.roadPins.push_back(place.pos);
                }
                if (hot)
                    tile(box.l, box.t + 3., box.r - box.l, 26., palette::selected);
                dot(p.x, p.y, hot ? 6.5 : 5., palette::panel);
                dot(p.x, p.y, hot ? 4. : 2.7, hot ? palette::ice : palette::amber);
                for (V d : {V{1., 1., 0.}, V{-1., 1., 0.}, V{0., -1., 0.}})
                    text(name, x + d.x, p.y + d.y, size, palette::glass);
                text(name, x, p.y, size, hot ? palette::ice : palette::white);
            }
        }
        if (routeShape.empty())
            return;
        for (double width : {6.5, 3.3})
            for (size_t i = 1; i < routeShape.size(); ++i) {
                V a = routeShape[i - 1], b = routeShape[i];
                if (a.z <= 0. || b.z <= 0.)
                    continue;
                V d = b - a;
                V over = d * std::min(.42, width * .25 / std::max(.01, std::hypot(d.x, d.y)));
                mapStroke(a - over, b + over, width, width > 4. ? palette::panel : palette::ice, pane);
            }
        V dest = routeShape.back();
        if (dest.z > 0. && dest.x > 13. && dest.x < pane - 13. && dest.y > 78. && dest.y < height - 70.) {
            dot(dest.x, dest.y, 11., palette::panel);
            circle(dest.x, dest.y, 8.5, palette::ice, 2.75);
            dot(dest.x, dest.y, 4., palette::white);
            double w = measure(trip.destination, 15.);
            if (w < pane - 40.) {
                double x = std::clamp(dest.x, 17. + w * .5, pane - 17. - w * .5);
                double y = dest.y > 102. ? dest.y - 26. : dest.y + 26.;
                tile(x - w * .5 - 6., y - 11., w + 12., 22., palette::panel);
                text(trip.destination, x, y, 15., palette::ice, .5);
            }
        }
        return;
    }
    const double cover = std::min(visible, 21780.);
    if (chartJob.valid() &&
        (synchronous || chartJob.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready))
        streets = chartJob.get();
    if (!chartJob.valid() && ((span < 9950. && !streets.detailed) || streets.range < cover + 28. ||
                              streets.range > range * 1.89 || streets.error * pixel > .53 ||
                              flat(streets.centre, origin) > std::max(39., streets.range - cover - 7.))) {
        // Keep the previous roads registered to the terrain as the player
        // pans. Only a single, immutable request can be in flight.
        auto prepare = [origin, range, span, error = .31 / pixel]() {
            auto net = roadNetwork(origin, range + 20.);
            DistrictChart next;
            next.centre = origin;
            next.range = range;
            next.error = error;
            next.roads = mapLines(net, origin, range + 20., error);
            if (span < 10200.) {
                next.detailed = true;
                next.blocks = cityPages(origin, range + 82.);
                for (auto& page : next.blocks)
                    page->frontages(next.local);
                next.bakeLots();
            }
            for (auto& t : net.towns)
                if (flat(origin, t.p) < range + maxTownRadius + fringeWidth)
                    next.areas.push_back(t);
            return next;
        };
        if (synchronous)
            streets = prepare();
        else
            chartJob = std::async(std::launch::async, prepare);
    }
    if (streets.inverse > 0. && span > 1650. && span < 9950.) {
        constexpr int n = DistrictChart::edge;
        glActiveTexture(GL_TEXTURE15);
        if (!streets.lots.empty()) {
            if (!lotMap)
                lotMap = texture(GL_R8, GL_UNSIGNED_BYTE, GL_RED, n, n, streets.lots.data(), false, false);
            else {
                glBindTexture(GL_TEXTURE_2D, lotMap);
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, n, n, GL_RED, GL_UNSIGNED_BYTE, streets.lots.data());
            }
            std::vector<uint8_t>().swap(streets.lots);
        } else
            glBindTexture(GL_TEXTURE_2D, lotMap);
        V shift = streets.centre - origin;
        chart.set("lotGrid", V{shift.x, shift.z, streets.inverse});
    }
    const double opacity = 1. - smooth((span - 12400.) / 5400.);
    auto tint = [=](Color c, double alpha) {
        c.a = float(opacity * alpha);
        return c;
    };
    auto stroke = [&](V from, V to, double thick, Color color) {
        mapStroke(project(from), project(to), thick, color, pane);
    };
    if (span < 9950.) {
        double close = 1. - smooth((span - 1700.) / 1570.);
        double broad = 1. - smooth((span - 4570.) / 5380.);
        auto lane = tint(Color{.631f, .786f, .795f, 1.f}, (.329 + .296 * close) * broad);
        if (close <= .002 || !neighbourhoodPlan(origin, span, cx, cy, pane))
            for (auto& e : streets.local) {
                V mid = (e.a + e.b) * .5 - origin;
                auto weight = 1. - smooth((std::max(std::abs(mid.x), std::abs(mid.z)) - 4780.) / 1530.);
                double length = std::abs(e.a.x - e.b.x) + std::abs(e.a.z - e.b.z);
                if (span > 3760. && length < 191.)
                    weight *= 1. - smooth((span - 3760.) / 2840.);
                if (weight < .015)
                    continue;
                auto tint = lane;
                tint.a *= float(weight);
                stroke(e.a, e.b, std::max(.84, 2. * pixel * e.width), tint);
            }
    }
    auto terminal = [&](const Berth& b) {
        if (!b.nearby(origin.x, origin.z, visible + 560.))
            return;
        auto edge = tint(Color{.896f, .761f, .543f, 1.f}, .951);
        auto spur = tint(Color{.852f, .776f, .551f, 1.f}, .854);
        auto hull = tint(Color{.497f, .812f, .896f, 1.f}, .864);
        if (span < 5350.) {
            stroke(b.point(-108., 38.), b.point(108., 38.), std::max(2., 76. * pixel),
                   tint(Color{.423f, .466f, .485f, 1.f}, .87));
            stroke(b.point(-108., 0.), b.point(108., 0.), std::max(1.24, 1.17 * pixel), edge);
            if (b.reciprocal > 0.)
                stroke(b.start, b.end, std::max(1.23, 7.22 * pixel), spur);
            if (span < 1740.) {
                stroke(b.point(b.shipX - 72., b.shipZ), b.point(b.shipX + 71., b.shipZ), 22.4 * pixel, hull);
                stroke(b.point(b.tugX - 16., b.tugZ), b.point(b.tugX + 15., b.tugZ), 11.8 * pixel, hull);
                for (int i = 0; i < b.cranes(); ++i)
                    stroke(b.point(b.gantry(i), -47.), b.point(b.gantry(i), 49.), 6.17 * pixel, edge);
                for (int bay = 0; bay < 6; ++bay)
                    for (int row = 0; row < 3; ++row) {
                        for (int col = 0; col < 4; ++col) {
                            if (!b.storage(bay, row, col))
                                continue;
                            auto p = b.point(b.yardX(bay, col), b.yardZ(row));
                            stroke(p - b.u * 2.63, p + b.u * 2.63, 5.79 * pixel, spur);
                        }
                    }
            }
        }
        if (b.port < 0 && span < 5350.) {
            for (int side : {-1, 1}) {
                auto road = Esplanade::route(side);
                for (int j = 1; j < int(road.size()); ++j)
                    stroke(road[j - 1], road[j], std::max(1.23, 2. * Esplanade::half * pixel), spur);
            }
        }
        {
            V p = project(b.port >= 0 ? b.point(0., 32.) : Esplanade::cargo());
            if (p.x < 16. || p.x > pane - 16. || p.y < 81. || p.y > height - 72.)
                return;
            bool hot = false;
            bool close = span < 1430.;
            if (opacity > .18 && ui.roadMode(g) && !ui.search) {
                hot = hotspot(p.x - 17., p.y - 17., 34., 34., townPin + int(ui.roadPins.size()));
                ui.roadPins.push_back(b.port >= 0 ? b.start : Esplanade::cargo());
            }
            if (hot) {
                auto label = b.port < 0 ? "西岸货运港" : placeName(townSites()[b.place]) + "港区";
                auto w = measure(label, 14.);
                double x = std::clamp(p.x, 10. + w * .5, std::max(10. + w * .5, pane - 10. - w * .5));
                double y = p.y < 111. ? p.y + 26. : p.y - 26.;
                tile(x - w * .5 - 6., y - 11., w + 12., 22., palette::selected);
                text(label, x, y, 14., palette::ice, .5);
                hull = palette::ice;
            }
            dot(p.x, p.y, hot ? 13. : close ? 10.8 : 8.3, palette::panel);
            if (hot || close)
                circle(p.x, p.y, hot ? 11.7 : 9.5, hull, hot ? 1.65 : 1.1, 24);
            circle(p.x, p.y - 3.1, 1.47, hull, 1.36, 10);
            line(p.x, p.y - 1.8, p.x, p.y + 4.58, 1.4, hull);
            line(p.x - 2.78, p.y - .37, p.x + 2.78, p.y - .37, 1.44, hull);
            for (int sign : {-1, 1})
                line(p.x, p.y + 4.64, p.x + sign * 4.4, p.y + 1.72, 1.55, hull);
        }
    };
    terminal(homeBerth());
    for (auto& b : berths())
        terminal(b);
    // Metres and heading match the ground sampler. Houses disappear before
    // minor streets, then only the regional routes remain.
    if (span < 3300.) {
        // Each footprint is already shared by the city mesh and contacts.
        // Draw the inset and one shaded edge only at walking scale.
        auto footprint = [&](const Parcel& lot, V u, V v, double fade) {
            if (lot.size.x < .18 || lot.size.z < .18)
                return;
            auto stamp = [&](V centre, double w, double depth, Color paint) {
                V run = u * (w * .5);
                stroke(centre - run, centre + run, depth * pixel, paint);
            };
            double w = lot.size.x, d = lot.size.z;
            V p = lot.base;
            if (!lot.floors) {
                if (lot.use == Use::Park) {
                    stamp(p, w, d, tint(Color{.123f, .29f, .239f, 1.f}, .93 * fade));
                    if (pixel > .94 && w > 8. && d > 8.) {
                        auto lane = tint(Color{.498f, .65f, .537f, 1.f}, .38 * fade);
                        V axis = u * (w * .47) + v * (d * .32);
                        stroke(p - axis, p + axis, std::max(.94, 1.13 * pixel), lane);
                    }
                }
                return;
            }
            if (flat(p, origin) > visible + .5 * std::hypot(w, d))
                return;
            double h = saturate(lot.size.y / 74.);
            float value = float(.059 * h + .012 * ((lot.id >> 2) & 3));
            Color roof = lot.use == Use::Works      ? Color{.34f, .309f, .269f, 1.f}
                         : lot.use == Use::Business ? Color{.238f, .327f, .395f, 1.f}
                                                    : Color{.211f, .301f, .345f, 1.f};
            roof.r += value;
            roof.g += value;
            roof.b += value;
            bool detail = pixel > .95 && std::min(w, d) * pixel > 11.;
            if (detail) {
                V shade = V{.51, 0., .86} * std::min(9. / pixel, .49 + lot.size.y * .065);
                stamp(p + shade, w + .32, d + .31, tint(Color{.015f, .031f, .048f, 1.f}, fade * .76));
            }
            stamp(p, w, d, tint(roof, fade * .962));
            if (!detail)
                return;
            double a = std::min(.47, 1.12 / pixel);
            auto rim = tint(Color{.671f, .813f, .845f, 1.f}, fade * .51);
            stamp(p - v * ((d - a) * .5), w, a, rim);
            V edge = p - u * ((w - a) * .5);
            stroke(edge - v * (d * .5), edge + v * (d * .5), a * pixel, rim);
            if (pixel < 1.9 || std::min(w, d) < 6.1)
                return;
            Color dark = tint(Color{.105f, .158f, .202f, 1.f}, fade * .58);
            if (lot.roof.form == RoofSpec::Level) {
                if (lot.floors > 3) {
                    auto box = p + u * (w * .211) - v * (d * .145);
                    double rw = std::min(5., w * .3), rd = std::min(4., d * .23);
                    stamp(box + v * .51, rw, rd, dark);
                    stamp(box, rw, rd, tint(Color{.54f, .64f, .671f, 1.f}, fade * .58));
                    if (d > 16. && w > 18.)
                        stamp(p - u * (w * .22) + v * (d * .21), w * .23, 1.31, dark);
                }
            } else {
                bool axis = lot.roof.turned;
                V run = axis ? v : u;
                V e = run * ((axis ? d : w) * .42);
                stroke(p - e, p + e, std::max(.71, .179 * pixel), dark);
            }
        };
        for (const auto& town : streets.areas) {
            V off = town.local(origin);
            if (std::abs(off.x) > town.halfX() + visible + fringeWidth ||
                std::abs(off.z) > town.halfZ() + visible + fringeWidth)
                continue;
            if (residential(town)) {
                auto outskirts = suburbs(town);
                auto road = tint(Color{.648f, .818f, .795f, 1.f}, .60 * (1. - smooth((span - 1960.) / 1340.)));
                for (auto& s : outskirts->streets)
                    for (size_t k = 1; k < s.path.size(); ++k)
                        if (flat(s.path[k], origin) < visible + 24.)
                            stroke(s.path[k - 1], s.path[k], std::max(.79, laneWidth * 2. * pixel), road);
                if (span < 1830.)
                    for (auto& g : outskirts->plots) {
                        const auto& lot = g.lot;
                        if (flat(lot.base, origin) > visible + 24.)
                            continue;
                        footprint(lot, g.u, V{-g.u.z, 0., g.u.x}, 1. - smooth((span - 1030.) / 800.));
                    }
            }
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
                        for (int k = 0; k < parcels.count; ++k)
                            footprint(parcels.lots[k], town.u, town.v, fade);
                    }
                    auto street = [&](V a, V b, double half) {
                        auto color =
                            tint(Color{.378f, .482f, .503f, 1.f}, .96 * (1. - smooth((span - 1960.) / 1340.)));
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
        if (flat(town.p, origin) < visible + maxTownRadius + 80.) {
            const auto main = tint(Color{.635f, .544f, .393f, 1.f}, .976);
            stroke(town.point(-town.halfX(), 0.), town.point(town.halfX(), 0.), std::max(1.15, 9.68 * pixel),
                   main);
            if (town.avenue.pairs <= 1 || pixel < .092) {
                stroke(town.point(0., -town.halfZ()), town.point(0., town.halfZ()),
                       std::max(1.15, 2. * town.mainWidth() * pixel), main);
            } else {
                auto divider = tint(Color{.088f, .164f, .191f, 1.f}, .91);
                auto marking = tint(Color{1.f, .873f, .682f, 1.f}, .64);
                V local = town.local(origin);
                for (int j = -town.nz; j < town.nz; ++j) {
                    double from = town.zStreet(j), to = town.zStreet(j + 1);
                    int lanes = town.avenue.lanes(j);
                    if (to < local.z - visible - 24. || from > local.z + visible + 24. ||
                        std::abs(local.x) > visible + 24.)
                        continue;
                    stroke(town.point(0., from), town.point(0., to),
                           std::max(1.15, 2. * pixel * town.mainWidth(j)), main);
                    if (lanes < 2 || pixel < .266)
                        continue;
                    from += j ? 3.67 : 4.92;
                    to -= j == -1 ? 4.92 : 3.67;
                    stroke(town.point(0., from), town.point(0., to), std::max(1., 1.41 * pixel), divider);
                    if (pixel > .773)
                        for (int k = 1; k < lanes; k++)
                            for (int side : {-1, 1}) {
                                double delta = side * (Avenue::median + Avenue::pitch * k);
                                if (pixel < 1.69)
                                    stroke(town.point(delta, from), town.point(delta, to), .61, marking);
                                else
                                    for (double h = from + 2.; h < to - 3.; h += 8.)
                                        stroke(town.point(delta, h), town.point(delta, h + 3.),
                                               std::clamp(.17 * pixel, .72, 1.7), marking);
                            }
                    if (pixel > 1.37) {
                        double r = town.mainWidth(j) - .57;
                        for (double side : {-1., 1.}) {
                            auto a = town.point(side * r, from), b = town.point(side * r, to);
                            stroke(a, b, std::clamp(.196 * pixel, .71, 1.84), marking);
                            double x = Avenue::offset(lanes - 1) * side;
                            for (double c = from + 19.; c < to - 10.; c += 39.) {
                                V centre = town.point(x, c);
                                double scale = std::clamp(4. / pixel, .92, 1.79);
                                V dir = town.v * (-side * scale), right = town.u * scale;
                                V tip = centre + dir * 1.72;
                                for (double s : {-1., 1.})
                                    stroke(centre + right * (s * .96), tip, std::clamp(.41 * pixel, 1., 2.7),
                                           marking);
                                stroke(centre - dir * 1.79, tip, std::clamp(.4 * pixel, 1., 2.7), marking);
                            }
                        }
                    }
                }
            }
        }
    }
    for (auto& lane : streets.roads) {
        auto color = tint(Color{.993f, .756f, .431f, 1.f}, lane.width > 5.4 ? .92 : .748);
        V tail = unit(lane.b - lane.a) * std::min(1., .5 / pixel);
        stroke(lane.a - tail, lane.b + tail, std::max(lane.width > 5.4 ? 1.84 : 1.23, lane.width * 2. * pixel),
               color);
    }
    if (trip.active()) {
        for (double w : {6.5, 3.3}) {
            auto draw = [&](int a, int b) {
                for (int i = a + 1; i <= b; ++i)
                    stroke(trip.line[i - 1], trip.line[i], w, w > 4. ? palette::panel : palette::ice);
            };
            if (trip.bounds.empty())
                draw(0, int(trip.line.size()) - 1);
            const double range2 = (visible + 18.) * (visible + 18.);
            auto detail = [&](int first, int end) {
                for (int i = first; i < end; ++i)
                    if (trip.bounds[i].distance2(origin) < range2)
                        draw(trip.bounds[i].a, trip.bounds[i].b);
            };
            if (trip.sections.empty())
                detail(0, int(trip.bounds.size()));
            else
                for (const auto& section : trip.sections)
                    if (section.distance2(origin) < range2)
                        detail(section.a, section.b);
        }
        V dest = project(trip.line.back());
        if (trip.pinned) {
            V pin = project(trip.pin);
            V to = pin - dest;
            double px = std::hypot(to.x, to.y);
            if (px > 13. && pin.x > 14. && pin.x < pane - 14. && pin.y > 79. && pin.y < height - 70.) {
                for (double dx = 9.; dx + 3. < px - 6.; dx += 7.)
                    mapStroke(dest + to * (dx / px), dest + to * ((dx + 3.) / px), 1.64, palette::amber, pane);
                diamond(pin.x, pin.y, 8., palette::panel);
                diamond(pin.x, pin.y, 5., palette::amber);
            }
        }
        if (dest.x > 13. && dest.x < pane - 13. && dest.y > 79. && dest.y < height - 70.) {
            dot(dest.x, dest.y, 11., palette::panel);
            circle(dest.x, dest.y, 8.5, palette::ice, 2.75);
            dot(dest.x, dest.y, 4., palette::white);
        }
    }
    if (span < 585.)
        return;
    for (auto& town : streets.areas) {
        V p = project(town.p);
        if (p.x < 62. || p.y < 102. || p.x > pane - 62. || p.y > height - 79.)
            continue;
        auto s = townLabel(town);
        const bool here = flat(town.p, g.active().pos) * pixel < 37.;
        const bool dest = trip.active() && flat(town.p, trip.line.back()) < 1.;
        if (s.empty() && span < 1850. && !dest)
            continue;
        if (s.size() > 26)
            s.clear();
        bool hot = false;
        if (!here && opacity > .18 && ui.roadMode(g) && !ui.search) {
            double w = std::max(26., measure(s, 14.) + 12.);
            hot = hotspot(p.x - w * .5, p.y - 34., w, 44., townPin + int(ui.roadPins.size()));
            ui.roadPins.push_back(town.p);
        }
        if (!dest) {
            dot(p.x, p.y, hot ? 8. : 4.9, palette::panel);
            dot(p.x, p.y, hot ? 5. : 3.06, tint(hot ? palette::ice : palette::amber, .95));
        }
        if (here)
            continue;
        if (s.empty() && (hot || dest))
            s = "街区 " + std::to_string(1000 + town.seed % 9000);
        if (s.empty())
            continue;
        auto w = measure(s, 14.);
        if (p.x - w * .5 < 9. || p.x + w * .5 > pane - 9.)
            continue;
        tile(p.x - w * .5 - 6., p.y - 34., w + 12., 22., tint(hot ? palette::selected : palette::panel, .88));
        text(s, p.x, p.y - 23., 14., tint(hot || dest ? palette::ice : palette::white, .98), .5);
    }
}
void Hud::roadCue(const Game& g, const RoadPlan& trip, const RoadCue& cue) {
    using namespace palette;
    auto distance = [](double m) {
        char s[32];
        if (m >= 995.)
            std::snprintf(s, sizeof s, "%.1f km", m * .001);
        else
            std::snprintf(s, sizeof s, "%.0f m", std::max(0., m));
        return std::string(s);
    };
    auto& p = g.active();
    double x = 32., y = 25.;
    bool missed = cue.off > (trip.trail ? 9. : 22.) && !cue.arrived;
    double guideDistance = trip.trail ? cue.remaining : cue.distance;
    bool wrong = !trip.trail && !missed && cue.reverse && !cue.arrived;
    bool turn = !trip.trail && cue.angle && cue.distance < 560. && !wrong && !missed;
    bool warn =
        turn &&
        cue.distance < 25. + std::max(0., (g.velocity * g.velocity - cue.curveSpeed * cue.curveSpeed) / 5.3);
    Color c = wrong || missed || warn ? amber : ice;
    auto title = trip.destination;
    while (title.size() > 6 && measure(title, 15.) > 129.) {
        do
            title.pop_back();
        while (!title.empty() && (uint8_t(title.back()) & 192) == 128);
        if (!title.empty() && uint8_t(title.back()) >= 192)
            title.pop_back();
    }
    if (title != trip.destination)
        title += "...";
    haze(x + 91., y + 37., 270., 114., .96);
    haze(x + 63., y + 35., 147., 93., .72);
    double centre = x + 25., mid = y + 31.;
    circle(centre, mid, 24.7, fade(white, .29), 1.45, 40);
    arc(centre, mid, 24.7, -pi * .5, 2. * pi * saturate(1. - guideDistance / 175.), 2.7, c);
    auto trace = [&](double u, double v, double a, double b) {
        line(centre + u, mid + v, centre + a, mid + b, 3.4, c);
    };
    if (cue.arrived) {
        circle(centre, mid, 17., c, 1.7);
        trace(-9., 0., -3., 7.);
        trace(-3., 7., 10., -7.);
    } else if (wrong) {
        trace(-10., 17., -10., -5.);
        for (int k = 0; k < 13; ++k) {
            double a = pi * k / 13., b = pi * (k + 1) / 13.;
            trace(-10 * cos(a), -5. - 10 * sin(a), -10 * cos(b), -5. - 10 * sin(b));
        }
        trace(10., -5., 10., 8.);
        for (int s : {-1, 1})
            trace(10., 10., 10. + s * 7., 2.);
    } else {
        double angle =
            missed ? wrap(azimuth(cue.closest - p.pos) - p.yaw)
            : trip.trail
                ? wrap(azimuth(trip.sample(cue.progress + std::clamp(std::abs(g.velocity) * 1.7, 7., 24.)) -
                               p.pos) -
                       p.yaw)
            : turn ? std::copysign(std::clamp(std::abs(cue.angle), .77, pi * .51), cue.angle)
                   : 0.;
        double dx = sin(angle), dy = -cos(angle);
        if (!missed && !trip.trail)
            trace(0., 18., 0., 0.);
        if (trip.trail)
            trace(-dx * 14., -dy * 14., 0., 0.);
        trace(0., 0., dx * 18., dy * 18.);
        for (int k : {-1, 1})
            trace(dx * 18., dy * 18., dx * 10. + k * dy * 7., dy * 10. - k * dx * 7.);
    }
    if (trip.trail) {
        auto label1 = cue.arrived ? std::string("到达航点") : distance(missed ? cue.off : guideDistance);
        label(label1, x + 67., y + 17., 21.4, white);
        label(missed ? "偏离路线" : title, x + 67., y + 47., 14., missed ? amber : white);
        return;
    }
    std::string instruction = cue.arrived ? "到达目的地"
                              : missed    ? "返回公路"
                              : wrong     ? "请掉头"
                              : turn      ? (cue.angle > 0. ? "右转" : "左转")
                                          : "沿路前行";
    std::string primary = wrong || cue.arrived ? instruction : distance(missed ? cue.off : cue.distance);
    label(primary, x + 67., y + 17., 21.4, white);
    if (!wrong && !cue.arrived)
        label(instruction, x + 80. + measure(primary, 21.4), y + 18., 15.4, c);
    auto summary = cue.arrived ? title : title + "    " + distance(cue.remaining);
    if (turn && cue.distance < 175.)
        summary = "弯道建议    " + std::to_string(std::max(1, int(cue.curveSpeed * 3.6 / 5.)) * 5) + " km/h";
    label(summary, x + 67., y + 47., 14., warn ? amber : white);
}
} // namespace tide
