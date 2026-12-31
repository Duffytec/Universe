#include "Parking.h"
#include "RoadPilot.h"
#include "Wharf.h"
#include "Landscape.h"
#include "RangeDeck.h"
#include <queue>
#include <unordered_map>

namespace tide {
namespace {
bool cancelled(const std::atomic_bool* flag) {
    return flag && flag->load(std::memory_order_relaxed);
}
V planar(V p) {
    p.y = 0.;
    return p;
}
double length2(V p) {
    return p.x * p.x + p.z * p.z;
}
// Travel between the gantry rail and the container yard. A bus leaving the
// eastern stand uses a pair of large-radius bends to reach the back aisle.
RoadPlan terminal(const Berth& port, Pilot car) {
    auto q = port.local(car.pos);
    std::vector<V> way{car.pos};
    if (q.x < 0.) {
        way.push_back(port.point(97., port.coachZ));
    } else {
        constexpr double cx = 84.45, r = 12.5;
        way.push_back(port.point(cx, port.coachZ));
        for (int k = 1; k <= 16; ++k) {
            double angle = k * pi / 32.;
            way.push_back(port.point(cx + r * sin(angle), port.coachZ + r * (1. - cos(angle))));
        }
        way.push_back(port.point(cx + r, 72. - r));
        for (int k = 1; k <= 16; ++k) {
            double a = k * pi / 32.;
            way.push_back(port.point(cx + r * cos(a), 72. - r + r * sin(a)));
        }
        way.push_back(port.point(-95., 72.));
    }
    auto result = localRoad(std::move(way), false);
    result.destination = "港口接驳线";
    return result;
}
// Stop on an existing yard aisle. The cut is computed in lane metres
// so the driver keeps the fitted bends and need not reverse a coach.
RoadPlan yardStop(const RoadPlan& lane, Pilot car, V goal) {
    if (!lane.active())
        return {};
    auto start = lane.cue(car.pos, forward(car.yaw));
    auto finish = lane.cue(goal, forward(car.yaw));
    if (finish.off > 24.)
        return {};
    double end = finish.progress;
    if (lane.circuit && end < start.progress)
        end += lane.lengths.back();
    if (end - start.progress < 8.)
        return {};
    std::vector<V> path;
    double from = std::max(0., start.progress - (lane.circuit ? 24. : 0.));
    path.push_back(lane.sample(from));
    for (double shift : {0., lane.lengths.back()}) {
        if (shift >= end)
            break;
        for (size_t i = 0; i < lane.line.size(); ++i) {
            double s = shift + lane.lengths[i];
            if (s > from + .08 && s < end - .08 && flat(path.back(), lane.line[i]) > .05)
                path.push_back(lane.line[i]);
        }
    }
    path.push_back(lane.sample(end));
    return pinnedRoad(std::move(path), goal, true);
}
struct StartLane {
    V centre{}, normal{};
    double width = 0.;
};
StartLane nearest(Pilot car) {
    // Look through both ends of a perpendicular bay. Also try its sides
    // for streets with parallel spaces. Offset is measured from the road.
    double best = 1.e9;
    StartLane out;
    for (V d : {forward(car.yaw), -forward(car.yaw), right(car.yaw), -right(car.yaw)}) {
        for (int m = 0; m <= 48; ++m) {
            auto p = car.pos + d * double(m);
            auto s = roadSample(p);
            if (!s.paved(1.1))
                continue;
            V offset{s.dx, 0., s.dz};
            double r = length(offset);
            if (r < .08)
                continue;
            V n = offset / r;
            if (std::abs(n.Dot(d)) < .76)
                continue;
            V centre = p - offset;
            double priority = flat(centre, car.pos) + (1. - std::abs(d.Dot(forward(car.yaw)))) * 6.;
            if (priority < best) {
                best = priority;
                out = {centre, n, s.width};
            }
            break;
        }
    }
    return out;
}
RoadPlan straight(StartLane road, int side) {
    V r = road.normal * double(side), f{r.z, 0., -r.x};
    V lane = road.centre + r * std::clamp(.47 * road.width, 1.28, 2.35);
    std::vector<V> points;
    for (double d = -12.; d < 361.; d += 3.) {
        V q = lane + f * d;
        auto s = roadSample(q);
        if (!s.paved(.52)) {
            if (d < 0.)
                continue;
            break;
        }
        points.push_back(q);
    }
    return localRoad(std::move(points), false);
}

// Hybrid search on a small, bounded local lattice. Each edge integrates
// a constant-curvature bicycle arc forward or in reverse. The grid is for
// dominance checks only. Pose and contact samples stay in world metres.
struct ExitSearch {
    bool dirt = false;
    const Departure& from;
    const std::atomic_bool* stop;
    V start;
    double base, step;
    double angle = pi / 9.;
    explicit ExitSearch(const Departure& d, const std::atomic_bool* flag)
        : from(d), stop(flag), start(d.car.pos), base(2. * d.axle / 1.044),
          step(d.fleet.current.bicycle() ? .872 : std::max(1.81, base * .641)) {}
    struct Node {
        V rear;
        double yaw, cost;
        int parent = -1, gear = 0, steer = 0;
    };
    struct Candidate {
        double f;
        int index;
        bool operator<(const Candidate& other) const {
            return f != other.f ? f > other.f : index > other.index;
        }
    };
    struct Join {
        V p;
        double yaw;
    };
    std::vector<Join> entries;
    bool clear(V p, double yaw) const {
        V axis = forward(yaw);
        const bool bike = from.fleet.current.bicycle();
        bool coach = dirt && from.fleet.current.bus();
        const double half = bike ? .57 : coach ? 5.08 : 1.16;
        const double r = coach ? 2.48 : (bike ? .34 : 1.19) + (dirt ? .34 : 0.);
        double offsets[] = {0., half, -half, half * .5, -half * .5};
        for (int i = 0; i < (coach ? 5 : 3); ++i) {
            double offset = offsets[i];
            V test = p + axis * offset;
            if (dirt) {
                test.y = earthFloor(test.x, test.z);
                if (test.y < -1.46 || RangeDeck::blocks(test, r, 104.) ||
                    (coach && std::abs(p.y - test.y) > .25 + std::abs(offset) * .228))
                    return false;
            }
            test.y += .036;
            if (cityObstacle(test, r, &from.fleet) || from.fleet.blocks(test, r) || fieldObstacle(test, r) ||
                blockedByDonor(test, r, 1.74, from.taken))
                return false;
            for (const auto& b : from.blocks)
                if (inside(b, test, bike ? .44 : 1.73))
                    return false;
        }
        return true;
    }
    bool drive(Node current, int gear, int turn, Node& next) const {
        next = current;
        next.gear = gear;
        next.steer = turn;
        double dy = angle * turn * gear / 3.;
        for (int j = 0; j < 3; ++j) {
            next.rear += forward(next.yaw + dy * .5) * (gear * step / 3.);
            next.yaw = wrap(next.yaw + dy);
            V p = next.rear + forward(next.yaw) * from.axle;
            p.y = earthFloor(p.x, p.z);
            if (p.y < (dirt ? -1.45 : -.52) || std::abs(p.y - next.rear.y) > (dirt ? .422 * step / 3. : .437) ||
                !clear(p, next.yaw))
                return false;
            next.rear.y = p.y;
        }
        next.cost +=
            step * (gear < 0 ? 1.34 : 1.) + .17 * std::abs(turn) + .38 * std::abs(turn - current.steer);
        if (current.gear && current.gear != gear)
            next.cost += 5.8;
        return true;
    }
    uint32_t key(const Node& n) const {
        auto p = n.rear - start;
        unsigned x = unsigned(512 + std::lround(p.x * 1.15)), z = unsigned(512 + std::lround(p.z * 1.15));
        unsigned a = unsigned(18 + std::lround(n.yaw / angle)) % 18;
        return x | (z << 10) | (a << 20) | (n.gear < 0 ? 1u << 25 : 0u);
    }
    double score(const Node& n, bool& joined) const {
        auto p = n.rear + forward(n.yaw) * from.axle;
        double d = 1.e8;
        joined = false;
        for (auto& goal : entries) {
            auto delta = planar(p - goal.p);
            double d2 = length2(delta);
            if (d2 > d * d)
                continue;
            double angle = std::abs(wrap(n.yaw - goal.yaw));
            if (d2 < 1.04 && angle < .218) {
                joined = true;
                return 0.;
            }
            d = std::min(d, sqrt(d2) + angle * std::min(4.5, base * 1.64));
        }
        return d;
    }
    // The coach is longer than many gaps on an ordinary car route.
    // Search steering arcs directly. Keep the search bounded in both
    // distance and memory, release all scratch state with the worker.
    RoadPlan coachTrail(V goal) {
        dirt = true;
        const double reach = flat(start, goal);
        auto centre = [&](const Node& n) { return n.rear + forward(n.yaw) * from.axle; };
        auto code = [&](const Node& n) {
            V p = n.rear - start;
            auto cell = [](double x) { return uint64_t(16384 + std::lround(x * .73)) & 32767u; };
            return cell(p.x) | (cell(p.z) << 15) |
                   (uint64_t((36 + int(std::lround(n.yaw / (pi / 18.)))) % 36) << 30) |
                   (uint64_t(n.gear < 0) << 36);
        };
        std::priority_queue<Candidate> open;
        std::unordered_map<uint64_t, double> best;
        std::vector<Node> nodes;
        nodes.reserve(1536);
        best.reserve(1536);
        nodes.push_back({start - forward(from.car.yaw) * from.axle, from.car.yaw, 0.});
        open.push({0., 0});
        const double stride = step;
        const int budget = std::min(5200, 750 + int(reach * 7.));
        int expanded = 0;
        while (!open.empty() && expanded++ < budget) {
            auto v = open.top();
            open.pop();
            auto n = nodes[v.index];
            if (cancelled(stop))
                return {};
            if (n.parent >= 0 && n.cost > best[code(n)] + .05)
                continue;
            double distance = flat(centre(n), goal);
            step = std::clamp(distance, 1.8, stride);
            angle = (pi / 18.) * step / stride;
            for (int gear : {1, -1}) {
                if (gear < 0 && n.cost > 42.)
                    continue;
                for (int turn : {0, 1, -1, 2, -2}) {
                    Node next;
                    if (!drive(n, gear, turn, next))
                        continue;
                    next.parent = v.index;
                    V delta = goal - centre(next);
                    double d = std::hypot(delta.x, delta.z);
                    double error = std::abs(wrap(azimuth(delta) - next.yaw));
                    if (d < .88 && gear > 0) {
                        std::vector<Node> path;
                        for (;;) {
                            path.push_back(next);
                            if (next.parent < 0)
                                break;
                            next = nodes[next.parent];
                        }
                        std::reverse(path.begin(), path.end());
                        size_t first = 0;
                        for (size_t i = 1; i < path.size(); ++i)
                            if (path[i].gear < 0)
                                first = i;
                        std::vector<V> line;
                        for (size_t i = first; i < path.size(); ++i)
                            line.push_back(centre(path[i]));
                        auto result = pinnedRoad(std::move(line), goal, true);
                        if (!result.active())
                            continue;
                        if (first) {
                            // Use one forward arc to finish repositioning.
                            for (size_t k = 0; k <= first + 1; ++k)
                                result.departure.push_back({path[k].rear, path[k].yaw, path[k].gear});
                        }
                        result.trail = true;
                        result.destination = "越野航点";
                        return result;
                    }
                    if (next.cost > reach * 1.78 + 145. || d > reach + 76.)
                        continue;
                    auto [where, inserted] = best.emplace(code(next), next.cost);
                    if (!inserted && where->second <= next.cost + .08)
                        continue;
                    where->second = next.cost;
                    open.push({next.cost + 1.64 * d + std::min(9., .81 * d) * error, int(nodes.size())});
                    nodes.push_back(next);
                }
            }
        }
        RoadPlan refusal;
        refusal.reason = RoadPlan::Nowhere;
        refusal.limit = !open.empty();
        return refusal;
    }
    bool connect(RoadPlan& plan) {
        if (!plan.active() || cancelled(stop))
            return false;
        entries.clear();
        double max = plan.lengths.back();
        auto near = plan.cue(start, forward(from.car.yaw));
        if (near.off > 90.)
            return false;
        for (double s = std::max(0., near.progress - 26.);
             s <= std::min(max - (dirt ? 2. : 12.), near.progress + 41.); s += .84) {
            V q = plan.sample(s);
            double yaw = azimuth(planar(plan.sample(s + 1.) - plan.sample(s - 1.)));
            if (!plan.laneCentre)
                q += right(yaw) * 1.43;
            entries.push_back({q, yaw});
        }
        if (entries.empty())
            return false;
        std::vector<Node> list;
        list.reserve(768);
        std::priority_queue<Candidate> open;
        std::unordered_map<uint32_t, double> best;
        best.reserve(512);
        list.push_back({start - forward(from.car.yaw) * from.axle, from.car.yaw, 0.});
        open.push({0., 0});
        int expanded = 0;
        while (!open.empty() && expanded < 1860) {
            auto v = open.top();
            open.pop();
            Node here = list[v.index];
            if ((++expanded % 32) == 0 && cancelled(stop))
                return false;
            if (here.parent >= 0 && here.cost > best[key(here)] + .05)
                continue;
            for (int gear : {1, -1})
                for (int turn : {0, 1, -1}) {
                    Node n;
                    if (!drive(here, gear, turn, n))
                        continue;
                    auto code = key(n);
                    auto [prev, fresh] = best.emplace(code, n.cost);
                    if (!fresh && prev->second <= n.cost + .05)
                        continue;
                    prev->second = n.cost;
                    n.parent = v.index;
                    bool finished = false;
                    double h = score(n, finished);
                    if (finished) {
                        std::vector<RoadPlan::ExitPoint> path;
                        for (;;) {
                            path.push_back({n.rear, n.yaw, n.gear});
                            if (n.parent < 0)
                                break;
                            n = list[n.parent];
                        }
                        plan.departure.assign(path.rbegin(), path.rend());
                        return true;
                    }
                    if (n.cost > 130.)
                        continue;
                    open.push({n.cost + (from.fleet.current.bicycle() ? 1.95 : 1.51) * h, int(list.size())});
                    list.push_back(n);
                }
        }
        return false;
    }
};
} // namespace
RoadPlan Departure::coachTrail(V goal, const std::atomic_bool* stop) const {
    return ExitSearch(*this, stop).coachTrail(goal);
}
bool Departure::alignTrail(RoadPlan& route, const std::atomic_bool* stop) const {
    // Use the same measured rear axle and swept forward/reverse arcs
    // as a parking exit. Reverse to turn, never to cover the whole trip.
    if (fleet.current.plant() || std::abs(wrap(azimuth(route.sample(5.) - car.pos) - car.yaw)) < .42)
        return true;
    ExitSearch search(*this, stop);
    search.dirt = true;
    return search.connect(route);
}
RoadPlan Departure::plan(V target, bool pick, const std::atomic_bool* stop, bool pinned) const {
    auto id = fleet.current.key;
    const bool town = id.source == MotorSource::Bay || id.source == MotorSource::Cycle;
    if (id.source == MotorSource::Terminal && (pick || pinned)) {
        auto* port = nearbyBerth(car.pos);
        if (port && flat(busMotor(*port).pos, car.pos) < 4.)
            return pinned ? yardStop(terminal(*port, car), car, target) : terminal(*port, car);
    }
    ExitSearch search(*this, stop);
    if (pinned) {
        if (id.source == MotorSource::Salvage && flat(car.pos, initial) < 166.) {
            auto plan = yardStop(harbourLane(car.pos), car, target);
            if (search.connect(plan))
                return plan;
        }
        V start = car.pos;
        if (town && !roadSample(car.pos).paved()) {
            auto lane = nearest(car);
            if (lane.width > 0.)
                start = lane.centre;
        }
        auto plan = pinStreet(start, forward(car.yaw), target, stop);
        if (!plan.active() || !search.connect(plan))
            return {};
        return plan;
    }
    if (id.source == MotorSource::Salvage && pick && flat(car.pos, initial) < 166.) {
        auto route = harbourLane(car.pos);
        if (search.connect(route))
            return route;
    }
    if (town && !roadSample(car.pos).paved()) {
        auto lane = nearest(car);
        if (lane.width > 0.) {
            if (!pick) {
                auto plan = planRoad(lane.centre, forward(car.yaw), target, false, stop);
                if (search.connect(plan))
                    return plan;
            } else {
                auto front = straight(lane, 1), back = straight(lane, -1);
                if (!front.active() ||
                    (back.active() && front.lengths.back() < 67. && back.lengths.back() > front.lengths.back()))
                    std::swap(front, back);
                if (search.connect(front))
                    return front;
                if (search.connect(back))
                    return back;
            }
        }
    }
    auto route = planRoad(car.pos, forward(car.yaw), target, pick, stop);
    if (route.active() && route.cue(car.pos, forward(car.yaw)).off > 5. && !search.connect(route))
        return {};
    return route;
}

Control RoadPilot::exitBay(const Game& g, const RoadPlan& route, double dt) {
    const auto& path = route.departure;
    Control c;
    c.lowRange = g.cycling() || route.trail;
    const double base = 2. * g.runningGear().halfBase;
    auto f = forward(g.car.yaw), r = right(g.car.yaw);
    auto rear = g.car.pos - f * (.522 * base);
    double speed = std::abs(g.velocity);
    if (exitStep >= path.size()) {
        state = Cruise;
        return c;
    }
    const int gear = path[exitStep].gear;
    backing = gear < 0;
    auto tangent = [&](size_t n) { return unit(planar(path[n].rear - path[n - 1].rear)); };
    auto left = [&]() { return (path[exitStep].rear - rear).Dot(tangent(exitStep)); };
    while (exitStep + 1 < path.size() && path[exitStep + 1].gear == gear && left() <= .06)
        ++exitStep;
    double free = left();
    size_t last = exitStep;
    while (last + 1 < path.size() && path[last + 1].gear == gear && free < 8.) {
        free += flat(path[last].rear, path[last + 1].rear);
        ++last;
    }
    V next = path[exitStep].rear;
    double preview = 1.47 + .31 * speed, remaining = preview - left();
    if (remaining <= 0.)
        next += tangent(exitStep) * remaining;
    else {
        size_t i = exitStep;
        for (; i < last && remaining > 0.; ++i) {
            double ds = flat(path[i].rear, path[i + 1].rear);
            next = mix(path[i].rear, path[i + 1].rear, std::min(1., remaining / ds));
            remaining -= ds;
        }
        if (remaining > 0.)
            next += forward(path[last].yaw) * (gear * remaining);
    }
    V aim = planar(next - rear);
    double curve = 2. * aim.Dot(r) / std::max(.45, length2(aim));
    double angle = atan(curve * base);
    double response = .56 / (1. + g.velocity * g.velocity * .0041);
    c.strafe = std::clamp(angle / response, -1., 1.);
    if (free < .21) {
        c.brake = .8;
        if (speed < .12) {
            ++exitStep;
            changeDelay = .31;
            if (exitStep >= path.size()) {
                state = Cruise;
                senseIn = steerIn = 0.;
                stuck = stopped = 0.;
            }
        }
        return c;
    }
    // Depart slowly and wait for a gap. The plan knows immovable objects
    // only, so an approaching road user can still interrupt the manoeuvre.
    senseIn -= dt;
    waitForGap = std::max(0., waitForGap - dt);
    if (senseIn <= 0.) {
        senseIn += .085;
        const auto& flow = g.traffic;
        for (int i = flat(g.car.pos, initial) < 600. ? 0 : Traffic::count; i < flow.total(); ++i) {
            if (!flow.available(i))
                continue;
            auto other = flow.pose(i);
            V rel = other.pos - g.car.pos;
            if (length2(rel) > 21. * 21. || fabs(rel.y) > 2.3)
                continue;
            V dv = forward(other.yaw) * flow.speed(i) - f * (gear * 1.57);
            double t = std::clamp(-rel.Dot(dv) / std::max(.1, length2(dv)), .0, 1.12);
            if (t <= .014 || rel.Dot(f) * gear < -.6)
                continue;
            V side = right(other.yaw), fwd = forward(other.yaw);
            auto delta = rel + dv * t;
            double cs = std::abs(fwd.Dot(f)), sn = std::abs(fwd.Dot(r));
            const double extent = 2.39 + 2.34 * cs + 1.03 * sn, across = 1.11 + 2.34 * sn + 1.03 * cs;
            if (std::abs(delta.Dot(f)) < extent && std::abs(delta.Dot(r)) < across &&
                std::abs(delta.Dot(fwd)) < extent && std::abs(delta.Dot(side)) < across)
                waitForGap = .26;
        }
    }
    if (backing && waitForGap > .01 && speed < .15 && last + 1 == path.size() && free < 2.6) {
        auto cue = route.cue(g.car.pos, f);
        if (cue.off < 1.32 && cue.direction.Dot(f) > .953) {
            state = Cruise;
            senseIn = steerIn = stuck = stopped = 0.;
            backing = false;
            c.brake = .55;
            return c;
        }
    }
    double v = std::min(gear > 0 ? 1.82 : 1.39, sqrt(4.25 * std::max(.02, free - .1)));
    changeDelay = std::max(0., changeDelay - dt);
    if (waitForGap > 0. || changeDelay > 0. ||
        (speed < .25 && std::abs(g.wheelAngle - c.strafe * response) > .21))
        v = 0.;
    target = gear * v;
    double accel = std::clamp(2.72 * (v - speed) + gear * 9.81 * sin(g.roadPitch) + .18, -5., 2.);
    if (v == 0. || gear * g.velocity < -.12)
        c.brake = .77;
    else if (accel < -.06)
        c.brake = saturate(-accel / 9.64);
    else if (g.cycling()) {
        // Low range for crossing small kerbs, including a reverse start
        // against a grade. Compensate the actual rear hub reduction.
        double demand = accel + std::max(0., gear * 9.81 * sin(g.roadPitch) - 1.4);
        c.move = gear * saturate(demand / (gear > 0 ? 4.19 : 2.965));
    } else
        c.move = gear * saturate(accel / (gear > 0 ? 4.1 : 2.95));
    stuck = v > .65 && speed < .1 ? stuck + dt : 0.;
    stopped = speed < .1 ? stopped + dt : 0.;
    if (stuck > 2.6 || stopped > 25. || length2(aim) > 8. * 8.) {
        state = Blocked;
        c = {};
        c.brake = 1.;
    }
    return c;
}
} // namespace tide
