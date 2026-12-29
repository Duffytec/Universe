#include "Palette.h"
#include "Suburbs.h"
#include "Quarters.h"
#include "Pocket.h"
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
void Hud::roadChart(V origin, double span, double cx, double cy, double pane, const Display& ui, const Game& g,
                    double morph, double globeRadius, V east, V north, V front) {
    const auto& trip = ui.road;
    if (span >= 2250000. && !trip.active())
        return;
    const double pixel = height / span, margin = span * .29;
    const double visible = std::hypot(std::max(cx, pane - cx), std::max(cy, height - cy)) / pixel;
    const double range = std::min(21900., std::max(570., visible + margin));
    auto project = [&](V p) { return V(cx + (p.x - origin.x) * pixel, cy + (p.z - origin.z) * pixel, 0.); };
    auto screenLine = [&](V a, V b, double thick, Color color) {
        if (std::min(a.x, b.x) > pane || std::max(a.x, b.x) < 0 || std::min(a.y, b.y) > height - 57. ||
            std::max(a.y, b.y) < 67.)
            return;
        double lo = 0., hi = 1.;
        auto clip = [&](double p, double q) {
            if (std::abs(p) < .000001)
                return q >= 0.;
            double t = q / p;
            if (p < 0.)
                lo = std::max(lo, t);
            else
                hi = std::min(hi, t);
            return hi > lo;
        };
        double m = thick * .5;
        if (!clip(a.x - b.x, a.x - m) || !clip(b.x - a.x, pane - m - a.x) || !clip(a.y - b.y, a.y - 63. - m) ||
            !clip(b.y - a.y, height - 57. - m - a.y))
            return;
        V p = mix(a, b, lo), q = mix(a, b, hi);
        line(p.x, p.y, q.x, q.y, thick, color);
    };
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
                screenLine(a - over, b + over, width, width > 4. ? palette::panel : palette::ice);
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
        screenLine(project(from), project(to), thick, color);
    };
    if (span < 9950.) {
        double close = 1. - smooth((span - 1700.) / 1570.);
        double broad = 1. - smooth((span - 4570.) / 5380.);
        auto lane = tint(Color{.631f, .786f, .795f, 1.f}, (.329 + .296 * close) * broad);
        auto residential = tint(Color{.456f, .601f, .637f, 1.f}, .656 * close);
        auto workshop = tint(Color{.724f, .582f, .445f, 1.f}, .591 * close);
        if (close > .002)
            for (auto& page : streets.blocks) {
                for (auto& block : page->blocks) {
                    V centre = page->origin(block.cell);
                    if (std::max(std::abs(centre.x - origin.x), std::abs(centre.z - origin.z)) > visible + 71.)
                        continue;
                    if (page->garden(block.cell)) {
                        const Pocket park(*page, block);
                        const auto path = tint(Color{.803f, .817f, .716f, 1.f}, close * .754);
                        const auto green = tint(Color{.265f, .572f, .415f, 1.f}, close * .821);
                        stroke(park.p - park.side * 9., park.p + park.side * 9., 18. * pixel, green);
                        stroke(park.point({0., 0., -18.}), park.p, std::max(.74, 2.1 * pixel), path);
                        if (park.kind == Pocket::Court) {
                            auto clay = tint(Color{.803f, .539f, .374f, 1.f}, close * .853);
                            stroke(park.p - park.side * 7.5, park.p + park.side * 7.5, 14. * pixel, clay);
                            if (pixel > .81) {
                                stroke(park.point({0., 0., 1.2}), park.point({0., 0., 7.}), 4.91 * pixel,
                                       green);
                                stroke(park.point({-.88, 0., 6.01}), park.point({.88, 0., 6.01}), 1., path);
                            }
                        } else {
                            stroke(park.p - park.side * 7.5, park.p + park.side * 7.5, 2.7 * pixel, path);
                            if (park.kind == Pocket::Play)
                                stroke(park.model({-4.12, 0., -.5}), park.model({4.12, 0., -.5}), 6.24 * pixel,
                                       tint(Color{.934f, .749f, .438f, 1.f}, .884 * close));
                            else
                                stroke(park.p, park.point({0., 0., 6.4}), 3.3 * pixel, path);
                        }
                    }
                    for (auto& plot : block.plots) {
                        if (!plot.storeys)
                            continue;
                        V p = centre + V{double(plot.x), 0., double(plot.z)}, dx{.5 * plot.width, 0., 0.};
                        stroke(p - dx, p + dx, plot.depth * pixel,
                               plot.layer >= 2 && plot.layer < 4 ? workshop : residential);
                    }
                }
            }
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
        for (const auto& town : streets.areas) {
            V off = town.local(origin);
            if (std::abs(off.x) > town.halfX() + visible + fringeWidth ||
                std::abs(off.z) > town.halfZ() + visible + fringeWidth)
                continue;
            if (residential(town)) {
                auto outskirts = suburbs(town);
                auto road = tint(Color{.648f, .818f, .795f, 1.f}, .60 * (1. - smooth((span - 1960.) / 1340.)));
                auto roof = tint(Color{.417f, .548f, .572f, 1.f}, .536 * (1. - smooth((span - 1030.) / 800.)));
                for (auto& s : outskirts->streets)
                    for (size_t k = 1; k < s.path.size(); ++k)
                        if (flat(s.path[k], origin) < visible + 24.)
                            stroke(s.path[k - 1], s.path[k], std::max(.79, laneWidth * 2. * pixel), road);
                if (span < 1830.)
                    for (auto& g : outskirts->plots) {
                        const auto& lot = g.lot;
                        if (flat(lot.base, origin) > visible + 24.)
                            continue;
                        V r = g.u * (lot.size.x * .5);
                        stroke(lot.base - r, lot.base + r, lot.size.z * pixel, roof);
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
                        for (int k = 0; k < parcels.count; ++k) {
                            auto& lot = parcels.lots[k];
                            if (!lot.floors)
                                continue;
                            auto roof = tint(lot.use == Use::Works ? Color{.65f, .481f, .352f, 1.f}
                                                                   : Color{.387f, .551f, .595f, 1.f},
                                             fade * (.476 + .31 * std::min(1., lot.size.y / 65.)));
                            V run = town.u * (lot.size.x * .5);
                            stroke(lot.base - run, lot.base + run, lot.size.z * pixel, roof);
                        }
                    }
                    auto street = [&](V a, V b, double half) {
                        auto color =
                            tint(Color{.692f, .847f, .826f, 1.f}, .62 * (1. - smooth((span - 1960.) / 1340.)));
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
            const auto main = tint(Color{.821f, .795f, .588f, 1.f}, .88);
            stroke(town.point(-town.halfX(), 0.), town.point(town.halfX(), 0.), std::max(1.15, 9.68 * pixel),
                   main);
            stroke(town.point(0., -town.halfZ()), town.point(0., town.halfZ()), std::max(1.15, 10.12 * pixel),
                   main);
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
void Hud::roadCue(const Game& g, const RoadPlan& trip) {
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
    V face = forward(p.yaw);
    auto cue = trip.cue(p.pos, face);
    double x = 27., y = 112.;
    bool missed = cue.off > 22. && !cue.arrived;
    bool wrong = !missed && cue.reverse && !cue.arrived;
    bool turn = cue.angle && cue.distance < 560. && !wrong && !missed;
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
    tile(x, y, 249., 97., glass);
    tile(x, y + 34., 249., 1., rule);
    text(title, x + 13., y + 17., 15., white);
    text(cue.arrived ? "已抵达" : distance(cue.remaining), x + 236., y + 17., 15., c, 1.);
    double centre = x + 33., mid = y + 65.;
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
        double angle = missed ? wrap(azimuth(cue.closest - p.pos) - p.yaw)
                       : turn ? std::copysign(std::clamp(std::abs(cue.angle), .77, pi * .51), cue.angle)
                              : 0.;
        double dx = sin(angle), dy = -cos(angle);
        if (!missed)
            trace(0., 18., 0., 0.);
        trace(0., 0., dx * 18., dy * 18.);
        for (int k : {-1, 1})
            trace(dx * 18., dy * 18., dx * 10. + k * dy * 7., dy * 10. - k * dx * 7.);
    }
    std::string instruction = cue.arrived ? "到达目的地"
                              : missed    ? "返回公路"
                              : wrong     ? "请掉头"
                              : turn      ? (cue.angle > 0. ? "右转" : "左转")
                                          : "沿路前行";
    text(instruction, x + 65., y + 56., 17., c);
    if (!cue.arrived && !wrong)
        text(distance(missed ? cue.off : cue.distance), x + 236., y + 56., 18., white, 1.);
    if (turn && cue.distance < 200.) {
        auto speed = std::to_string(std::max(1, int(cue.curveSpeed * 3.6 / 5.)) * 5);
        text("弯道建议   " + speed + " km/h", x + 65., y + 80., 13., warn ? amber : muted);
    } else
        text("M   选城镇     N   结束", x + 65., y + 80., 13., muted);
}
} // namespace tide
