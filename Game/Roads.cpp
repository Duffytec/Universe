#include "Roads.h"
#include "Suburbs.h"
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
} // namespace
RoadPlan planRoad(V pos, V facing, V goal, bool autoPick) {
    if (!autoPick && flat(goal, pos) > 27000.)
        return {};
    const V centre = autoPick ? pos : (pos + goal) * .5;
    double range = autoPick ? 8500. : std::min(22000., 6900. + flat(pos, goal) * .5);
    auto net = roadNetwork(centre, range);
    const int count = int(net.towns.size());
    std::vector<std::vector<Step>> graph(count);
    std::vector<Seed> seeds;
    double best = 1000. * 1000.;
    int edge = -1, seg = -1;
    V snap{};
    for (int j = 0; j < int(net.routes.size()); ++j) {
        auto& a = net.routes[j];
        if (distance2(net.towns[a.a].p, a.path.front()) > .01)
            a.path.insert(a.path.begin(), net.towns[a.a].p);
        if (distance2(net.towns[a.b].p, a.path.back()) > .01)
            a.path.push_back(net.towns[a.b].p);
        double cost = distanceAlong(a.path);
        graph[a.a].push_back({a.b, j, cost});
        graph[a.b].push_back({a.a, j, cost});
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
    if (urban.node >= 0) {
        seeds.push_back(std::move(urban));
    } else if (edge >= 0) {
        const auto& a = net.routes[edge];
        Seed head{a.a, {snap}}, tail{a.b, {snap}};
        for (int k = seg - 1; k >= 0; --k)
            append(head.points, a.path[k]);
        for (int k = seg; k < int(a.path.size()); ++k)
            append(tail.points, a.path[k]);
        seeds.push_back(std::move(head));
        seeds.push_back(std::move(tail));
    } else
        return {};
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
    for (int k = 0; k < count; ++k) {
        const auto& town = net.towns[k];
        double d = flat(town.p, goal);
        if (autoPick) {
            if (cost[k] < 1600. || cost[k] > 10400. || source[k] < 0)
                continue;
            d = std::abs(cost[k] - 4400.) + (1. - planar(unit(town.p - pos), facing)) * 4210. -
                (town.place >= 0 ? 377. : 0.);
        }
        if (d < score) {
            score = d;
            target = k;
        }
    }
    if (target < 0 || (!autoPick && score > 1780.) || source[target] < 0 || cost[target] < 30.)
        return {};
    RoadPlan trip;
    const auto& town = net.towns[target];
    trip.destination = townLabel(town);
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
    trip.lengths.resize(trip.line.size());
    for (size_t k = 1; k < trip.line.size(); ++k)
        trip.lengths[k] = trip.lengths[k - 1] + flat(trip.line[k], trip.line[k - 1]);
    if (!trip.active() || trip.lengths.back() < 30.)
        return {};
    // Measure actual change of heading from the sampled road. Merge nearby
    // peaks on long bends and estimate speed for 2.65 m/s^2 lateral acceleration.
    for (double s = 6.; s < trip.lengths.back() - 6.; s += 6.) {
        V p = trip.sample(s), a = p - trip.sample(s - 49.), b = trip.sample(s + 49.) - p;
        double angle = wrap(azimuth(b) - azimuth(a));
        if (std::abs(angle) < pi / 7.)
            continue;
        V c = p - trip.sample(s - 14.), d = trip.sample(s + 14.) - p;
        double tight = std::abs(wrap(azimuth(d) - azimuth(c)));
        double radius = std::max(8., std::min(49. / std::abs(angle), 14. / std::max(.05, tight)));
        RoadPlan::Turn turn{s, angle, std::sqrt(2.65 * radius)};
        if (trip.turns.empty() || s - trip.turns.back().offset > 92. || angle * trip.turns.back().angle < 0.)
            trip.turns.push_back(turn);
        else if (std::abs(angle) > std::abs(trip.turns.back().angle))
            trip.turns.back() = turn;
    }
    return trip;
}
V RoadPlan::sample(double s) const {
    if (!active())
        return {};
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
    for (size_t k = 1; k < line.size(); ++k) {
        double f = fraction(pos, line[k - 1], line[k]);
        V p = mix(line[k - 1], line[k], f);
        double d = distance2(p, pos);
        if (d < best) {
            best = d;
            out.closest = p;
            out.progress = lengths[k - 1] + (lengths[k] - lengths[k - 1]) * f;
        }
    }
    out.off = std::sqrt(best);
    out.distance = out.remaining = lengths.back() - out.progress;
    out.arrived = flat(line.back(), pos) < 31.;
    out.direction = unit(sample(out.progress + 27.) - sample(out.progress - 3.));
    out.reverse = planar(out.direction, facing) < -.31;
    for (auto turn : turns)
        if (turn.offset > out.progress - 2.) {
            out.angle = turn.angle;
            out.distance = std::max(0., turn.offset - out.progress);
            out.curveSpeed = turn.speed;
            break;
        }
    return out;
}
} // namespace tide
