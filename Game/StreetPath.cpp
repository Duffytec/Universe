#include "Roads.h"
#include "Quarters.h"
#include "Promenade.h"
#include "Landscape.h"
#include "World.h"
#include <queue>

namespace tide {
namespace {
bool stopped(const std::atomic_bool* token) {
    return token && token->load(std::memory_order_relaxed);
}
V horizontal(V p) {
    p.y = 0.;
    return p;
}
struct Snap {
    int first = -1, second = -1, axis = 0;
    double delta = 1.e18;
    V p{};
    void check(int a, int b, int direction, V start, V end, V point, V heading = {}) {
        auto d = horizontal(end - start);
        double t = saturate((point - start).Dot(d) / std::max(.001, d.Dot(d)));
        auto near = mix(start, end, t);
        double distance =
            flat(point, near) + (1. - std::abs(unit(d).Dot(heading))) * (heading == V{} ? 0. : 3.7);
        if (distance < delta)
            *this = {a, b, direction, distance, near};
    }
};
struct Corner {
    V p{};
    int out[4] = {-1, -1, -1, -1};
};
// Road samples supply the street axes; car dynamics supply turning,
// braking and yielding. A grid belongs to one route job, not every vehicle.
struct LocalGrid {
    std::vector<Corner> nodes;
    V from, face, point;
    Snap source, goal;
    bool town = false;
    const std::atomic_bool* stop = nullptr;
    void link(int a, int b, int axis) {
        auto& left = nodes[a];
        auto& right = nodes[b];
        left.out[axis] = b;
        right.out[axis + 2] = a;
        source.check(a, b, axis, left.p, right.p, from, face);
        goal.check(a, b, axis, left.p, right.p, point);
    }
    void remove(int k, int d) {
        int next = nodes[k].out[d];
        if (next >= 0)
            nodes[next].out[d ^ 2] = -1;
        nodes[k].out[d] = -1;
    }
    void centre(const Town& t) {
        town = true;
        int width = 2 * t.nx + 1;
        nodes.resize(width * (2 * t.nz + 1));
        for (int j = -t.nz; j <= t.nz; ++j)
            for (int i = -t.nx; i <= t.nx; ++i) {
                int id = (j + t.nz) * width + (i + t.nx);
                nodes[id].p = t.point(t.xStreet(i), t.zStreet(j));
                if (i > -t.nx && (!j || t.occupied(i - 1, j) || t.occupied(i - 1, j - 1)))
                    link(id - 1, id, 0);
                if (j > -t.nz && (!i || t.occupied(i, j - 1) || t.occupied(i - 1, j - 1)))
                    link(id - width, id, 1);
            }
    }
    bool fringe() {
        constexpr double pitch = CityPage::step;
        int left = int(floor(std::min(from.x, point.x) / pitch)) - 3;
        int top = int(floor((std::min(from.z, point.z) - townOffset) / pitch)) - 3;
        int width = int(floor(std::max(from.x, point.x) / pitch)) - left + 5;
        int height = int(floor((std::max(from.z, point.z) - townOffset) / pitch)) - top + 5;
        if (width * height > 1280)
            return false;
        nodes.resize(width * height);
        for (int j = 0; j < height; ++j) {
            if (stopped(stop))
                return false;
            for (int i = 0; i < width; ++i) {
                int id = j * width + i;
                nodes[id].p = {(left + i) * pitch, 0., townOffset + (top + j) * pitch};
                auto connect = [&](int back, int axis) {
                    auto edge = streetEdge(nodes[back].p, nodes[id].p);
                    if (edge.lane && !edge.bridge)
                        link(back, id, axis);
                };
                if (i > 0)
                    connect(id - 1, 0);
                if (j > 0)
                    connect(id - width, 1);
            }
        }
        return true;
    }
    struct State {
        double cost = 1.e18;
        int parent = -1;
    };
    // Arrival direction is part of the state. A right-angle turn costs
    // time, and a lane behind the car must not induce a mid-block reversal.
    RoadPlan route() {
        if (source.delta > 23. || goal.delta > 56. || source.first < 0 || goal.first < 0 ||
            flat(goal.p, source.p) < 9.)
            return {};
        int corner = -1;
        double joint = 0.;
        for (int end : {goal.first, goal.second})
            if (flat(goal.p, nodes[end].p) < 10.) {
                corner = end;
                double cross = 3.4;
                for (int other : nodes[end].out) {
                    if (other < 0)
                        continue;
                    auto sample = roadSample(mix(nodes[end].p, nodes[other].p, .35));
                    cross = std::max(cross, double(sample.width));
                }
                joint = std::min(20., cross + 4.2);
                break;
            }
        std::vector<State> states(nodes.size() * 4);
        using Entry = std::pair<double, int>;
        std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> queue;
        auto relax = [&](int at, int d, int parent, double cost) {
            auto key = at * 4 + d;
            if (cost >= states[key].cost)
                return;
            states[key] = {cost, parent};
            queue.emplace(cost, key);
        };
        double best = 1.e18;
        int last = -1;
        auto penalty = [&](V d) {
            double q = unit(horizontal(d)).Dot(face);
            return q < -.48 ? 218. : q < .5 ? 12. : 0.;
        };
        if (source.first == goal.first && source.second == goal.second)
            best = flat(source.p, goal.p) + penalty(goal.p - source.p);
        for (int node : {source.first, source.second}) {
            int d = node == source.second ? source.axis : source.axis + 2;
            auto dir = nodes[source.second].p - nodes[source.first].p;
            double travel = flat(source.p, nodes[node].p);
            relax(node, d, -1, travel + penalty(d == source.axis ? dir : -dir));
        }
        while (!queue.empty()) {
            auto [cost, key] = queue.top();
            queue.pop();
            if (cost >= best || stopped(stop))
                break;
            if (cost > states[key].cost)
                continue;
            int at = key / 4, dir = key % 4;
            auto& node = nodes[at];
            if (at == corner) {
                best = cost;
                last = key;
                break;
            }
            for (int d = 0; d < 4; ++d) {
                int next = node.out[d];
                if (next < 0 || d == (dir ^ 2))
                    continue;
                double turn = d == dir ? 0. : 28.;
                if (turn && states[key].parent < 0 && flat(source.p, node.p) < 8.)
                    turn += 270.;
                double via = cost + turn;
                if (corner < 0 &&
                    ((at == goal.first && next == goal.second) || (at == goal.second && next == goal.first))) {
                    double value = via + flat(node.p, goal.p);
                    if (value < best) {
                        best = value;
                        last = key;
                    }
                } else
                    relax(next, d, key, via + flat(node.p, nodes[next].p));
            }
        }
        if (stopped(stop) || best > 1.e16)
            return {};
        std::vector<V> path;
        for (int i = last; i >= 0; i = states[i].parent)
            path.push_back(nodes[i / 4].p);
        std::reverse(path.begin(), path.end());
        if (path.empty() || flat(path.front(), source.p) > .02)
            path.insert(path.begin(), source.p);
        if (corner < 0 || last < 0)
            path.push_back(goal.p);
        if (path.size() < 2)
            return {};
        if (corner >= 0) {
            V end = path.back(), before = path[path.size() - 2];
            auto delta = horizontal(end - before);
            if (flat(end, before) > joint + 4.)
                path.back() = end - unit(delta) * joint;
        }
        if (!town) {
            for (size_t i = 1; i < path.size(); ++i)
                if (stopped(stop) || !streetGrade(path[i - 1], path[i]))
                    return {};
        }
        return pinnedRoad(std::move(path), point);
    }
};

RoadPlan port(V pos, V face, V goal) {
    auto lane = harbourLane(pos);
    auto a = lane.cue(pos, face), b = lane.cue(goal, face);
    if (a.off > 23. || b.off > 28.)
        return {};
    double end = b.progress;
    if (end < a.progress)
        end += lane.lengths.back();
    if (end - a.progress < 9.)
        return {};
    std::vector<V> path;
    for (double s = a.progress; s < end - .1; s += 2.)
        path.push_back(lane.sample(s));
    path.push_back(lane.sample(end));
    return pinnedRoad(std::move(path), goal, true);
}
RoadPlan along(const std::vector<V>& path, V position, V face, V goal) {
    Snap start, end;
    for (int i = 1; i < int(path.size()); ++i) {
        start.check(i - 1, i, 0, path[i - 1], path[i], position, face);
        end.check(i - 1, i, 0, path[i - 1], path[i], goal);
    }
    if (start.delta > 10. || end.delta > 24. || flat(start.p, end.p) < 9.)
        return {};
    std::vector<V> way{start.p};
    auto emit = [&](V p) {
        if (flat(way.back(), p) > .05)
            way.push_back(p);
    };
    if (start.first < end.first)
        for (int i = start.second; i <= end.first; ++i)
            emit(path[i]);
    else if (start.first > end.first)
        for (int i = start.first; i >= end.second; --i)
            emit(path[i]);
    emit(end.p);
    return pinnedRoad(std::move(way), goal);
}
} // namespace

RoadPlan pinStreet(V pos, V face, V goal, const std::atomic_bool* stop) {
    double distance = flat(pos, goal);
    if (distance > 2500. || distance < 8. || stopped(stop))
        return {};
    if (flat(pos, initial) < 480.) {
        for (int side : {-1, 1}) {
            auto link = Esplanade::route(side);
            std::vector<V> coast{V{14., 0., 116.}};
            coast.insert(coast.end(), link.begin(), link.end());
            auto plan = along(coast, pos, face, goal);
            if (plan.active())
                return plan;
        }
        auto plan = port(pos, face, goal);
        if (plan.active())
            return plan;
    }
    for (const auto& town : nearbyTowns(pos, 148.)) {
        auto inside = [&](V p, double radius) {
            auto q = town.local(p);
            return std::abs(q.x) <= town.halfX() + radius && std::abs(q.z) <= town.halfZ() + radius;
        };
        if (!inside(pos, 24.) || !inside(goal, 56.))
            continue;
        LocalGrid grid{{}, pos, face, goal, {}, {}, false, stop};
        grid.centre(town);
        auto plan = grid.route();
        if (plan.active())
            return plan;
    }
    LocalGrid grid{{}, pos, face, goal, {}, {}, false, stop};
    if (grid.fringe()) {
        auto plan = grid.route();
        if (plan.active())
            return plan;
    }
    if (stopped(stop))
        return {};
    // Country roads use the polyline that is actually graded into the
    // terrain. A bridge crossing never adds a turn into the road below.
    auto links = roadNetwork((pos + goal) * .5, distance * .5 + 182.);
    for (auto& arc : links.routes) {
        if (stopped(stop))
            return {};
        auto plan = along(arc.path, pos, face, goal);
        if (plan.active())
            return plan;
    }
    return {};
}
} // namespace tide
