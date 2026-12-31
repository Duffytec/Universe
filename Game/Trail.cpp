#include "ScoutPilot.h"
#include "Landscape.h"
#include "Parking.h"
#include "RangeDeck.h"
#include <queue>
#include <type_traits>

namespace tide {
namespace {
struct Corridor {
    double range = 0., pitch = 0., drop = 0.;
};
// The survey walks just one braking horizon. Most updates see a clear
// corridor and never need to fan out or run a global search.
Corridor inspect(const Game& g, V start, double yaw, double reach) {
    const auto f = forward(yaw);
    const bool moon = g.luna.landed;
    const bool wet = g.site() < 2;
    const double steep = moon ? .35 : g.alpine ? .41 : .52;
    double last = g.floorAt(start);
    V previous = start;
    Corridor path;
    for (double d = 0.; d < reach - .05;) {
        double step = std::min(d < 6. ? 1.3 : d < 18. ? 2.35 : 3.55, reach - d);
        d += step;
        V at = start + f * d;
        at.y = g.floorAt(at);
        double slope = (at.y - last) / step;
        if (std::abs(slope) > steep || (wet && g.waterAt(at) > at.y + .33) ||
            !g.clearSurface(at, previous, Mode::Car))
            return path;
        if (!moon && wet && g.site() == 0 && g.traffic.total()) {
            if (g.traffic.fleet.blocks(at, .72))
                return path;
        }
        path.range = d;
        path.pitch = std::max(path.pitch, std::abs(slope));
        path.drop = std::max(path.drop, -slope);
        last = at.y;
        previous = at;
    }
    path.range = reach;
    return path;
}
} // namespace
// Sample a parking footprint, not a single point in a cliff face. Search
// at most 14 m and favour the approach side when two spots are comparable.
bool ScoutPilot::parkingSpot(const Game& g, V& dest) {
    const double limit = g.alpine ? .333 : g.luna.landed ? .29 : .37;
    auto safe = [&](V q) {
        for (int i = 0; i < 8; ++i)
            if (std::abs(g.floorAt(q + forward(pi * .25 * i) * 1.56) - q.y) > limit * 1.56)
                return false;
        return true;
    };
    if (safe(dest))
        return true;
    double course = azimuth(g.car.pos - dest);
    for (double r = 1.5; r < 14.1; r += 1.5) {
        for (int n = 0; n < 24; ++n) {
            double offset = ((n + 1) / 2) * (n % 2 == 0 ? -1. : 1.) * pi / 12.;
            V p = dest + forward(course + offset) * r;
            p.y = g.floorAt(p);
            if (safe(p) && g.clearSurface(p, p, Mode::Car) && g.waterAt(p) < p.y + .25) {
                dest = p;
                return true;
            }
        }
    }
    return false;
}
// The worker owns only an immutable snapshot of the parked bodies. Moving
// traffic and the instantaneous sea state are checked again at the wheel.
// Keep roughly half a metre above mean sea level in the route preview.
struct EarthProbe {
    const Departure& from;
    const Pilot& car;
    static constexpr bool alpine = false;
    V goal;
    double radius;
    explicit EarthProbe(const Departure& d, V end)
        : from(d), car(d.car), goal(end), radius(d.fleet.current.bicycle() ? 1.2
                                                 : d.fleet.current.bus()   ? 4.15
                                                                           : 2.68) {}
    double floorAt(V q) const { return RangeDeck::surface(q, earthFloor(q.x, q.z)); }
    bool free(V q, double r) const {
        double margin = std::min(flat(q, car.pos), flat(q, goal));
        r = std::min(r, (from.fleet.current.bicycle() ? .83 : 1.94) + .34 * margin);
        if (!std::isfinite(q.y) || q.y < -1.46 || RangeDeck::blocks(q, r, 104.) ||
            cityObstacle(q, r, &from.fleet) || from.fleet.blocks(q, r) || fieldObstacle(q, r) ||
            blockedByDonor(q, r, 1.74, from.taken))
            return false;
        for (const auto& b : from.blocks)
            if (inside(b, q, r + .55))
                return false;
        return true;
    }
    RoadPlan::Reason parking(V q) const {
        if (q.y < -1.46)
            return RoadPlan::Sea;
        if (!free(q, radius))
            return RoadPlan::Occupied;
        for (int k = 0; k < 8; ++k) {
            V foot = q + forward(k * pi * .25) * 1.56;
            if (std::abs(floorAt(foot) - q.y) > .568)
                return RoadPlan::Grade;
        }
        return RoadPlan::None;
    }
    // A straight field crossing needs no grid. Keep the turning envelope
    // wide enough for the live steering controller to follow the line.
    bool traverse(V a, V b, const std::atomic_bool* stop = nullptr) const {
        double d = flat(a, b);
        int n = std::max(1, int(std::ceil(d / 1.36)));
        double last = a.y;
        for (int i = 1; i <= n; ++i) {
            if (stop && stop->load(std::memory_order_relaxed))
                return false;
            V at = mix(a, b, double(i) / n);
            at.y = floorAt(at);
            if (std::abs(at.y - last) > .41 * d / n || !free(at, radius))
                return false;
            last = at.y;
        }
        return true;
    }
};

// A short, oriented grid around difficult slopes. It is allocated only
// during planning and released as soon as the polyline is available.
// Work is split across physics ticks so that a ridge cannot block a frame.
struct TrailChart {
    static constexpr int width = 45, centre = width / 2;
    struct Cell {
        double h = 0., grade = 0., cost = 1.e9;
        int parent = -1;
        bool done = false, known = false, open = false;
    };
    struct Entry {
        int id;
        double score;
        bool operator<(const Entry& b) const { return score != b.score ? score > b.score : id > b.id; }
    };
    std::vector<Cell> cells;
    std::priority_queue<Entry> frontier;
    int end, goal, origin;
    V p, axis, side;
    double spacing;
    int expanded = 0;
    int best = -1;
    double miss = 1.e9, acceptable = 0.;
    V wanted;
    int trace(int j, std::vector<V>& route) {
        if (j < 0 || j == origin)
            return -1;
        for (; j != origin; j = cells[j].parent)
            route.push_back(position(j));
        std::reverse(route.begin(), route.end());
        return 1;
    }
    template <typename Ground> TrailChart(const Ground& g, V dest, V request) : wanted(request) {
        p = g.car.pos;
        double angle = azimuth(dest - p);
        double range = flat(dest, p);
        constexpr bool earth = std::is_same_v<Ground, EarthProbe>;
        acceptable = earth ? 0. : std::min(30., flat(wanted, p) * .52);
        int count = std::clamp(int(std::ceil(range / 2.42)), 1, earth ? 1034 : 75);
        spacing = range / count;
        axis = forward(angle) * spacing;
        side = right(angle) * spacing;
        origin = centre + 5 * width;
        goal = origin + count * width;
        end = width * (count + 11);
        cells.resize(end);
        auto& root = cells[origin];
        root.h = g.floorAt(p);
        root.known = root.open = true;
        root.cost = 0.;
        frontier.push({origin, 0.});
    }
    V position(int i) const {
        V v = p + axis * (i / width - 5.) + side * (i % width - centre);
        v.y = cells[i].h;
        return v;
    }
    template <typename Ground> bool sample(const Ground& g, int i) {
        auto& c = cells[i];
        if (c.known)
            return c.open;
        V q = position(i);
        q.y = c.h = g.floorAt(q);
        c.known = true;
        if constexpr (std::is_same_v<Ground, EarthProbe>) {
            if (!g.free(q, g.radius))
                return false;
        } else if (!g.clearSurface(q, q, Mode::Car))
            return false;
        double maxSlope = std::is_same_v<Ground, EarthProbe> ? .43 : g.alpine ? .49 : .585;
        V dx{1.22, 0., 0.}, dz{0., 0., 1.22};
        double x = g.floorAt(q + dx) - g.floorAt(q - dx), z = g.floorAt(q + dz) - g.floorAt(q - dz);
        c.grade = std::hypot(x, z) / 2.44;
        c.open = c.grade < maxSlope;
        return c.open;
    }
    // Return 0 while planning, 1 when complete, -1 for a disconnected goal.
    template <typename Ground> int advance(const Ground& g, std::vector<V>& route) {
        constexpr bool earth = std::is_same_v<Ground, EarthProbe>;
        constexpr int directions[]{-1, 0, 1};
        for (int budget = 0; budget < 12 && !frontier.empty(); ++budget) {
            int i = frontier.top().id;
            frontier.pop();
            auto& cur = cells[i];
            if (cur.done)
                continue;
            cur.done = true;
            if (i == goal)
                return trace(miss + .1 < flat(position(i), wanted) ? best : goal, route);
            double d0 = flat(position(i), wanted);
            if (d0 < miss && cur.grade < .34 && i != origin && d0 < acceptable) {
                V q = position(i);
                bool safe = true;
                for (int k = 0; k < 8 && safe; ++k)
                    safe =
                        std::abs(g.floorAt(q + forward(k * pi / 4.) * 1.56) - q.y) < (g.alpine ? .519 : .577);
                if (safe) {
                    best = i;
                    miss = d0;
                }
            }
            if (++expanded > (earth ? 11700 : 2400))
                return trace(best, route);
            for (int y : directions)
                for (int x : directions) {
                    int j = i + x + y * width;
                    if (j == i || j < 0 || j >= end || i % width + x < 0 || i % width + x >= width ||
                        cells[j].done)
                        continue;
                    if (!sample(g, j))
                        continue;
                    auto& cell = cells[j];
                    double d = (x && y) ? 1.41421356 : 1.;
                    double slope = std::abs(cell.h - cur.h) / (spacing * d);
                    if (slope > (g.alpine ? .415 : .509))
                        continue;
                    double cost = cur.cost + d * (1. + 4. * slope * slope + 4. * cell.grade * cell.grade);
                    if (cur.parent >= 0 && (i - cur.parent) != j - i)
                        cost += .34;
                    if (cost >= cell.cost)
                        continue;
                    if constexpr (earth) {
                        if (!g.traverse(position(i), position(j)))
                            continue;
                    }
                    cell.cost = cost;
                    cell.parent = i;
                    double h = std::hypot(j % width - centre, j / width - goal / width);
                    frontier.push({j, cost + h * 1.39});
                }
        }
        return frontier.empty() ? trace(best, route) : 0;
    }
};
const char* RoadPlan::refusal() const {
    switch (reason) {
    case Distance:
        return "请在 8 至 2500 米内选点";
    case Sea:
        return "目标在水中，请点选陆地";
    case Occupied:
        return "停靠空间不足，请挪开选点";
    case Grade:
        return "目标太陡，请选平缓地面";
    case Turning:
        return "调头空间不足，请先手动驶离";
    case Nowhere:
        return limit ? "搜索到达上限，请分段选点" : "附近没有通路，请换方向";
    default:
        return "无法抵达，请换一处平地";
    }
}
RoadPlan Departure::acrossCountry(V pin, const std::atomic_bool* stop) const {
    double range = flat(car.pos, pin);
    auto aborted = [&] { return stop && stop->load(std::memory_order_relaxed); };
    RoadPlan refusal;
    if (aborted())
        return {};
    if (!(range >= 8. && range <= 2500.)) {
        refusal.reason = RoadPlan::Distance;
        return refusal;
    }
    EarthProbe ground(*this, pin);
    V goal = pin;
    goal.y = ground.floorAt(goal);
    // Never replace a blocked selection with an unrelated free-roam trip.
    refusal.reason = ground.parking(goal);
    if (refusal.reason != RoadPlan::None)
        return refusal;
    if (fleet.current.bus())
        return coachTrail(goal, stop);
    std::vector<V> path;
    if (ground.traverse(car.pos, goal, stop))
        path = {car.pos, goal};
    else {
        if (aborted())
            return {};
        TrailChart chart(ground, goal, goal);
        int result = 0;
        while (!aborted() && !result)
            result = chart.advance(ground, path);
        if (aborted())
            return {};
        if (result != 1) {
            refusal.reason = RoadPlan::Nowhere;
            refusal.limit = !chart.frontier.empty();
            return refusal;
        }
        // Shorten the polyline only along visible, swept ground. Keep the
        // furthest reachable point before each bend, including the exact pin.
        std::vector<V> line{car.pos};
        for (size_t i = 0; i < path.size();) {
            if (aborted())
                return {};
            size_t j = std::min(path.size() - 1, i + 11);
            while (j > i && !ground.traverse(line.back(), path[j], stop))
                --j;
            line.push_back(path[j]);
            i = j + 1;
        }
        path = std::move(line);
    }
    if (aborted())
        return {};
    auto plan = pinnedRoad(std::move(path), pin, true);
    if (plan.active()) {
        plan.trail = true;
        plan.destination = "越野航点";
        if (!alignTrail(plan, stop)) {
            refusal.reason = RoadPlan::Turning;
            return refusal;
        }
    }
    return plan;
}

void ScoutPilot::surveyTrail(const Game& g) {
    if (!chart) {
        if ((g.site() != 2 && !g.alpine) || distance < 12. || distance > 181. || std::abs(g.velocity) > 1.3)
            return;
        chart = std::make_shared<TrailChart>(g, target, requested);
        state = Plotting;
    }
    int result = chart->advance(g, waypoints);
    if (result) {
        if (result > 0) {
            target = waypoints.back();
            offset = flat(requested, target);
            distance = flat(g.car.pos, target);
        }
        state = result > 0 ? Cruise : Obstacle;
        chart.reset();
    }
}
void ScoutPilot::trail(const Game& g, bool scan) {
    input.lowRange = true;
    if (state == Obstacle || state == Hold) {
        input.brake = 1.;
        speed = 0.;
        return;
    }
    auto pos = g.car.pos;
    const bool moon = g.luna.landed;
    const bool wheels = moon || g.work.pilot;
    const double u = g.velocity, top = moon ? 6.55 : g.alpine ? 7.5 : wheels ? 9.6 : 12.;
    const double decel = moon ? .54 : g.alpine ? 1.51 : 2.42;
    bool planned = !waypoints.empty();
    double lead = std::clamp(3.4 + std::abs(u) * .53, 3.4, 7.4);
    while (next + 1 < waypoints.size() && flat(pos, waypoints[next]) < lead)
        ++next;
    auto guide = planned ? waypoints[next] : target;
    const double bearing = azimuth(guide - pos);
    if (distance < 1.94 && std::abs(u) < .62) {
        state = Hold;
        input.brake = 1.;
        speed = 0.;
        return;
    }
    if (scan) {
        const double ahead = std::min(planned ? flat(pos, guide) : distance,
                                      std::clamp(8. + u * u / (2. * decel) + std::abs(u) * .59, 14., 58.));
        if (age < .04 && std::abs(wrap(bearing - g.car.yaw)) > 2.16 && std::abs(u) < 1.2)
            gear = -1;
        const double axis = wrap(g.car.yaw + (gear < 0 ? pi : 0.));
        double best = -1.e9;
        Corridor path;
        double left = std::min(ahead, distance);
        // Deterministic tie-breaking keeps a rock between two good
        // corridors from changing the selected side on every update.
        for (int j = 0; j < 17; ++j) {
            double delta = ((j + 1) / 2) * .225 * (j % 2 == 0 ? -1. : 1.);
            double trial = wrap(bearing + delta);
            auto c = inspect(g, pos, trial, ahead);
            auto weight = c.range * (.70 + .3 * cos(delta)) - .31 * std::min(12., left) * std::abs(delta) -
                          1.1 * std::abs(wrap(axis - trial)) - c.pitch * 1.14;
            if (holdSide > 0 && delta * turnSide < 0)
                weight -= 4.5;
            if (weight > best) {
                path = c;
                best = weight;
                course = trial;
            }
            if (j == 0 && c.range >= left - .06)
                break;
            if (j >= 4 && path.range >= left - .06 && std::abs(wrap(course - bearing)) < .67)
                break;
        }
        if (std::abs(wrap(course - bearing)) > .13) {
            turnSide = wrap(course - bearing) > 0 ? 1 : -1;
            holdSide = 15;
        } else if (holdSide > 0)
            --holdSide;
        // Probe in the actual direction of travel while turning. If
        // boxed in, back away, stop and approach from a new heading.
        const auto yawGap = std::abs(wrap(axis - course));
        clear = yawGap < .093 ? path.range : inspect(g, pos, axis, ahead).range;
        if (clear >= left - .06)
            clear = 1.e4;
        if (std::abs(u) < .46 && age > gearTime &&
            (clear < 3.4 || (gear > 0 && distance < 6.2 && yawGap > 1.85) ||
             (gear < 0 && std::abs(wrap(g.car.yaw - course)) < 1.13))) {
            if (inspect(g, pos, wrap(axis + pi), 5.).range >= 3.8) {
                gear = -gear;
                gearTime = age + 2.3;
                clear = 5.;
            } else if (clear < 2.) {
                state = Obstacle;
                input.brake = 1.;
                return;
            }
        }
        limit = std::min(top, top * std::clamp(1. - 1.31 * path.pitch - .91 * path.drop, .29, 1.));
    }
    input.sprint = !moon && (gear < 0 || g.alpine || gear * g.roadPitch > .115);
    const double err = wrap(course - g.car.yaw - (gear < 0 ? pi : 0.));
    const double radius = wheels ? g.runningGear().halfBase : 2. * g.runningGear().halfBase;
    const double look = std::clamp(2.6 + std::abs(u) * .68, 2.6, 8.7);
    double k = 2. * std::sin(std::clamp(err, -1.5, 1.5)) / look;
    double desired = std::atan(radius * k) * gear;
    double response = (wheels ? .635 : .56) / (1. + .0041 * u * u);
    input.strafe = std::clamp((desired - .087 * g.turnRate * gear) / response, -1., 1.);
    double grip = moon ? .53 : g.alpine ? 1.41 : 2.71;
    double corner = std::sqrt(grip / std::max(.001, std::abs(k)));
    if (planned && next + 3 < waypoints.size()) {
        auto delta = wrap(azimuth(waypoints[next + 3] - guide) - bearing);
        corner = std::min(corner, std::sqrt(4.2 * grip / std::max(.04, std::abs(delta))));
    }
    double room = std::min(distance - 1., clear - 2.37);
    double stop = std::sqrt(std::max(.0, 2. * decel * (room - .39 * std::abs(u))));
    speed = std::min({gear < 0 ? 3.32 : limit, limit, corner, stop});
    if (speed < .18 && room > .12 && std::abs(u) < .23)
        speed = .51;
    double delta = speed - u * gear;
    if (u * gear < -.09 || delta < -.14 || speed < .11)
        input.brake = std::clamp(-delta * (moon ? .51 : .24), u * gear < -.09 || speed < .11 ? .63 : .09, 1.);
    else
        input.move = gear * std::clamp((moon ? .04 : .117) + delta * (moon ? .89 : .52), 0., 1.);
    state = distance < 10. || speed < 2. ? Brake : Cruise;
}
} // namespace tide
