#include "Roads.h"
#include "Suburbs.h"
#include "Wharf.h"
#include "Promenade.h"
#include "Quarters.h"
#include "Wayfinding.h"
#include <queue>

namespace tide {
namespace {
double planar(V a, V b) {
    return a.x * b.x + a.z * b.z;
}
double distance2(V a, V b) {
    return planar(a - b, a - b);
}
double fraction(V p, V a, V b) {
    return saturate(planar(p - a, b - a) / std::max(1.e-10, distance2(a, b)));
}
// Simplify in map metres. Keep the exact bend whenever it would move by
// more than the permitted screen error. Nobody drives the decimated line.
void compact(std::vector<Link>& out, const RoadArc& arc, int left, int right, double error2) {
    V a = arc.path[left], b = arc.path[right];
    int at = -1;
    double worst = error2;
    for (int k = left + 1; k < right; ++k) {
        V x = arc.path[k];
        double d = distance2(x, mix(a, b, fraction(x, a, b)));
        if (d > worst) {
            at = k;
            worst = d;
        }
    }
    if (at < 0) {
        out.push_back({a, b, arc.width});
        return;
    }
    compact(out, arc, left, at, error2);
    compact(out, arc, at, right, error2);
}
} // namespace
std::vector<Link> mapLines(const RoadNetwork& net, V centre, double range, double tolerance) {
    std::vector<Link> out;
    out.reserve(net.routes.size() * (tolerance > 0. ? 20 : 95));
    double limit = (range + 28.) * (range + 28.);
    for (const RoadArc& edge : net.routes) {
        int first = -1;
        for (int i = 1, n = int(edge.path.size()); i < n; ++i) {
            V a = edge.path[i - 1], b = edge.path[i];
            bool in = distance2(centre, (a + b) * .5) < limit;
            if (tolerance <= .0) {
                if (in)
                    out.push_back({a, b, edge.width});
            } else {
                if (first < 0 && in)
                    first = i - 1;
                if (first >= 0 && (!in || i == n - 1)) {
                    compact(out, edge, first, in ? i : i - 1, tolerance * tolerance);
                    first = -1;
                }
            }
        }
    }
    return out;
}
namespace {
// Route search runs on demand. There is one graph vertex per town, plus
// the two partial arcs from the car to the adjacent junctions.
struct Seed {
    int node = -1;
    std::vector<V> points;
    bool acute = false;
};
struct Step {
    int node = -1, edge = -1;
    double cost = 0.;
};
void append(std::vector<V>& path, V p) {
    while (!path.empty()) {
        if (distance2(path.back(), p) < .001)
            return;
        if (path.size() < 2)
            break;
        V from = path[path.size() - 2];
        V a = path.back() - from, b = p - path.back();
        double cross = a.x * b.z - a.z * b.x;
        if (planar(a, b) >= 0. || cross * cross > 1.e-9 * planar(a, a) * planar(b, b))
            break;
        path.pop_back(); // successive links can use the very same city gate
    }
    path.push_back(p);
}
double distanceAlong(const std::vector<V>& path) {
    double d = 0.;
    for (size_t k = 1; k < path.size(); ++k)
        d += flat(path[k - 1], path[k]);
    return d;
}
// From an occupied row in a town either end of a vertical segment has
// a continuous street to the central avenue. Sparse outskirts work too.
Seed gridStart(const RoadNetwork& map, V vehicle, double& best) {
    Seed s;
    for (int k = 0; k < int(map.towns.size()); ++k) {
        const auto& t = map.towns[k];
        V q = t.local(vehicle);
        if (residential(t) && std::abs(q.x) < t.halfX() + fringeWidth &&
            std::abs(q.z) < t.halfZ() + fringeWidth) {
            const auto edge = suburbs(t);
            const std::vector<V>* winner = nullptr;
            const SideStreet* source = nullptr;
            V near;
            size_t along = 0;
            for (const auto& st : edge->streets)
                for (size_t u = 1; u < st.path.size(); ++u) {
                    auto a = st.path[u - 1], b = st.path[u];
                    V v = mix(a, b, fraction(vehicle, a, b));
                    double d = distance2(vehicle, v);
                    if (d < best) {
                        best = d;
                        winner = &st.path;
                        source = &st;
                        near = v;
                        along = u;
                    }
                }
            if (winner) {
                std::vector<V> inbound{near}, outbound{near};
                for (size_t j = along; j > 0; --j)
                    append(inbound, (*winner)[j - 1]);
                for (size_t j = along; j < winner->size(); ++j)
                    append(outbound, (*winner)[j]);
                if (source->parent >= 0) {
                    const auto& path = edge->streets[source->parent].path;
                    auto second = outbound;
                    for (int j = source->end - 1; j >= 0; --j)
                        append(outbound, path[j]);
                    for (size_t j = size_t(source->end + 1); j < path.size(); ++j)
                        append(second, path[j]);
                    if (distanceAlong(second) < distanceAlong(outbound))
                        outbound = std::move(second);
                }
                for (auto* way : {&inbound, &outbound}) {
                    auto corner = t.local(way->back());
                    append(*way, t.point(0., corner.z));
                    append(*way, t.p);
                }
                s.node = k;
                s.points =
                    distanceAlong(inbound) < distanceAlong(outbound) ? std::move(inbound) : std::move(outbound);
            }
        }
        if (std::abs(q.x) > t.halfX() + 25. || std::abs(q.z) > t.halfZ() + 25.)
            continue;
        auto test = [&](V a, V b) {
            V p = mix(a, b, fraction(vehicle, a, b));
            double d = distance2(vehicle, p);
            if (d >= best)
                return;
            best = d;
            s.node = k;
            s.points.clear();
            append(s.points, p);
            V corner = (distance2(a, t.p) <= distance2(b, t.p) ? a : b);
            if (std::abs(t.local(a).x - t.local(b).x) < 1.e-4) {
                append(s.points, corner);
                p = corner;
            }
            append(s.points, t.point(0., t.local(p).z));
            append(s.points, t.p);
        };
        for (int i = -t.nx; i < t.nx; ++i)
            for (int j = -t.nz; j < t.nz; ++j)
                if (t.occupied(i, j)) {
                    V a = t.point(t.xStreet(i), t.zStreet(j)), b = t.point(t.xStreet(i + 1), t.zStreet(j + 1));
                    V c = t.point(t.xStreet(i + 1), t.zStreet(j)), d = t.point(t.xStreet(i), t.zStreet(j + 1));
                    test(a, c);
                    test(d, b);
                    test(a, d);
                    test(c, b);
                }
    }
    return s;
}

// Attach only the two ends of a trip to the local grid. The macro graph
// remains one vertex per town even at the centre of a dense metropolis.
struct Feeder {
    std::vector<V> path;
    const Berth* dock = nullptr;
    bool valid = true;
};
struct Quayside {
    int side = 0, segment = 0;
    V snap{};
};
Quayside onQuay(V pos) {
    using Q = Esplanade;
    Quayside at{};
    if (!Q::covers(pos.x, pos.z) && !Q::westAisle(pos.x, pos.z))
        return at;
    int side = pos.x < 14. ? -1 : 1;
    auto line = Q::route(side);
    double best = std::min(4.87 * 4.87, (pos.x - 14.) * (pos.x - 14.));
    for (int i = 1; i < int(line.size()); ++i) {
        V p = mix(line[i - 1], line[i], fraction(pos, line[i - 1], line[i]));
        if (double d = distance2(pos, p); d < best) {
            best = d;
            at = {side, i, p};
        }
    }
    return at;
}
void joinQuay(std::vector<V>& points, Quayside from) {
    append(points, from.snap);
    auto route = Esplanade::route(from.side);
    for (int j = from.segment - 1; j >= 0; --j)
        append(points, route[j]);
}
Feeder frontage(V pos, bool target) {
    Feeder f;
    if (target && flat(pos, Esplanade::cargo()) < 3.) {
        f.dock = &homeBerth();
        auto lane = Esplanade::route(-1);
        f.path.assign(lane.rbegin(), lane.rend());
        return f;
    }
    if (!target) {
        auto part = onQuay(pos);
        if (part.side) {
            joinQuay(f.path, part);
            return f;
        }
    }
    for (const auto& b : berths()) {
        if (!b.nearby(pos.x, pos.z, 657.))
            continue;
        V q = b.local(pos), lane = b.approach(pos.x, pos.z);
        bool apron = !target && std::abs(q.x) < 108. && q.z >= 0. && q.z <= 75.;
        if (target ? flat(pos, b.start) > 3. : (!apron && lane.x * lane.x + lane.z * lane.z > 21.))
            continue;
        f.dock = &b;
        if (apron && q.z < 67.) {
            // The clear aisles run east-west between the rails and behind
            // the stacks. Use an end of the container yard to change rows.
            double side = q.x >= 0. ? 96.4 : -96.4;
            if (q.z < 45.) {
                append(f.path, b.point(q.x, 25.8));
                append(f.path, b.point(side, 25.8));
            }
            append(f.path, b.point(side, 72.));
        }
        if (apron || target)
            append(f.path, b.start);
        else
            append(f.path, mix(b.start, b.end, lane.y));
        append(f.path, b.end);
        pos = b.end;
        break;
    }
    if (!f.dock && (target || roadSample(pos).width != 2.85f))
        return f;
    auto grid = streetExit(pos, f.dock ? .32 : 3.88, f.dock ? f.dock->along : V{});
    f.valid = grid.connected();
    // An oblique access ramp may end just beyond a grid corner. A
    // metre of backtracking there creates two contradictory steering
    // cues. Aim for that corner directly inside the shared pavement.
    size_t first = 0;
    if (f.dock && f.path.size() >= 2 && grid.points.size() >= 3) {
        V pivot = grid.points[1];
        V before = f.path[f.path.size() - 2];
        if (flat(before, pos) > 8. && flat(pos, pivot) < 2.67 && planar(pos - before, pivot - pos) < 0.) {
            f.path.pop_back();
            first = 1;
        }
    }
    for (size_t k = first; k < grid.points.size(); ++k)
        append(f.path, grid.points[k]);
    return f;
}
std::vector<Seed> approaches(const RoadNetwork& net, V pos, const Feeder& feeder) {
    std::vector<Seed> seeds;
    double best = feeder.path.empty() ? 1000. * 1000. : 2.1 * 2.1;
    int edge = -1, seg = -1;
    V snap{};
    for (int j = 0; j < int(net.routes.size()); ++j) {
        const auto& a = net.routes[j];
        for (int k = 1; k < int(a.path.size()); ++k) {
            V p = a.path[k - 1], q = a.path[k];
            V mark = mix(p, q, fraction(pos, p, q));
            double d = distance2(mark, pos);
            if (d < best) {
                best = d;
                edge = j;
                seg = k;
                snap = mark;
            }
        }
    }
    Seed urban = gridStart(net, pos, best);
    if (urban.node >= 0)
        seeds.push_back(std::move(urban));
    else if (edge >= 0) {
        const auto& a = net.routes[edge];
        Seed head{a.a, {snap}}, tail{a.b, {snap}};
        for (int k = seg - 1; k >= 0; --k)
            append(head.points, a.path[k]);
        for (int k = seg; k < int(a.path.size()); ++k)
            append(tail.points, a.path[k]);
        seeds.push_back(std::move(head));
        seeds.push_back(std::move(tail));
    }
    if (!feeder.path.empty()) {
        for (auto& entry : seeds) {
            auto points = feeder.path;
            // A free-drive suggestion can take either direction at a T.
            // Avoid a lock-to-lock turn into the other side of the road.
            V in{}, out{};
            for (auto it = points.rbegin(); it != points.rend(); ++it)
                if (flat(*it, pos) > 3.) {
                    in = unit(pos - *it);
                    break;
                }
            for (auto p : entry.points)
                if (flat(p, pos) > 3.) {
                    out = unit(p - pos);
                    break;
                }
            entry.acute = planar(in, out) < -.39;
            for (auto p : entry.points)
                append(points, p);
            entry.points = std::move(points);
        }
    }
    return seeds;
}
// Spatial bounds service both the cockpit and local map. Index the
// displayed route once on the search worker, not during every HUD frame.
void indexRoute(RoadPlan& route) {
    auto& line = route.line;
    auto after = [&](size_t id, double error) {
        route.outline.push_back({int(id), float(error), floats(geography(line[id]).normal())});
    };
    auto simplify = [&](auto&& recurse, size_t left, size_t right, double maxError) -> void {
        double worst = 0.;
        size_t at = left;
        auto a = line[left], b = line[right];
        for (size_t i = left + 1; i < right; ++i) {
            double d = distance2(line[i], mix(a, b, fraction(line[i], a, b)));
            if (d > worst) {
                worst = d;
                at = i;
            }
        }
        if (worst < 4.)
            return;
        double error = std::min(maxError, std::sqrt(worst));
        recurse(recurse, left, at, error);
        after(at, error);
        recurse(recurse, at, right, error);
    };
    if (line.empty())
        return;
    const size_t size = 32;
    route.bounds.reserve((line.size() - 1 + size - 1) / size);
    after(0, 1.e8);
    for (size_t i = 0; i + 1 < line.size(); i += size) {
        size_t end = std::min(i + size, line.size() - 1);
        RoadPlan::Span part{int(i), int(end), line[i], line[i]};
        for (size_t k = i + 1; k <= end; ++k)
            part.include(line[k]);
        route.bounds.push_back(part);
    }
    // Skip entire groups of 1,024 points when the car is far away.
    // Keep the previous fine index for the last few metres and turns.
    constexpr size_t group = 32;
    route.sections.reserve((route.bounds.size() + group - 1) / group);
    for (size_t i = 0; i < route.bounds.size(); i += group) {
        size_t end = std::min(i + group, route.bounds.size());
        auto& first = route.bounds[i];
        RoadPlan::Span section{int(i), int(end), first.lo, first.hi};
        for (size_t k = i + 1; k < end; ++k) {
            section.include(route.bounds[k].lo);
            section.include(route.bounds[k].hi);
        }
        route.sections.push_back(section);
    }
    // A zoomed-out map should keep the bends, not a mandatory vertex
    // at every 32nd sample. Bound recursion depth and globe curvature.
    for (size_t i = 0; i + 1 < line.size();) {
        size_t end = std::min(i + 512, line.size() - 1);
        while (end > i + 1 && route.lengths[end] - route.lengths[i] > 32000.)
            end = i + (end - i) / 2;
        simplify(simplify, i, end, 1.e8);
        after(end, 1.e8);
        i = end;
    }
}
RoadPlan surveyed(RoadPlan trip, const std::atomic_bool* cancel = nullptr) {
    trip.lengths.resize(trip.line.size());
    for (size_t k = 1; k < trip.line.size(); ++k)
        trip.lengths[k] = trip.lengths[k - 1] + flat(trip.line[k], trip.line[k - 1]);
    if (!trip.active() || trip.lengths.back() < (trip.pinned ? 8. : 30.))
        return {};
    // A pair of close 90-degree bends can have zero net heading change
    // across a 98 m window. Keep sharp junctions at their own chainage.
    // Sample over 3.2 m to ignore the sub-decimetre quantisation of gates.
    // Every stream advances monotonically along the same ordered line.
    // A continental trip used to do several binary searches per 6 m.
    // Keep the exact interpolation used by the cockpit sampler.
    size_t cursors[7] = {1, 1, 1, 1, 1, 1, 1};
    auto scan = [&](int stream, double s) {
        if (s <= 0.)
            return trip.line.front();
        if (s >= trip.lengths.back())
            return trip.line.back();
        auto& k = cursors[stream];
        while (trip.lengths[k] <= s)
            ++k;
        return mix(trip.line[k - 1], trip.line[k],
                   (s - trip.lengths[k - 1]) / (trip.lengths[k] - trip.lengths[k - 1]));
    };
    std::vector<RoadPlan::Turn> corners;
    for (size_t i = 1; i + 1 < trip.line.size(); ++i) {
        if (!(i & 1023u) && cancel && cancel->load(std::memory_order_relaxed))
            return {};
        double s = trip.lengths[i];
        if (s < .6 || s > trip.lengths.back() - .6)
            continue;
        V p = trip.line[i];
        double angle = wrap(azimuth(scan(0, s + 3.2) - p) - azimuth(p - scan(1, s - 3.2)));
        if (std::abs(angle) < pi / 7.)
            continue;
        double radius = std::clamp(10. / std::abs(angle), 8., 20.);
        RoadPlan::Turn t{s, angle, std::sqrt(2.65 * radius)};
        if (!corners.empty() && s - corners.back().offset < 3.45) {
            if (std::abs(angle) > std::abs(corners.back().angle))
                corners.back() = t;
        } else
            corners.push_back(t);
    }
    // Broader turns can be made of many short segments. Merge only the
    // peaks of the same bend. Use 2.65 m/s^2 for the advised speed.
    size_t next = 0;
    bool sharp = false;
    for (double s = 6.; s < trip.lengths.back() - 6.; s += 6.) {
        while (next < corners.size() && corners[next].offset <= s) {
            trip.turns.push_back(corners[next++]);
            sharp = true;
        }
        if ((next < corners.size() && corners[next].offset - s < 49.) ||
            (next > 0 && s - corners[next - 1].offset < 49.))
            continue;
        if (cancel && cancel->load(std::memory_order_relaxed))
            return {};
        V p = scan(2, s), a = p - scan(3, s - 49.), b = scan(4, s + 49.) - p;
        double angle = wrap(azimuth(b) - azimuth(a));
        if (std::abs(angle) < pi / 7.)
            continue;
        V c = p - scan(5, s - 14.), d = scan(6, s + 14.) - p;
        double tight = std::abs(wrap(azimuth(d) - azimuth(c)));
        double radius = std::max(8., std::min(49. / std::abs(angle), 14. / std::max(.05, tight)));
        RoadPlan::Turn turn{s, angle, std::sqrt(2.65 * radius)};
        if (sharp || trip.turns.empty() || s - trip.turns.back().offset > 92. ||
            angle * trip.turns.back().angle < 0.)
            trip.turns.push_back(turn);
        else if (std::abs(angle) > std::abs(trip.turns.back().angle))
            trip.turns.back() = turn;
        sharp = false;
    }
    trip.turns.insert(trip.turns.end(), corners.begin() + next, corners.end());
    indexRoute(trip);
    return trip;
}
// Long drives need only the two access areas, a frontier of towns and
// a predecessor per visit. Keep neither the intervening city meshes nor
// a road polyline for every edge considered by the search.
RoadPlan crossCountry(V pos, V goal, const Feeder& first, const Feeder& last, const std::atomic_bool* cancel) {
    auto stops = [](V at, const Feeder& feeder, bool target) {
        RoadNetwork area;
        if (target && !feeder.dock) {
            Town nearest;
            double limit = 1780.;
            for (auto& t : nearbyTowns(at, limit))
                if (double d = flat(t.p, at); d < limit) {
                    nearest = t;
                    limit = d;
                }
            if (nearest.exists())
                area.towns.push_back(nearest);
        } else {
            area = roadNetwork(at, 2220.);
            for (auto& e : area.routes) {
                auto a = area.towns[e.a].p, b = area.towns[e.b].p;
                if (flat(a, e.path.front()) > .1)
                    e.path.insert(e.path.begin(), a);
                if (flat(b, e.path.back()) > .1)
                    e.path.push_back(b);
            }
        }
        using Gate = std::pair<Town, std::vector<V>>;
        std::vector<Gate> result;
        if (target && !feeder.dock) {
            if (!area.towns.empty())
                result.emplace_back(area.towns[0], std::vector<V>{});
        } else {
            for (auto& seed : approaches(area, at, feeder))
                result.emplace_back(area.towns[seed.node], std::move(seed.points));
        }
        return result;
    };
    const auto goals = stops(goal, last, true);
    if (goals.empty())
        return {};
    const auto seeds = stops(pos, first, false);
    if (seeds.empty())
        return {};
    auto access = [](const auto& stops) {
        std::vector<drive::Access> options;
        for (auto& stop : stops)
            options.emplace_back(stop.first, distanceAlong(stop.second));
        return options;
    };
    auto from = access(seeds), to = access(goals);
    auto build = [&](const drive::Route& path) -> RoadPlan {
        if (path.cells.empty())
            return {};
        const auto& target = goals[path.finish].first;
        RoadPlan route;
        route.destination =
            last.dock ? (last.dock->port < 0 ? "西岸货运港" : placeName(townSites()[last.dock->place]) + "港区")
                      : townLabel(target);
        if (route.destination.empty())
            route.destination = "街区 " + std::to_string(1000 + target.seed % 9000);
        for (V p : seeds[path.start].second)
            append(route.line, p);
        auto a = seeds[path.start].first;
        append(route.line, a.p);
        for (size_t k = 1; k < path.cells.size(); ++k) {
            if (cancel && cancel->load(std::memory_order_relaxed))
                return {};
            auto cell = path.cells[k];
            auto b = district(cell.i, cell.j);
            // The guide only suggests junctions. Re-fit the exact bends
            // on the current terrain. Never draw a missing link straight.
            auto link = throughRoad(a, b);
            if (link.path.empty())
                return {};
            for (V p : link.path)
                append(route.line, p);
            append(route.line, b.p);
            a = b;
        }
        auto& tail = goals[path.finish].second;
        for (auto it = tail.rbegin(); it != tail.rend(); ++it)
            append(route.line, *it);
        return surveyed(std::move(route), cancel);
    };
    // Prefer the exact local optimum within one region. For a longer
    // journey try the compressed runs first and only fit the final path.
    bool distant = flat(pos, goal) > 196000.;
    if (distant) {
        auto way = build(drive::itinerary(from, to, cancel));
        if (way.active())
            return way;
    }
    auto exact = drive::search(from, to, 2048, cancel);
    if (!exact.cells.empty())
        return build(exact);
    if (exact.limit && !distant) {
        auto way = build(drive::itinerary(from, to, cancel));
        if (way.active())
            return way;
    }
    RoadPlan unavailable;
    unavailable.limit = exact.limit;
    return unavailable;
}
} // namespace
RoadPlan pinnedRoad(std::vector<V> path, V pin, bool lane) {
    RoadPlan plan;
    plan.pinned = true;
    plan.pin = pin;
    plan.destination = "选定街道";
    plan.line = std::move(path);
    plan.laneCentre = lane;
    return surveyed(std::move(plan));
}
RoadPlan localRoad(std::vector<V> path, bool circuit) {
    RoadPlan plan;
    plan.destination = circuit ? "沿街巡航" : "沿路巡航";
    plan.line = std::move(path);
    plan.laneCentre = true;
    plan.circuit = circuit;
    return surveyed(std::move(plan));
}
RoadPlan planRoad(V pos, V facing, V goal, bool autoPick, const std::atomic_bool* cancelled) {
    if (cancelled && cancelled->load(std::memory_order_relaxed))
        return {};
    // The cargo terminal and our car can share a single through-road
    // segment. Going via a regional town would add two U-turns.
    if (!autoPick && flat(goal, Esplanade::cargo()) < 3.) {
        auto here = onQuay(pos);
        bool spine = std::abs(pos.x - 14.) <= 7. && std::abs(pos.z) <= 382.;
        if (here.side || spine) {
            RoadPlan trip;
            trip.destination = "西岸货运港";
            auto line = Esplanade::route(-1);
            int begin = 0;
            if (here.side < 0) {
                append(trip.line, here.snap);
                begin = here.segment;
            } else if (here.side)
                joinQuay(trip.line, here);
            else
                append(trip.line, {14., 0., pos.z});
            for (int j = begin; j < int(line.size()); ++j)
                append(trip.line, line[j]);
            return surveyed(std::move(trip));
        }
    }
    Feeder first = frontage(pos, false), last = autoPick ? Feeder{} : frontage(goal, true);
    if (!first.valid || !last.valid)
        return {};
    if (!first.path.empty())
        pos = first.path.back();
    if (!last.path.empty())
        goal = last.path.back();
    if (!autoPick && flat(pos, goal) > 27000.)
        return crossCountry(pos, goal, first, last, cancelled);
    const V centre = autoPick ? pos : (pos + goal) * .5;
    double range = autoPick ? 8500. : std::min(22000., 6900. + flat(pos, goal) * .5);
    auto net = roadNetwork(centre, range);
    const int count = int(net.towns.size());
    std::vector<std::vector<Step>> graph(count);
    for (int j = 0; j < int(net.routes.size()); ++j) {
        auto& a = net.routes[j];
        if (distance2(net.towns[a.a].p, a.path.front()) > .01)
            a.path.insert(a.path.begin(), net.towns[a.a].p);
        if (distance2(net.towns[a.b].p, a.path.back()) > .01)
            a.path.push_back(net.towns[a.b].p);
        double cost = distanceAlong(a.path);
        graph[a.a].push_back({a.b, j, cost});
        graph[a.b].push_back({a.a, j, cost});
    }
    auto seeds = approaches(net, pos, first);
    if (seeds.empty())
        return {};
    auto goals = last.dock ? approaches(net, goal, last) : std::vector<Seed>{};
    using Item = std::pair<double, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> queue;
    std::vector<double> cost(count, 1.e12);
    std::vector<int> source(count, -1), parent(count, -1);
    for (int k = 0; k < int(seeds.size()); ++k) {
        auto& s = seeds[k];
        cost[s.node] = distanceAlong(s.points);
        source[s.node] = k;
        queue.push({cost[s.node], s.node});
    }
    while (!queue.empty()) {
        auto [len, u] = queue.top();
        queue.pop();
        if (len > cost[u])
            continue;
        for (auto next : graph[u]) {
            double d = len + next.cost;
            if (d >= cost[next.node])
                continue;
            cost[next.node] = d;
            parent[next.node] = next.edge;
            source[next.node] = source[u];
            queue.push({d, next.node});
        }
    }
    int target = -1;
    double score = 1.e15;
    const Seed* terminal = nullptr;
    const double reach = std::max(10400., distanceAlong(first.path) + 8000.);
    if (last.dock) {
        for (auto& choice : goals) {
            if (source[choice.node] < 0)
                continue;
            double d = cost[choice.node] + distanceAlong(choice.points);
            if (d < score) {
                score = d;
                target = choice.node;
                terminal = &choice;
            }
        }
    } else
        for (int k = 0; k < count; ++k) {
            const auto& town = net.towns[k];
            double d = flat(town.p, goal);
            if (autoPick) {
                if (cost[k] < 1600. || cost[k] > reach || source[k] < 0)
                    continue;
                d = std::abs(cost[k] - 4400.) + (1. - planar(unit(town.p - pos), facing)) * 4210. -
                    (town.place >= 0 ? 377. : 0.);
            }
            if (autoPick && seeds[source[k]].acute)
                d += 16000.;
            if (d < score) {
                score = d;
                target = k;
            }
        }
    if (target < 0 || (!terminal && !autoPick && score > 1780.) || source[target] < 0)
        return autoPick ? RoadPlan{} : crossCountry(pos, goal, first, last, cancelled);
    if (!terminal && cost[target] < 30.)
        return {};
    RoadPlan trip;
    const auto& town = net.towns[target];
    trip.destination = !terminal             ? townLabel(town)
                       : last.dock->port < 0 ? "西岸货运港"
                                             : placeName(townSites()[last.dock->place]) + "港区";
    if (trip.destination.empty())
        trip.destination = "街区 " + std::to_string(1000 + town.seed % 9000);
    if (trip.destination.size() > 28)
        trip.destination = trip.destination.substr(0, 25) + "...";
    std::vector<int> hops;
    int u = target;
    while (parent[u] >= 0) {
        auto& a = net.routes[parent[u]];
        hops.push_back(parent[u]);
        u = a.a == u ? a.b : a.a;
    }
    for (V p : seeds[source[target]].points)
        append(trip.line, p);
    for (auto i = hops.rbegin(); i != hops.rend(); ++i) {
        auto& a = net.routes[*i];
        if (u == a.a) {
            for (auto p : a.path)
                append(trip.line, p);
            u = a.b;
        } else {
            for (auto k = a.path.rbegin(); k != a.path.rend(); ++k)
                append(trip.line, *k);
            u = a.a;
        }
    }
    if (terminal)
        for (auto it = terminal->points.rbegin(); it != terminal->points.rend(); ++it)
            append(trip.line, *it);
    return surveyed(std::move(trip));
}
RouteChart RouteChart::survey(const RoadPlan& plan, const std::atomic_bool* cancel) {
    if (!plan.active() || plan.outline.empty())
        return {};
    auto stopped = [=] { return cancel && cancel->load(std::memory_order_relaxed); };
    RouteChart out;
    V start = plan.line.front(), end = plan.line.back();
    V axis = end - start;
    axis.y = 0.;
    axis = length(axis) < .001 ? V{1., 0., 0.} : unit(axis);
    V down{-axis.z, 0., axis.x};
    auto local = [&](V p) { return V{(p - start).Dot(axis), 0., (p - start).Dot(down)}; };
    V lo{}, hi{};
    for (auto p : plan.line) {
        auto q = local(p);
        lo.x = std::min(lo.x, q.x);
        hi.x = std::max(hi.x, q.x);
        lo.z = std::min(lo.z, q.z);
        hi.z = std::max(hi.z, q.z);
    }
    V focus = (hi + lo) * .5;
    V centre = start + axis * focus.x + down * focus.z;
    out.step = std::max({(hi.x - lo.x) / (width - 14.), (hi.z - lo.z) / (height - 13.), 1.});
    auto north = forward(gridNorth(centre));
    out.north = atan2(north.Dot(axis), -north.Dot(down));
    for (auto v : plan.outline) {
        if (v.error < out.step * .14)
            continue;
        V p = (local(plan.line[v.point]) - focus) / out.step;
        out.bends.push_back(floats(p + V{width * .5, 0., height * .5}));
    }
    // A profile of the ungraded ground. Never confuse a bridge deck with
    // a descent to water level. In particular this is not the grade HUD.
    out.profile.reserve(intervals + 1);
    for (int i = 0; i <= intervals; ++i) {
        if ((i & 31) == 0 && stopped())
            return {};
        auto p = plan.sample(plan.lengths.back() * i / intervals);
        out.profile.push_back(float(std::max(0., naturalElevation(p.x, p.z))));
    }
    auto ext = std::minmax_element(out.profile.begin(), out.profile.end());
    out.low = *ext.first;
    out.high = *ext.second;
    // Two extra taps around the grid for central-difference hill shading.
    // Store one byte per cell, reserving zero for the sea.
    constexpr int pitch = width + 2;
    std::vector<float> field(pitch * (height + 2));
    for (int y = 0; y < height + 2; ++y) {
        if (stopped())
            return {};
        V row = centre + down * ((y - (height + 1) * .5) * out.step);
        for (int x = 0; x < pitch; ++x) {
            V p = row + axis * ((x - (width + 1) * .5) * out.step);
            field[y * pitch + x] = float(naturalElevation(p.x, p.z));
        }
    }
    out.shade.reserve(width * height);
    for (int y = 1; y <= height; ++y)
        for (int x = 1; x <= width; ++x) {
            const float* f = field.data() + y * pitch + x;
            double dx = (f[1] - f[-1]) / (2. * out.step);
            double dz = (f[pitch] - f[-pitch]) / (2. * out.step);
            double contrast = (dx + dz) / (.053 + std::hypot(dx, dz));
            double tint = 73. + std::min(86., std::max(0.f, *f) * .096) + 63. * contrast;
            out.shade.push_back(*f < 0.f ? 0 : uint8_t(std::clamp(tint, 1., 255.)));
        }
    return out;
}
V RoadPlan::sample(double s) const {
    if (!active())
        return {};
    if (circuit && (s < 0. || s > lengths.back()))
        s -= lengths.back() * floor(s / lengths.back());
    if (s <= 0.)
        return line.front();
    if (s >= lengths.back())
        return line.back();
    size_t k = std::upper_bound(lengths.begin(), lengths.end(), s) - lengths.begin();
    return mix(line[k - 1], line[k], (s - lengths[k - 1]) / (lengths[k] - lengths[k - 1]));
}
RoadCue RoadPlan::cue(V pos, V facing) const {
    RoadCue out;
    if (!active())
        return out;
    double best = 1.e24;
    size_t firstHit = line.size();
    auto sweep = [&](size_t first, size_t last) {
        for (size_t k = first + 1; k <= last; ++k) {
            double f = fraction(pos, line[k - 1], line[k]);
            V p = mix(line[k - 1], line[k], f);
            double d = distance2(p, pos);
            if (d < best || (d == best && k < firstHit)) {
                firstHit = k;
                best = d;
                out.closest = p;
                out.progress = lengths[k - 1] + (lengths[k] - lengths[k - 1]) * f;
            }
        }
    };
    if (bounds.empty())
        sweep(0, line.size() - 1);
    else {
        // On a long expressway, start in the closest box. Otherwise
        // approaching the destination would scan every preceding bend.
        int nearest = 0;
        double lower = 1.e24;
        auto shortlist = [&](int first, int last) {
            for (int i = first; i < last; ++i) {
                double d = bounds[i].distance2(pos);
                if (d < lower) {
                    nearest = i;
                    lower = d;
                }
            }
        };
        if (sections.empty())
            shortlist(0, int(bounds.size()));
        else {
            auto closest =
                std::min_element(sections.begin(), sections.end(), [&](const Span& a, const Span& b) {
                    return a.distance2(pos) < b.distance2(pos);
                });
            shortlist(closest->a, closest->b);
        }
        sweep(bounds[nearest].a, bounds[nearest].b);
        auto refine = [&](int first, int last) {
            for (int i = first; i < last; ++i)
                if (i != nearest && bounds[i].distance2(pos) <= best)
                    sweep(bounds[i].a, bounds[i].b);
        };
        if (sections.empty())
            refine(0, int(bounds.size()));
        else
            for (const auto& section : sections)
                if (section.distance2(pos) <= best)
                    refine(section.a, section.b);
    }
    out.off = std::sqrt(best);
    out.distance = out.remaining = lengths.back() - out.progress;
    if (circuit && out.remaining < 16.)
        out.remaining += lengths.back();
    out.arrived = !circuit && flat(line.back(), pos) < (pinned ? 4. : 31.);
    out.direction = unit(sample(out.progress + 27.) - sample(out.progress - 3.));
    out.reverse = planar(out.direction, facing) < -.31;
    auto turn = std::upper_bound(turns.begin(), turns.end(), out.progress - 2.,
                                 [](double s, const Turn& t) { return s < t.offset; });
    if (turn != turns.end()) {
        out.angle = turn->angle;
        out.distance = std::max(0., turn->offset - out.progress);
        out.curveSpeed = turn->speed;
    }
    return out;
}
} // namespace tide
