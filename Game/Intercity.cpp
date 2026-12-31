#include "Intercity.h"

namespace tide {
namespace {
uint32_t scramble(uint32_t x) {
    x = (x ^ (x >> 16)) * 0x7feb352du;
    x = (x ^ (x >> 15)) * 0x846ca68bu;
    return x ^ (x >> 16);
}
uint32_t serviceKey(const RoadNetwork& net, const RoadArc& arc) {
    return scramble(net.towns[arc.a].seed + 0x706331a9u * net.towns[arc.b].seed);
}
V level(V p) {
    return unit({p.x, 0., p.z});
}
V side(V d) {
    return {-d.z, 0., d.x};
}
struct Waypoint {
    V p;
    bool turn = false, local = false;
    int signal = 0;
    bool merge = false;
    double setback = 0.;
};
// Drive a block on the right if available. A coastal indentation may
// leave only the opposite side, or require a longer approach on Main.
bool terminal(std::vector<Waypoint>& line, const Town& t, V foot) {
    V f = level(t.p - foot), r = side(f);
    bool across = std::abs(t.u.Dot(f)) > .9;
    int sign = (across ? t.u : t.v).Dot(f) > 0. ? 1 : -1;
    int right = (across ? t.v : t.u).Dot(r) > 0. ? 1 : -1;
    int span = across ? t.nx : t.nz;
    auto street = [&](int n) { return across ? t.xStreet(n) : t.zStreet(n); };
    auto crossStreet = [&](int n) { return across ? t.zStreet(n) : t.xStreet(n); };
    auto signal = [&](int n, bool along) {
        int i = across ? n : 0, j = across ? 0 : n;
        return t.occupied(i, j) && t.occupied(i - 1, j - 1) ? (along ? 1 : 2) : 0;
    };
    auto setback = [&](int n, bool alongX) { return t.stopExtension(across ? n : 0, across ? 0 : n, alongX); };
    auto arm = [&](int k) { return (street(k) - street(-sign * span)) * sign; };
    double main = across ? 2.44 : 2.824;
    for (int k = 0; k < span; k++) {
        int a = sign * (k - span), b = a + sign;
        int lo = std::min(a, b);
        for (int hand : {1, -1}) {
            int j = right * hand > 0 ? 0 : -1;
            if (!t.occupied(across ? lo : j, across ? j : lo))
                continue;
            double cross = right * crossStreet(right * hand) - 1.671;
            double end = arm(b) - hand * (b == 0 ? (across ? 2.824 : 2.44) : 1.671);
            double start = arm(a) + hand * 1.671;
            auto p = [&](double x, double z) { return foot + r * x + f * z; };
            line.push_back({p(main, -13.), false, true});
            for (int i = 0; i <= k; ++i) {
                int n = sign * (i - span);
                int s = signal(n, across);
                if (s)
                    line.push_back({p(main, arm(n)), false, true, s, false, setback(n, across)});
            }
            line.push_back({p(main, end), true, true, signal(b, across), false, setback(b, across)});
            line.push_back({p(cross, end), true, true, 0});
            line.push_back({p(cross, start), true, true, 0});
            line.push_back({p(-main, start), true, true, signal(a, !across), true, setback(a, !across)});
            for (int i = k - 1; i > 0; --i) {
                int n = sign * (i - span);
                int s = signal(n, across);
                if (s)
                    line.push_back({p(-main, arm(n)), false, true, s, false, setback(n, across)});
            }
            line.push_back({p(-main, -13.), false, true});
            return true;
        }
    }
    return false;
}
void lane(std::vector<Waypoint>& p, const RoadArc& road, bool back) {
    int n = int(road.path.size());
    auto at = [&](int k) { return road.path[back ? n - 1 - k : k]; };
    for (int i = 1; i + 1 < n; ++i) {
        V a = at(i);
        if (flat(a, at(0)) < 23. || flat(a, at(n - 1)) < 23.)
            continue;
        V in = side(level(a - at(i - 1))), out = side(level(at(i + 1) - a));
        // The same bisector as the bridge joints. Each endpoint lies at
        // exactly the lane offset from both adjacent centreline chords.
        V shift = (in + out) * (road.width * .478 / std::max(1., 1. + in.Dot(out)));
        p.push_back({a + shift});
    }
}
bool roundTrip(ServiceRoute& route, const std::vector<Waypoint>& line) {
    auto& path = route.nodes;
    auto push = [&](V p, bool local) {
        double s = 0.;
        if (!path.empty()) {
            double ds = length(p - path.back().p);
            if (ds < .015)
                return;
            s = path.back().s + ds;
        }
        path.push_back({p, s, 0., 0., local ? 99.f : 440.f});
    };
    size_t corners = 0;
    int n = int(line.size());
    if (n < 15)
        return false;
    for (int i = 0; i < n; i++) {
        auto q = line[i];
        if (q.turn) {
            constexpr double radius = 4.43;
            V a = level(q.p - line[(i + n - 1) % n].p), b = level(line[(i + 1) % n].p - q.p);
            V centre = q.p + (b - a) * radius;
            for (int k = 0; k <= 7; k++) {
                double phase = k * pi / 14.;
                push(centre + (a * sin(phase) - b * cos(phase)) * radius, true);
                if (!k)
                    route.corners.at(corners++) = path.back().s;
                if (!k && q.signal)
                    route.stops.push_back({path.back().s - 11.4 - q.setback + radius, q.signal == 1});
                if (!k && q.merge) {
                    bool left = side(a).Dot(b) < 0.;
                    route.entries.push_back(
                        {q.p - a * (left ? 2.62 : -2.62), a, path.back().s - (left ? 8.7 : 4.53), left});
                }
            }
        } else {
            push(q.p, q.local);
            if (q.signal)
                route.stops.push_back({path.back().s - 11.4 - q.setback, q.signal == 1});
        }
    }
    n = int(path.size());
    for (int i = 0; i < n; i++) {
        auto& q = path[i];
        V before = q.p - path[(i + n - 1) % n].p, after = path[(i + 1) % n].p - q.p;
        double d = length(before) + length(after);
        V tangent = unit(before) + unit(after);
        q.yaw = float(azimuth(tangent));
        q.pitch = float(atan2(tangent.y, std::hypot(tangent.x, tangent.z)));
        double curvature = std::abs(wrap(azimuth(after) - azimuth(before))) * 2. / d;
        if (!std::isfinite(curvature) || curvature > .32 || std::abs(q.pitch) > .132)
            return false;
        q.cap2 = std::min(q.cap2, float(2.94 / std::max(.001, curvature)));
    }
    route.lap = path.back().s + length(path.back().p - path.front().p);
    if (route.lap < 250.)
        return false;
    // Bound entry speed by the next bend and comfortable braking distance.
    // Two sweeps propagate the same limit through the wrap at the seam.
    for (int i = 2 * n - 1; i >= 0; --i) {
        auto& q = path[i % n];
        const auto& next = path[(i + 1) % n];
        q.cap2 = std::min(q.cap2, float(next.cap2 + 4.1 * length(q.p - next.p)));
    }
    auto end = path.front();
    end.s = route.lap;
    path.push_back(end);
    return true;
}
} // namespace
std::shared_ptr<const ServiceRoute> ServiceRoute::make(const RoadNetwork& net, const RoadArc& road) {
    if (road.width > 5. || road.path.size() < 6)
        return {};
    auto route = std::make_shared<ServiceRoute>();
    route->key = serviceKey(net, road);
    std::vector<Waypoint> line;
    line.reserve(road.path.size() * 2 + 32);
    lane(line, road, false);
    if (!terminal(line, net.towns[road.b], road.path.back()))
        return {};
    lane(line, road, true);
    if (!terminal(line, net.towns[road.a], road.path.front()) || !roundTrip(*route, line))
        return {};
    return route;
}
Pilot ServiceRoute::at(double s, double* speed) const {
    s = cycle(s);
    auto pos = std::upper_bound(nodes.begin() + 1, nodes.end() - 1, s,
                                [](double x, const Knot& p) { return x < p.s; });
    const auto& a = pos[-1];
    const auto& b = *pos;
    double t = saturate((s - a.s) / (b.s - a.s));
    if (speed)
        *speed = sqrt(a.cap2 + t * (b.cap2 - a.cap2));
    return {mix(a.p, b.p, t), wrap(a.yaw + t * wrap(b.yaw - a.yaw)), a.pitch + t * (b.pitch - a.pitch)};
}
Pilot ServiceRoute::seated(double distance) const {
    auto p = at(distance);
    p.pos.y = roadLevel(p.pos);
    return p;
}
double ServiceRoute::wheel(double d) const {
    return atan(2.79 * wrap(at(d + 1.51).yaw - at(d - 1.51).yaw) / 3.02);
}
double ServiceRoute::redLight(double s, double v, double clock) const {
    double gap = 1.e6;
    for (auto mark : stops) {
        double t = std::fmod(clock + (mark.across ? 24. : 0.), 48.);
        if (t < 20.)
            continue;
        double d = cycle(mark.s - s);
        if (t < 23. && d < .45 * v + v * v / 7.6)
            continue;
        gap = std::min(gap, d);
    }
    return gap;
}
namespace {
using Motor = Traffic::Motor;
constexpr double limitSq = 624. * 624.;
double proximity(const std::vector<V>& path, V eye) {
    double best = 1.e14;
    for (size_t i = 1; i < path.size(); ++i) {
        auto d = path[i] - path[i - 1];
        auto offset = eye - path[i - 1];
        if (std::abs(offset.y) > 298.)
            continue;
        double t = saturate(offset.Dot(d) / std::max(.001, d.Dot(d)));
        best = std::min(best, (offset - d * t).GetSquaredLength());
    }
    return best;
}
void seat(Motor& car) {
    // Cache the grade for the next 100 ms. No streamer data or elevation
    // calls are required when interpolating a rendered frame.
    double s = car.motion.arcLength;
    auto& path = *car.path;
    car.station = path.seated(s);
    double step = std::max(1., car.motion.speed * Traffic::period);
    double h = path.seated(s + step).pos.y;
    car.station.pitch = asin(std::clamp((h - car.station.pos.y) / step, -.25, .25));
}

struct Encounter {
    Pilot at;
    V f;
    double speed;
};
struct Ahead {
    const Motor& car;
    double gap, leader = 0.;
    void consider(double d, double v) {
        if (d < gap) {
            gap = d;
            leader = std::max(0., v);
        }
    }
    void scan(V point, V motion, double width, double halfLength, double heading, bool yield = false,
              bool driver = false) {
        auto delta = point - car.station.pos;
        double distance = delta.GetSquaredLength();
        if (distance > 101. * 101. || gap < 0.)
            return;
        auto& run = car.motion;
        // Find a possible passage in the lane's swept strip. Check a short
        // horizon only at projected conflicts, never run a vehicle mesh test.
        double v = run.speed;
        double range = std::min({98., gap + std::max(6., halfLength + 3.65), std::max(22., v * 4.7)});
        if (distance > (range + 12.) * (range + 12.))
            return;
        double apparent = sqrt(distance);
        double begin = std::max(.0, apparent - 10. - 3.12 * std::abs(motion.Dot(right(car.station.yaw))));
        for (double d = begin; d <= std::min(range, apparent + 22.); d += 2.45) {
            auto pose = car.path->at(run.arcLength + d);
            V rel = point - pose.pos;
            if (std::abs(rel.y) > 2.53)
                continue;
            V dir = forward(pose.yaw);
            double along = rel.Dot(dir);
            if (std::abs(along) > 1.44)
                continue;
            double centre = along + d;
            if (centre < -.33)
                continue;
            double turn = heading - pose.yaw;
            double a = std::abs(sin(turn)), b = std::abs(cos(turn));
            V rightward = right(pose.yaw);
            double x = rel.Dot(rightward), dx = motion.Dot(rightward);
            double front = 2.53 + halfLength * b + width * a;
            // A slow turn can sweep across both halves of the road
            // while the operator alternates forward and reverse.
            if (driver && a > .12 && motion.GetSquaredLength() < 12.)
                front += 5.6 * smooth((a - .12) * 3.);
            double margin = 1.195 + width * b + halfLength * a;
            double enter = std::clamp((centre - front) / std::max(3., v), 0., 3.12);
            double leave = std::clamp((centre + front) / std::max(3., v), 0., 3.12);
            double x0 = x + dx * enter, x1 = x + dx * leave;
            if (std::min(x0, x1) > margin || std::max(x0, x1) < -margin)
                continue;
            if (cos(turn) < -.84 && std::abs(x) > 2.71)
                continue;
            // Do not let a slow car reversing into the lane cancel an
            // already established conflict with a stopped vehicle.
            consider(centre - front, yield ? 0. : motion.Dot(dir));
            return;
        }
    }
};
Traffic::Vehicle command(const Motor& car, double clock, V walker, V walkerVel, V remote, V velocity,
                         double yaw, const Traffic& traffic,
                         const std::array<Encounter, Traffic::localCars>& town,
                         const ParkedMotor* self = nullptr) {
    auto next = car.motion;
    const auto& path = *car.path;
    double s = next.arcLength, v = next.speed;
    double target;
    path.at(s, &target);
    target *= .859 + .141 * ((car.token >> 11) & 255) / 255.;
    Ahead ahead{car, path.redLight(s, v, clock)};
    ahead.scan(walker, walkerVel, .32, .32, 0.);
    // A transferred bus or truck can project well behind the standard
    // saloon. Keep the same swept shape as the contact solver.
    V size = traffic.fleet.current.size();
    ahead.scan(remote, velocity, std::max(1.038, size.x * .5), std::max(2.314, size.z * .5), yaw, false, true);
    // Commit to the turn only if there is room on the priority road.
    // Waiting at the mouth of the curve would leave the nose of the car
    // directly in front of an oncoming driver.
    for (auto& entry : path.entries) {
        double d = path.cycle(entry.line - s + 4.7) - 4.7;
        if (d < 0. || d > 52. || ahead.gap < d)
            continue;
        auto reserve = [&](V p, V vel, bool priority) {
            V rel = p - entry.centre;
            if (std::abs(rel.y) > 2.73 || rel.GetSquaredLength() > 111. * 111.)
                return;
            double speed2 = vel.GetSquaredLength();
            double time = -rel.Dot(vel) / std::max(.01, speed2);
            double horizon = std::clamp(1.96 + (d + 10.) / std::max(3., v), 3.7, 5.68);
            if (time > horizon || time < -.58)
                return;
            if (!priority && vel.Dot(entry.approach) > .72 * sqrt(speed2))
                return;
            V swept = rel + vel * std::max(0., time);
            if (swept.GetSquaredLength() > (priority ? 99. : 55.))
                return;
            ahead.consider(std::max(.0, d), 0.);
        };
        reserve(remote, velocity, true);
        reserve(walker, walkerVel, true);
        for (int j = 0; j < traffic.localEnd() - Traffic::count; ++j)
            if (traffic.available(j + Traffic::count))
                reserve(town[j].at.pos, town[j].f * town[j].speed, false);
        for (int j = 0; j < traffic.cruising; j++) {
            auto& m = traffic.motors[j];
            if (&m == &car)
                continue;
            reserve(m.station.pos, forward(m.station.yaw) * m.motion.speed, false);
        }
        for (const auto& a : traffic.fleet.rest)
            if (&a != self && a.run.service)
                reserve(a.car.pos, a.coast, false);
    }
    auto sense = [&](const Encounter& q, bool priority) {
        V delta = q.at.pos - car.station.pos;
        if (delta.GetSquaredLength() > 101. * 101.)
            return;
        double relative = std::cos(car.station.yaw - q.at.yaw);
        if (priority && std::abs(relative) < .62 && q.speed > .19) {
            // A crossing car may be far to our side while the junction is
            // only a few metres in front of us. Compare entry/clear times.
            V dir = forward(car.station.yaw);
            auto cross = [](V a, V b) { return a.x * b.z - a.z * b.x; };
            double det = cross(dir, q.f);
            double along = cross(delta, q.f) / det;
            double other = cross(delta, dir) / det;
            if (along > 1.6 && along < 32. && other > -4.6 &&
                (other - 4.65) / q.speed < std::min(4., (along + 5.36) / std::max(v, 2.6)) &&
                (other + 4.65) / q.speed > std::max(0., (along - 5.36) / std::max(v, 4.2)) &&
                std::abs(delta.y) < 2.6)
                ahead.consider(along - 4.76, 0.);
        }
        if (relative < -.91 && std::abs(delta.Dot(right(car.station.yaw))) > 2.71)
            return;
        if (std::abs(relative) < .65 && !priority && delta.GetSquaredLength() > 6. * 6.)
            return;
        ahead.scan(q.at.pos, q.f * q.speed, 1.025, 2.34, q.at.yaw, std::abs(relative) < .65);
    };
    for (int j = 0; j < traffic.cruising; ++j) {
        auto& other = traffic.motors[j];
        if (&other == &car)
            continue;
        if (other.path == car.path) {
            double d = path.cycle(other.motion.arcLength - s);
            ahead.consider(d - 5.02, other.motion.speed);
            if (std::min(d, path.lap - d) < 104.)
                continue;
        }
        const Pilot& p = other.station;
        if ((p.pos - car.station.pos).GetSquaredLength() > 101. * 101.)
            continue;
        // The return lane crosses the inbound arterial once. While a car
        // is committed to the turn, reserve the conflict area for that car.
        // Before commitment, straight traffic has priority.
        bool clear = false;
        if (other.path == car.path) {
            for (const auto& entry : path.entries) {
                if ((car.station.pos - entry.centre).GetSquaredLength() > 78. * 78.)
                    continue;
                double turn = path.cycle(entry.line - other.motion.arcLength + 24.) - 24.;
                double mine = path.cycle(entry.line - s + 24.) - 24.;
                if (turn < 0. && turn > -20. && mine > 71.) {
                    V f = forward(car.station.yaw);
                    V q = entry.centre - car.station.pos;
                    if (q.Dot(f) > 0. && std::abs(q.Dot(right(car.station.yaw))) < 5.) {
                        ahead.consider(q.Dot(f) - 8.11, 0.);
                        clear = true;
                    }
                } else if (mine < 0. && mine > -20. && turn > 71. &&
                           (p.pos - entry.centre).GetSquaredLength() > 6.9 * 6.9)
                    clear = true;
            }
        }
        if (!clear)
            sense({p, forward(p.yaw), other.motion.speed}, other.token < car.token);
    }
    for (int j = 0; j < traffic.localEnd() - Traffic::count; ++j)
        if (traffic.available(j + Traffic::count))
            sense(town[j], true);
    for (const auto& a : traffic.fleet.rest) {
        if (&a == self || (a.car.pos - car.station.pos).GetSquaredLength() > 124. * 124.)
            continue;
        if (a.run.service && a.run.service == path.key) {
            double gap = path.cycle(a.run.s - s);
            ahead.consider(gap - 5.02, length(a.coast));
            if (std::min(gap, path.lap - gap) < 104.)
                continue;
        }
        if (a.car.skin.special()) {
            auto box = a.car.skin.size();
            ahead.scan(a.car.pos, a.coast, .5 * box.x, .5 * box.z, a.car.yaw);
            continue;
        }
        V f = forward(a.car.yaw);
        sense({{a.car.pos, a.car.yaw}, f, a.coast.Dot(f)}, true);
    }
    // Do not queue across a turn. Wait before the conflict area until
    // both the bend and one car length of the receiving lane are empty.
    if (ahead.leader < 2.4 && ahead.gap < 46.) {
        for (double start : path.corners) {
            double d = path.cycle(start - s);
            if (d > 1.65 && d < 45. && ahead.gap >= d - 3. && ahead.gap < d + 12.9)
                ahead.consider(std::max(.0, d - 4.82), 0.);
        }
    }
    constexpr double throttle = 2.46, brake = 3.16, period = Traffic::period;
    double ramp = std::max(0., v * 1.18 + v * (v - ahead.leader) / (2. * sqrt(throttle * brake)));
    double room = (1.95 + ramp) / std::max(.12, ahead.gap);
    double ratio = v / std::max(1.6, target);
    double desire = throttle * (1. - ratio * ratio * ratio * ratio - room * room);
    bool brakeNow = ahead.gap < 1.48 + std::max(0., (v * v - ahead.leader * ahead.leader) / 9.7);
    double acceleration = std::clamp(desire, next.accel - (brakeNow ? 2.42 : .56), next.accel + .47);
    acceleration = std::clamp(acceleration, -9.35, throttle);
    if (ahead.gap < .28 + v * period) {
        next.speed = std::clamp((ahead.gap - .092) / period, 0., v);
        acceleration = std::min(.0, acceleration);
    }
    next.accel = std::max(acceleration, -next.speed / period);
    return next;
}
} // namespace
// Look up just the active pages. A previous car must never pin terrain or
// whole road networks in memory while its owner explores another continent.
const std::shared_ptr<const ServiceRoute>* activeService(const Traffic& t, uint32_t key) {
    if (!key)
        return nullptr;
    for (const auto& path : t.services)
        if (path && path->key == key)
            return &path;
    for (int i = 0; i < t.cruising; ++i)
        if (t.motors[i].path && t.motors[i].path->key == key)
            return &t.motors[i].path;
    return nullptr;
}
bool enterService(const Traffic& t, ParkedMotor& a) {
    const V heading = forward(a.car.yaw);
    const double v = a.coast.Dot(heading);
    if (a.car.skin.special() || a.car.skin.bicycle() || v < -.1 || v > 28. ||
        std::abs(a.coast.Dot(right(a.car.yaw))) > 1. || std::abs(a.coast.y) > 2.)
        return false;
    double best = .75 * .75;
    for (const auto& path : t.services) {
        if (!path || !path->key)
            continue;
        for (size_t i = 1; i < path->nodes.size(); ++i) {
            auto& from = path->nodes[i - 1];
            auto& to = path->nodes[i];
            V d = to.p - from.p;
            V delta = a.car.pos - from.p;
            d.y = delta.y = 0.;
            double u = saturate(delta.Dot(d) / std::max(.001, d.Dot(d)));
            double sq = (delta - d * u).GetSquaredLength();
            if (sq >= best)
                continue;
            double s = from.s + (to.s - from.s) * u;
            auto p = path->seated(s);
            if (heading.Dot(forward(p.yaw)) < .99 || std::abs(a.car.pos.y - p.pos.y) > 1.2)
                continue;
            best = sq;
            a.run.service = path->key;
            a.run.s = path->cycle(s);
        }
    }
    if (!a.run.service)
        return false;
    a.coast = heading * std::max(0., v);
    return true;
}
void carryService(const Traffic& t, ParkedMotor& a, V eye, double dt) {
    auto& run = a.run;
    auto link = (a.car.pos - eye).GetSquaredLength() < limitSq ? activeService(t, run.service) : nullptr;
    if (!link) {
        a.coast = {};
        run.accel = run.steer = 0.;
        return;
    }
    const auto& path = **link;
    Traffic::Vehicle motion{run.s, length(a.coast), run.accel};
    double step = motion.shift(dt);
    if (step <= 0.)
        return;
    const auto old = path.at(run.s);
    V offset = a.car.pos - old.pos;
    offset.y = 0.;
    auto s = path.cycle(run.s + step);
    auto next = path.seated(s);
    // Quarantine incompatible geometry after map changes, even on load.
    if (offset.GetSquaredLength() > 1. || std::abs(a.car.pos.y - next.pos.y) > 1.7 ||
        std::abs(wrap(a.car.yaw - old.yaw)) > .2) {
        run = {};
        a.coast = {};
        return;
    }
    double keep = std::max(0., 1. - step / 3.61);
    run.s = s;
    a.car.pos = next.pos + offset * keep;
    a.car.yaw = wrap(next.yaw + wrap(a.car.yaw - old.yaw) * keep);
    a.car.up = right(a.car.yaw).Cross(forward(a.car.yaw, next.pitch));
    a.spin = wrap(a.spin + step / .344);
    a.coast = forward(a.car.yaw) * std::max(0., motion.speed + dt * run.accel);
}
void Traffic::intercity(double dt, double epoch, V eye, V walker, V remote, V velocity, double yaw, V walking) {
    bool refill = (eye - serviceCentre).GetSquaredLength() > 193. * 193.;
    bool cold = (eye - serviceCentre).GetSquaredLength() > 527. * 527.;
    if (refill) {
        serviceCentre = eye;
        auto previous = services;
        services = {};
        if (cold) {
            for (int k = 0; k < cruising; ++k)
                motors[k] = {};
            cruising = 0;
            roadStep = 0.;
        }
        supply = 0;
        if (flat(eye, initial) > 619.) {
            auto net = roadNetwork(eye, 984.);
            std::array<double, 2> closest = {812. * 812., 812. * 812.};
            for (auto& link : net.routes) {
                if (link.width > 5.)
                    continue;
                double dist = proximity(link.path, eye);
                if (dist >= closest.back())
                    continue;
                uint32_t id = serviceKey(net, link);
                std::shared_ptr<const ServiceRoute> path;
                for (auto& old : previous)
                    if (old && old->key == id)
                        path = old;
                if (!path)
                    path = ServiceRoute::make(net, link);
                if (!path)
                    continue;
                auto sameGate = [&](const std::shared_ptr<const ServiceRoute>& other) {
                    if (!other || path->key == other->key)
                        return false;
                    for (auto& a : path->entries)
                        for (auto& b : other->entries)
                            if ((a.centre - b.centre).GetSquaredLength() < 18. * 18. &&
                                (eye - a.centre).GetSquaredLength() < 925. * 925.)
                                return true;
                    // Two different arrivals can turn into the same
                    // street even when their return gates are a full
                    // block apart. Keep the existing service until it
                    // has left the local simulation.
                    for (int k : {0, 4}) {
                        V a = path->at(path->corners[k]).pos;
                        if ((eye - a).GetSquaredLength() > 925. * 925.)
                            continue;
                        for (int j : {0, 4}) {
                            V b = other->at(other->corners[j]).pos;
                            if ((a - b).GetSquaredLength() < 22. * 22.)
                                return true;
                        }
                    }
                    return false;
                };
                // Do not seed two independent queues into a single fork.
                bool conflict = false;
                for (int i = 0; i < cruising; ++i)
                    if (sameGate(motors[i].path)) {
                        conflict = true;
                        break;
                    }
                if (conflict)
                    continue;
                if (sameGate(services[0])) {
                    if (dist < closest[0]) {
                        closest[0] = dist;
                        services[0] = std::move(path);
                    }
                    continue;
                }
                int k = dist < closest.front() ? 0 : 1;
                if (!k) {
                    closest[1] = closest[0];
                    services[1] = services[0];
                }
                closest[k] = dist;
                services[k] = std::move(path);
            }
        }
    }
    if (!services.front() && !cruising)
        return;

    auto supplyTraffic = [&](double time, bool first) {
        // Analytic slots outside a 624 m observer window. Existing vehicles
        // keep their identity, lane distance, speed and queue state whenever
        // the camera invalidates a route query. No actors in distant cities.
        for (auto& path : services) {
            if (!path || cruising == highwayLimit)
                continue;
            int count = std::max(4, int(round(path->lap / 176.)));
            double step = path->lap / count;
            double phase = time * (15.06 + .01 * (path->key & 127)) + step * ((path->key >> 12) & 255) / 256.;
            for (int k = 0; k < count && cruising < highwayLimit; k++) {
                uint32_t token = scramble(path->key + uint32_t(k) * 0x9e3779b9u);
                if (fleet.has({MotorSource::Service, token}))
                    continue;
                // Permanent phase per vehicle so extras come in groups and
                // re-enter at the same road position after a page change.
                double jitter = .728 * (double(token >> 8) / 16777216. - .5);
                double s = path->cycle(phase + step * (k + jitter));
                double cap;
                auto pilot = path->at(s, &cap);
                V q = pilot.pos - eye;
                double dist = q.GetSquaredLength();
                if (dist > 568. * 568. || std::abs(q.y) > 261. || (!first && dist < 436. * 436.))
                    continue;
                // A faster player can catch traffic travelling in the same direction.
                const V follower = (remote - eye).GetSquaredLength() < 60. * 60. ? velocity : V{};
                if (!first && q.Dot(forward(pilot.yaw) * std::min(17.6, .867 * cap) - follower) > 0.)
                    continue;
                if ((pilot.pos - remote).GetSquaredLength() < 35. * 35. ||
                    (pilot.pos - walker).GetSquaredLength() < 22. * 22.)
                    continue;
                bool safe = !std::any_of(fleet.rest.begin(), fleet.rest.end(), [&](const ParkedMotor& a) {
                    return (a.car.pos - pilot.pos).GetSquaredLength() < 35. * 35.;
                });
                for (int j = 0; j < cruising && safe; ++j) {
                    auto& other = motors[j];
                    auto delta = pilot.pos - other.station.pos;
                    if (other.token == token || delta.GetSquaredLength() < 13. * 13.)
                        safe = false;
                    if (other.path->key == path->key) {
                        double gap = path->cycle(s - other.motion.arcLength);
                        if (std::min(gap, path->lap - gap) < (first ? 68. : 113.))
                            safe = false;
                    }
                }
                for (int j = Traffic::count; j < localEnd() && safe; ++j)
                    if (available(j) && (pilot.pos - pose(j).pos).GetSquaredLength() < 25. * 25.)
                        safe = false;
                if (!safe)
                    continue;
                auto& car = motors[cruising++];
                car.token = token;
                car.path = path;
                double gap = path->redLight(s, cap, time);
                car.motion = {s, std::min({17.6, .867 * cap, sqrt(4.91 * std::max(0., gap - 2.))}), 0.};
                seat(car);
            }
        }
    };
    if (refill)
        supplyTraffic(epoch - roadStep, cold);
    roadStep += dt;
    while (roadStep >= period - 1.e-12) {
        roadStep = std::max(0., roadStep - period);
        double now = epoch - roadStep;
        for (int i = 0; i < cruising;) {
            auto& car = motors[i];
            auto& state = car.motion;
            state.arcLength += state.shift(period);
            state.speed = std::max(0., state.speed + state.accel * period);
            if ((car.station.pos - eye).GetSquaredLength() > limitSq ||
                std::abs(car.station.pos.y - eye.y) > 309.) {
                if (i + 1 < cruising)
                    car = std::move(motors[cruising - 1]);
                motors[--cruising] = {};
                continue;
            }
            seat(car);
            ++i;
        }
        if (++supply >= 8) {
            supply = 0;
            supplyTraffic(now, false);
        }
        if (!cruising && std::none_of(fleet.rest.begin(), fleet.rest.end(),
                                      [](const ParkedMotor& a) { return a.run.service != 0; }))
            continue;
        std::array<Encounter, localCars> town;
        for (int i = count; i < localEnd(); ++i) {
            Pilot p = pose(i);
            town[i - count] = {p, forward(p.yaw), speed(i)};
        }
        std::array<Vehicle, highwayLimit> chosen;
        for (int i = 0; i < cruising; ++i)
            chosen[i] = command(motors[i], now, walker, walking, remote, velocity, yaw, *this, town);
        for (auto& a : fleet.rest) {
            if (!a.run.service || (a.car.pos - eye).GetSquaredLength() >= limitSq)
                continue;
            auto link = activeService(*this, a.run.service);
            if (!link)
                continue;
            Motor loan;
            loan.path = *link;
            loan.token = scramble(a.run.service ^ uint32_t(a.car.skin.key.id));
            loan.station = {a.car.pos, a.car.yaw};
            loan.motion = {a.run.s, length(a.coast), a.run.accel};
            auto next = command(loan, now, walker, walking, remote, velocity, yaw, *this, town, &a);
            a.run.accel = next.accel;
            a.run.steer = float(loan.path->wheel(a.run.s));
            a.coast = forward(a.car.yaw) * next.speed;
        }
        for (int i = 0; i < cruising; ++i)
            motors[i].motion = chosen[i];
    }
}
} // namespace tide
