#include "World.h"
#include "Districts.h"
#include "Quarters.h"
#include "Landscape.h"
#include "Intercity.h"
#include <istream>
#include <ostream>

namespace tide {
RailLine RailLine::at(double seconds) {
    // Quintic rest-to-rest motion. Speed and acceleration go to zero at
    // the stops, so the car never snaps into reverse or leaves the bridge.
    constexpr double hold = 6., travel = 24., west = -165., span = 136.;
    double t = fmod(seconds, 2. * (hold + travel));
    if (t < 0.)
        t += 2. * (hold + travel);
    const bool east = t < hold + travel;
    if (!east)
        t -= hold + travel;
    const double u = saturate((t - hold) / travel), v = 1. - u;
    double x = span * u * u * u * (10. + u * (-15. + 6. * u));
    double dx = (span / travel) * 30. * u * u * v * v;
    return {east ? west + x : west + span - x, east ? dx : -dx};
}
namespace {
// The lane follows the outer edge of the 8 m centre-line bends.
// Track distance is monotonically increasing, modulo a complete lap.
constexpr double radius = 10.46, turn = .5 * pi * radius;
constexpr double half = 164. + 84. + turn * 2., loop = 2. * half;
double arc(double s) {
    return s - loop * floor(s / loop);
}
double corner(double s) {
    double t = arc(s);
    if (t >= half)
        t -= half;
    if (t < 164.)
        return 164. - t;
    if (t < 164. + turn || t >= 248. + turn)
        return 0.;
    return 248. + turn - t;
}
Pilot roadAt(double distance) {
    double t = arc(distance);
    bool reverse = t >= half;
    if (reverse)
        t -= half;
    Pilot p;
    if (t < 164.)
        p = {{22. - radius, 0., 72. - t}, 0., 0.};
    else if (t < 164. + turn) {
        double a = (t - 164.) / radius;
        p = {{22. - radius * cos(a), 0., -92. - radius * sin(a)}, a, 0.};
    } else if (t < 248. + turn)
        p = {{22. + t - 164. - turn, 0., -92. - radius}, pi * .5, 0.};
    else {
        double a = (t - 248. - turn) / radius;
        p = {{106. + radius * sin(a), 0., -92. - radius * cos(a)}, pi * .5 + a, 0.};
    }
    if (reverse) {
        p.pos.x = 128 - p.pos.x;
        p.pos.z = -20 - p.pos.z;
        p.yaw = wrap(p.yaw + pi);
    }
    return p;
}
int tileX(double x) {
    return int(floor((x + 12.) / 12.));
}
int tileZ(double z) {
    return int(floor((z + 132.) / 12.));
}
} // namespace
Traffic::Traffic() {
    // The harbour convoy has a fixed population for old saves. Reserve
    // room for every bumper, then distribute the rest in irregular gaps.
    Random r{0xf346ab9du};
    double weight[count], sum = 0.;
    for (auto& w : weight) {
        double u = r.next();
        w = .051 + u * u;
        sum += w;
    }
    double s = 0.;
    for (int i = 0; i < count; ++i) {
        double gap = 10.25 + (loop - 10.25 * count) * weight[i] / sum;
        cars[i] = {s, std::min({9.76, sqrt(29. + corner(s) * 3.52), sqrt((gap - 6.) * 7.63)}), 0.};
        s += gap;
    }
    refresh();
}
RoadPlan harbourLane(V start) {
    std::vector<V> lane;
    int samples = int(std::ceil(loop / 1.84));
    double best = 1.e20, origin = 0.;
    for (int i = 0; i < samples; ++i) {
        auto p = roadAt(loop * i / samples).pos;
        double d = (start - p).GetSquaredLength();
        if (d < best) {
            origin = loop * (i + .5 * samples) / samples;
            best = d;
        }
    }
    for (int i = 0; i <= samples; ++i)
        lane.push_back(roadAt(origin + loop * i / samples).pos);
    return localRoad(std::move(lane), true);
}
RoadPlan convoyRoute(const Traffic& flow, MotorID id) {
    auto service = [](const ServiceRoute& path) {
        // Reuse the sparse graded knots including the return lane.
        std::vector<V> line;
        line.reserve(path.nodes.size());
        for (const auto& node : path.nodes)
            line.push_back(node.p);
        return localRoad(std::move(line), true);
    };
    for (const auto& a : flow.fleet.rest)
        if (a.run.service && a.car.skin.key == id)
            if (auto link = activeService(flow, a.run.service))
                return service(**link);
    if (!id.traffic())
        return {};
    for (int i = 0; i < flow.total(); ++i) {
        if (!flow.available(i) || flow.key(i) != id)
            continue;
        const auto* lane = i >= Traffic::count && i < flow.localEnd() ? &flow.routes[flow.circuit(i)] : nullptr;
        const auto* road = i >= flow.localEnd() ? flow.motors[i - flow.localEnd()].path.get() : nullptr;
        if (road)
            return service(*road);
        // Join on a straight so no corner is split across the end of
        // the cyclic look-ahead interval, even when picking up mid-turn.
        double s = lane ? lane->z * .5 : flow.travel(i);
        double lap = lane ? lane->lap() : loop;
        int count = int(std::ceil(lap / 1.82));
        std::vector<V> line;
        line.reserve(count + 1);
        for (int j = 0; j <= count; ++j) {
            double d = s + lap * j / count;
            line.push_back((lane ? lane->plan(d) : roadAt(d)).pos);
        }
        return localRoad(std::move(line), true);
    }
    return {};
}
double Traffic::travel(int i) const {
    if (i >= localEnd())
        return motors[i - localEnd()].distance(roadStep);
    if (i >= count) {
        auto& lane = routes[circuit(i)];
        auto& car = lane.cars[ordinal(i)];
        return lane.arc(car.arcLength + car.shift(localStep));
    }
    return arc(cars[i].arcLength + cars[i].shift(accumulator));
}
double Traffic::speed(int i) const {
    if (i >= localEnd()) {
        auto& v = motors[i - localEnd()].motion;
        return std::max(0., v.speed + v.accel * roadStep);
    }
    if (i >= count) {
        auto& car = routes[circuit(i)].cars[ordinal(i)];
        return std::max(0., car.speed + car.accel * localStep);
    }
    return std::max(0., cars[i].speed + cars[i].accel * accumulator);
}
bool Traffic::braking(int i) const {
    if (i >= localEnd())
        return motors[i - localEnd()].motion.accel < -.69 || speed(i) < .61;
    if (i >= count)
        return routes[circuit(i)].cars[ordinal(i)].accel < -.69 || speed(i) < .61;
    return cars[i].accel < -.69 || speed(i) < .61;
}
double Traffic::steer(int i) const {
    auto s = travel(i);
    if (i >= localEnd())
        return motors[i - localEnd()].path->wheel(s);
    if (i >= count) {
        auto& lane = routes[circuit(i)];
        return atan(2.79 * wrap(lane.plan(s + 1.56).yaw - lane.plan(s - 1.56).yaw) / 3.12);
    }
    return atan(2.79 * wrap(roadAt(s + 1.56).yaw - roadAt(s - 1.56).yaw) / 3.12);
}
Pilot Traffic::along(int i, double s) const {
    if (i < count)
        return roadAt(s);
    if (i < localEnd())
        return routes[circuit(i)].plan(s);
    return motors[i - localEnd()].path->at(s);
}
Pilot Traffic::pose(int i) const {
    if (i >= localEnd()) {
        auto& car = motors[i - localEnd()];
        // Resolve the contact slope on the controller tick. Intermediate
        // frames only interpolate the centreline, including bends.
        double ds = car.motion.shift(roadStep);
        if (ds < 1.e-9)
            return car.station;
        auto now = car.path->at(car.motion.arcLength + ds);
        now.pos.y = car.station.pos.y + ds * std::sin(car.station.pitch);
        now.pitch = car.station.pitch;
        return now;
    }
    if (i >= count)
        return routes[circuit(i)].frame(ordinal(i), localStep);
    return roadAt(travel(i));
}
double Traffic::clearView(V pivot, double yaw, double pitch, double reach) const {
    // Lift the boom smoothly over passing cars. Test each nearby box
    // once, independently of the number of terrain samples on the boom.
    if (pitch < -.81 || reach < 2.41)
        return pitch;
    V boom = -forward(yaw), lateral = right(yaw);
    double adjusted = pitch, limit = reach * cos(pitch);
    int start = std::abs(pivot.x - 64.) < 85. + reach && std::abs(pivot.z + 10.) < 112. + reach ? 0 : count;
    double range2 = (reach + 4.) * (reach + 4.);
    for (int i = start; i < total(); ++i) {
        if (!available(i))
            continue;
        auto other = pose(i);
        V d = other.pos - pivot;
        if (d.Dot(d) > range2)
            continue;
        double t = d.Dot(boom);
        if (t < .05)
            continue;
        double along = std::abs(forward(other.yaw).Dot(boom)), side = std::abs(right(other.yaw).Dot(boom));
        double enter = t - 2.41 * along - 1.11 * side;
        double edge = std::abs(d.Dot(lateral)) - 1.11 * along - 2.41 * side;
        if (enter >= limit + 1.6 || edge >= 1.63)
            continue;
        double rise = std::min(.79, atan2(d.y + 2.32, std::max(1.13, enter - .18)));
        if (-rise >= adjusted)
            continue;
        double weight = smooth((1.63 - edge) / 1.46) * smooth((limit + 1.6 - enter) / 1.51) * smooth(t / 1.51);
        adjusted = std::min(adjusted, pitch - weight * (rise + pitch));
    }
    return adjusted;
}
void Traffic::refresh() {
    static_assert(count < 32);
    field.fill(0);
    for (int k = 0; k < count; k++) {
        if (!available(k))
            continue;
        V p = roadAt(cars[k].arcLength).pos;
        // One tick of travel plus the bounding circles of both vehicles.
        for (int j = tileZ(p.z - 7.6); j <= tileZ(p.z + 7.6); j++)
            for (int i = tileX(p.x - 7.6); i <= tileX(p.x + 7.6); i++)
                field[j * columns + i] |= 1u << k;
    }
}

namespace {
constexpr double streetOffset = 1.335;
constexpr double tightRadius = 4.43, tightArc = tightRadius * pi * .5;
double offsetFor(int street, bool vertical) {
    return street == 0 ? (vertical ? 2.824 : 2.44) : 1.671;
}
} // namespace
double Traffic::Lane::lap() const {
    return 2. * (x + z) + 4. * tightArc;
}
double Traffic::Lane::signalGap(double s, double speed) const {
    double ahead = lap();
    for (int k = 0; k < intersections; ++k) {
        auto& stop = stops[k];
        double t = std::fmod(clock + (stop.alongX ? 24. : 0.), 48.);
        if (t < 20.)
            continue;
        double distance = arc(stop.s - s);
        // Continue through amber if braking would require more than 3.8 m/s².
        if (t < 23. && distance < .45 * speed + speed * speed / 7.6)
            continue;
        ahead = std::min(ahead, distance);
    }
    return ahead;
}
double Traffic::Lane::arc(double s) const {
    double length = lap();
    return s - floor(s / length) * length;
}
double Traffic::Lane::nextTurn(double s) const {
    double d = arc(s);
    if (d >= lap() * .5)
        d -= lap() * .5;
    if (d < z)
        return z - d;
    if (d < z + tightArc)
        return 0.;
    return std::max(0., z + x + tightArc - d);
}
Pilot Traffic::Lane::plan(double s) const {
    double d = arc(s);
    bool reverse = d >= lap() * .5;
    if (reverse)
        d -= lap() * .5;
    double a, b, theta;
    if (d < z) {
        a = -tightRadius;
        b = -d;
        theta = 0.;
    } else if (d < z + tightArc) {
        theta = (d - z) / tightRadius;
        a = -tightRadius * cos(theta);
        b = -z - tightRadius * sin(theta);
    } else if (d < z + tightArc + x) {
        theta = pi * .5;
        a = d - z - tightArc;
        b = -z - tightRadius;
    } else {
        double k = (d - z - tightArc - x) / tightRadius;
        a = x + tightRadius * sin(k);
        b = -z - tightRadius * cos(k);
        theta = pi * .5 + k;
    }
    if (reverse) {
        a = x - a;
        b = -z - b;
        theta += pi;
    }
    return {p + u * a + v * b, wrap(yaw + theta), 0.};
}
Pilot Traffic::Lane::pose(double s) const {
    auto at = plan(s);
    if (neighbourhood) {
        V p = at.pos, axle = forward(at.yaw) * 1.395;
        double front = earthFloor(p.x + axle.x, p.z + axle.z);
        double rear = earthFloor(p.x - axle.x, p.z - axle.z);
        at.pos.y = (front + rear) * .5;
        at.pitch = std::atan2(front - rear, 2.79);
    }
    return at;
}
void Traffic::Lane::seat(int i) {
    auto at = pose(cars[i].arcLength);
    bed.at(i) = {at.pos.y, at.pitch};
}
Pilot Traffic::Lane::frame(int i, double dt) const {
    double shift = cars[i].shift(dt);
    auto at = plan(cars[i].arcLength + shift);
    if (neighbourhood) {
        at.pitch = bed[i].pitch;
        at.pos.y = bed[i].level + shift * std::tan(at.pitch);
    }
    return at;
}
namespace {
// Seed irregular platoons once when a circuit enters the active set.
// Rotate the whole group away from the driver instead of moving individual
// vehicles through one another. A retained lane never runs this again.
void populate(Traffic::Lane& lane, V walker, V remote, uint32_t seed) {
    using Lane = Traffic::Lane;
    const int n = lane.active;
    Random r{seed * 0x9e3779b9u + 0xa5433ee7u};
    const double period = lane.lap() / n;
    double slot[Lane::capacity];
    for (int i = 0; i < n; ++i)
        slot[i] = lane.phase + lane.clock * 6.1 + period * (i + r.range(-.372, .372));
    double best = -1., phase = 0.;
    for (int j = 0; j < 12 && best < 1.; ++j) {
        double shift = period * (-.179 * j);
        double cost = 1.;
        for (int i = 0; i < n; ++i) {
            V q = lane.plan(lane.arc(slot[i] + shift)).pos;
            cost = std::min({cost, flat(q, walker) / 16., flat(q, remote) / 25.});
        }
        if (cost > best) {
            best = cost;
            phase = shift;
        }
    }
    for (int i = 0; i < n; ++i) {
        double s = lane.arc(slot[i] + phase);
        double speed = std::min(r.range(6.59, 8.98), sqrt(13.54 + lane.nextTurn(s) * 3.21));
        double next = std::min(lane.arc(slot[(i + 1) % n] - slot[i]) - 5.04, lane.signalGap(s, speed));
        lane.cars[i] = {s, std::min(speed, sqrt(4.89 * std::max(0., next - 1.42))), 0.};
        if (lane.neighbourhood)
            lane.seat(i);
    }
}
template <size_t N>
void follow(std::array<Traffic::Vehicle, N>& cars, Traffic::Lane* lane, V walker, V remote, V remoteVel,
            double yaw, V walkerVel, const Traffic* highway, bool enteringLane = false) {
    const int count = lane ? lane->active : int(N);
    constexpr double period = Traffic::period;
    const auto empty = lane ? lane->withdrawn : highway->withdrawn;
    auto cycle = [lane](double s) { return lane ? lane->arc(s) : arc(s); };
    auto atDistance = [lane](double s) { return lane ? lane->plan(s) : roadAt(s); };
    for (int k = 0; k < count; ++k) {
        if (empty & (1u << k))
            continue;
        auto& car = cars[k];
        car.arcLength = cycle(car.arcLength + car.shift(period));
        car.speed = std::max(0., car.speed + car.accel * period);
    }
    auto next = cars;
    for (int i = 0; i < count; i++) {
        if (empty & (1u << i))
            continue;
        auto& car = cars[i];
        int j = (i + 1) % count;
        while (empty & (1u << j))
            j = (j + 1) % count;
        auto& lead = cars[j];
        double s = car.arcLength, v = car.speed, front = lead.speed;
        double gap = j == i ? 1.e5 : cycle(lead.arcLength - s) - 5.04;
        if (lane) {
            double halt = lane->signalGap(s, v);
            if (halt < gap) {
                gap = halt;
                front = 0.;
            }
        }
        auto here = atDistance(s);
        if (lane && lane->neighbourhood) {
            lane->seat(i);
            here.pos.y = lane->bed[i].level;
        }
        // Give the player priority *before* the bend, not halfway around it.
        // A car turning into the street can foul both lanes with its nose even
        // though its centre has not yet reached the perpendicular centreline.
        // The middle of a two-block straight is another potential crossing.
        if (lane && lane->neighbourhood) {
            double cross = lane->nextTurn(s) + tightRadius + streetOffset;
            if (cross > CityPage::step)
                cross -= CityPage::step;
            if (cross > 9.8 + v * v / 9. && cross < 39.) {
                V f = forward(here.yaw), r = right(here.yaw);
                V junction = here.pos + f * cross - r * streetOffset;
                auto yields = [&](V p, V dp, bool pedestrian) {
                    V delta = p - junction;
                    if (std::abs(delta.y) > 6. || delta.GetSquaredLength() > 59. * 59.)
                        return false;
                    // Allow a queued vehicle behind us to follow. Reserve
                    // space until the tail of a crossing vehicle has cleared.
                    if ((p - here.pos).Dot(f) < -3.5 && std::abs(delta.Dot(r)) < 4.)
                        return false;
                    V radial{delta.x, 0., delta.z};
                    double d2 = radial.GetSquaredLength();
                    double rate = radial.Dot(dp);
                    if (d2 < (pedestrian ? 25. : 81.))
                        return true;
                    if (rate >= -.1)
                        return false;
                    double t = -rate / std::max(.25, dp.x * dp.x + dp.z * dp.z);
                    return t < 5.9 && d2 + rate * t < (pedestrian ? 14. : 45.);
                };
                if (yields(remote, remoteVel, false) || yields(walker, walkerVel, true)) {
                    gap = std::min(gap, cross - 13.44);
                    front = 0.;
                }
            }
        }
        auto detect = [&](V point, V velocity, double width, double length, double heading,
                          bool player = false) {
            V delta = point - here.pos;
            if (delta.y > 2.32 || delta.y < -2. || delta.Dot(delta) > 42. * 42. || gap < 0.)
                return;
            bool reserve = player && enteringLane;
            for (double d = 0.; d < std::min(36., gap + std::max(6., length + 3.65)); d += 2.) {
                auto at = atDistance(s + d);
                V f = forward(at.yaw), r = right(at.yaw);
                double a = std::abs(sin(heading - at.yaw)), b = std::abs(cos(heading - at.yaw));
                V predicted = point - at.pos;
                // Open one gap before the bend for a driver that has
                // reached the crossing. A car already committed clears it.
                if (reserve && a > .39) {
                    double ahead = -predicted.Dot(forward(heading));
                    if (ahead > -length && ahead < length + 8.4 &&
                        std::abs(predicted.Dot(right(heading))) < width + 1.91) {
                        reserve = false;
                        if (d > 3.86 + .109 * v * v) {
                            double free = d - 5.87;
                            if (free < gap) {
                                gap = free;
                                front = 0.;
                            }
                            break;
                        }
                    }
                }
                // A coach can straddle the tangent to a bend even when
                // its centre is behind the nearest lane sample. Test the
                // swept overhang on both local axes before culling by centre.
                if (length > 2.69 && a > .048 && d < gap + 2.) {
                    V rel = predicted + velocity * std::clamp(d / std::max(4., v), 0., 1.);
                    if (std::abs(rel.Dot(r)) < 1.19 + width * b + length * a &&
                        std::abs(rel.Dot(f)) < 2.49 + length * b + width * a &&
                        std::abs(rel.Dot(right(heading))) < width + 1.19 * b + 2.49 * a &&
                        std::abs(rel.Dot(forward(heading))) < length + 2.49 * b + 1.19 * a) {
                        double free = d - 1.17;
                        if (free < gap) {
                            gap = free;
                            front = 0.;
                        }
                        break;
                    }
                }
                double longitudinal = predicted.Dot(f);
                if (fabs(longitudinal) > 1.32)
                    continue;
                // Sweep the complete crossing interval, from our nose entering
                // the other vehicle's lane to our tail clearing it. A sample
                // at a single future instant misses fast perpendicular traffic.
                double travel = d + longitudinal;
                // Allow a pedestrian to take another step toward the lane.
                double bow = (width < .5 ? 3.41 : 2.54) + length * b + width * a;
                // Leave room for a car making a multi-point turn. The nose and
                // tail can both return across this lane before it pulls away.
                if (player && a > .16 && velocity.GetSquaredLength() < 13.)
                    bow += 4.5 * smooth((a - .16) * 3.);
                double side = predicted.Dot(r), drift = velocity.Dot(r);
                double margin = 1.212 + width * b + length * a;
                double begin = std::clamp((travel - bow) / std::max(3., v), 0., 2.46);
                double end = std::clamp((travel + bow) / std::max(3., v), 0., 2.46);
                double t0 = side + begin * drift, t1 = side + end * drift;
                if (std::min(t0, t1) > margin || std::max(t0, t1) < -margin)
                    continue;
                if (travel < -.63)
                    return;
                double free = travel - bow;
                if (free < gap) {
                    gap = free;
                    front = std::max(0., velocity.Dot(f));
                }
                break;
            }
        };
        detect(walker, walkerVel, .32, .32, 0.);
        auto footprint = highway->fleet.current.size();
        detect(remote, remoteVel, std::max(1.033, .5 * footprint.x), std::max(2.309, .5 * footprint.z), yaw,
               true);
        for (const auto& a : highway->fleet.rest) {
            if ((a.car.pos - here.pos).GetSquaredLength() > 43. * 43.)
                continue;
            V size = a.car.skin.size();
            detect(a.car.pos, a.coast, .5 * size.x, .5 * size.z, a.car.yaw);
        }
        if (lane) {
            // A commuter joining a delivery circuit becomes a real lead
            // vehicle. Crossing traffic yields on the incoming service.
            for (int k = 0; k < highway->cruising; k++) {
                auto& m = highway->motors[k];
                auto& at = m.station;
                if ((at.pos - here.pos).GetSquaredLength() > 43. * 43. ||
                    (std::abs(wrap(at.yaw - here.yaw)) > 1.12 && m.motion.speed > 2.6))
                    continue;
                detect(at.pos, forward(at.yaw) * m.motion.speed, 1.033, 2.309, at.yaw);
            }
        }
        constexpr double maxAccel = 2.29, comfortable = 2.88;
        double cap = lane ? std::min(9.78, sqrt(13.54 + lane->nextTurn(s) * 3.21))
                          : std::min(11.42, sqrt(27.6 + corner(s) * 3.84));
        double approach = std::max(0., v * 1.036 + v * (v - front) / (2. * sqrt(maxAccel * comfortable)));
        // Stable headways and different preferred speeds keep convoys
        // from regularising after the first straightaway.
        Random driver{(lane ? lane->circuit : 0x2396du) * 0x9e3779b9u + uint32_t(i) * 0xf1e56a9bu};
        cap *= driver.range(.91, 1.025);
        double goal = driver.range(1.29, 1.97) + approach * driver.range(.843, 1.22);
        double freeDrive = v / cap;
        double braking = std::min(10., goal / std::max(.1, gap));
        double a = maxAccel * (1. - freeDrive * freeDrive * freeDrive * freeDrive - braking * braking);
        bool emergency = gap < 1.33 + std::max(.0, (v * v - front * front) / 11.2);
        a = std::clamp(a, car.accel - (emergency ? 2.17 : .54), car.accel + .466);
        a = std::clamp(a, -9.12, maxAccel);
        if (gap < .26 + v * period) {
            // Last resort for a pedestrian or printed vehicle entering
            // between two ticks. Do not invert the order on the ring.
            next[i].speed = std::clamp((gap - .06) / period, 0., v);
            a = std::min(0., a);
        }
        next[i].accel = std::max(a, -next[i].speed / period);
    }
    cars = next;
}
} // namespace
// No secondary street graph to save. A two-by-two patch can supply a
// complete perimeter, two shorter loops, or isolated single blocks. Never
// cross a removed street or overlap circuits travelling in the same lane.
bool Traffic::deliveries(V eye, double epoch, V walker, V remote) {
    const int previous = used && routes[0].neighbourhood ? used : 0;
    struct Choice {
        uint32_t id;
        double score;
        V centre;
        int nx, nz, keep;
    };
    std::array<Choice, localLimit> queue{};
    int size = 0;
    for (const auto& group : cityPages(eye, 477.)) {
        auto& page = *group;
        V diff = eye - page.corner;
        constexpr int stride = CityPage::columns;
        auto pair = [](double x) {
            return 2 * std::clamp(int(std::floor(x / (CityPage::step * 2))), 0, CityPage::columns / 2 - 1);
        };
        int west = pair(diff.x - 486.), east = pair(diff.x + 486.);
        int north = pair(diff.z - 486.), south = pair(diff.z + 486.);
        for (int j = north; j <= south; j += 2)
            for (int i = west; i <= east; i += 2) {
                int cell = j * stride + i;
                unsigned road[4] = {};
                unsigned valid = 0;
                for (int k = 0; k < 4; ++k) {
                    int index = cell + (k & 1) + (k >> 1) * stride;
                    auto q = page.at(index);
                    if (!q || !q->verge || q->apron)
                        continue;
                    bool near = false;
                    for (auto& plot : q->plots)
                        if (plot.storeys && std::abs(eye.y - plot.altitude * .25) < 181.)
                            near = true;
                    if (!near)
                        continue;
                    valid |= 1u << k;
                    road[k] = page.edges(index);
                }
                if (!valid)
                    continue;
                auto add = [&](int offset, int nx, int nz) {
                    int index = cell + (offset & 1) + (offset >> 1) * stride;
                    V centre = page.origin(index) + V((nx - 1) * 48., 0., (nz - 1) * 48.);
                    auto block = page.at(index);
                    uint32_t id = (block->seed ^ (0x27d4eb2du * (nx + 3 * nz))) | 0x80000000u;
                    double x = std::max(0., std::abs(centre.x - eye.x) - 48. * nx);
                    double z = std::max(0., std::abs(centre.z - eye.z) - 48. * nz);
                    double d2 = x * x + z * z;
                    if (d2 > 365. * 365.)
                        return;
                    int old = -1;
                    for (int k = 0; k < previous; ++k)
                        if (routes[k].circuit == id) {
                            old = k;
                            break;
                        }
                    double score = std::sqrt(d2) - (old < 0 ? 0. : 68.);
                    if (size == localLimit && score >= queue.back().score)
                        return;
                    int k = std::min(size, localLimit - 1);
                    for (; k && queue[k - 1].score > score; --k)
                        queue[k] = queue[k - 1];
                    queue[k] = {id, score, centre, nx, nz, old};
                    size = std::min(size + 1, localLimit);
                };
                // The outside has to exist even where the inner lanes do not.
                if ((road[0] & 5) == 5 && (road[1] & 6) == 6 && (road[2] & 9) == 9 && (road[3] & 10) == 10) {
                    add(0, 2, 2);
                    continue;
                }
                for (int k : {0, 2})
                    if ((road[k] & 13) == 13 && (road[k + 1] & 14) == 14) {
                        add(k, 2, 1);
                        road[k] = road[k + 1] = 0;
                    }
                for (int k : {0, 1})
                    if ((road[k] & 7) == 7 && (road[k + 2] & 11) == 11) {
                        add(k, 1, 2);
                        road[k] = road[k + 2] = 0;
                    }
                for (int k = 0; k < 4; ++k)
                    if (road[k] == 15)
                        add(k, 1, 1);
            }
    }
    if (!size)
        return false;
    const auto old = routes;
    if (!previous)
        localStep = 0.;
    settlement = 0;
    used = size;
    for (int j = 0; j < size; ++j) {
        const auto& choice = queue[j];
        auto& lane = routes[j];
        if (choice.keep >= 0) {
            lane = old[choice.keep];
            continue;
        }
        constexpr double inset = streetOffset + tightRadius;
        lane = {};
        lane.neighbourhood = true;
        lane.circuit = choice.id;
        lane.u = {1., 0., 0.};
        lane.v = {0., 0., 1.};
        lane.x = 96. * choice.nx - 2. * inset;
        lane.z = 96. * choice.nz - 2. * inset;
        lane.p = choice.centre + V(-.5 * lane.x, 0., .5 * lane.z);
        lane.clock = epoch - localStep;
        Random r{choice.id ^ 0x8bf47a2du};
        lane.phase = r.next() * lane.lap();
        populate(lane, walker, remote, choice.id);
    }
    return true;
}
void Traffic::neighbourhood(double dt, double epoch, V eye, V walker, V remote, V velocity, double yaw,
                            V walkerVel) {
    if (std::abs(eye.x - seen.x) > 71. || std::abs(eye.z - seen.z) > 71. || std::abs(eye.y - seen.y) > 49.) {
        seen = eye;
        Town closest;
        double best = 497.;
        for (const auto& t : nearbyTowns(eye, 619.)) {
            V q = t.local(eye);
            double d = std::max(std::abs(q.x) - t.halfX(), std::abs(q.z) - t.halfZ());
            if (d < best && std::abs(q.y) < 239.) {
                closest = t;
                best = d;
            }
        }
        bool outer = (!closest.exists() || best > 227.) && deliveries(eye, epoch, walker, remote);
        if (!outer && !closest.exists()) {
            used = 0;
            intercity(dt, epoch, eye, walker, remote, velocity, yaw, walkerVel);
            return;
        }
        const auto& t = closest;
        const bool same = used && !routes[0].neighbourhood && settlement == t.seed;
        const bool metro = (t.place >= 0 || t.city.valid()) && (t.nx > 2 || t.nz > 2);
        if (!outer && (metro || !same)) {
            const auto old = routes;
            const int previous = same ? used : 0;
            settlement = t.seed;
            used = 0;
            if (!same)
                localStep = 0.;
            auto find = [&](uint32_t id) {
                for (int j = 0; j < previous; ++j)
                    if (old[j].circuit == id)
                        return j;
                return -1;
            };
            auto add = [&](int i0, int i1, int j0, int j1, uint32_t id, double phase, double mainOffset = 0.) {
                auto& lane = routes[used++];
                int before = find(id);
                if (before >= 0) {
                    lane = old[before];
                    return;
                }
                int nx = i1 - i0, nz = j1 - j0;
                lane.neighbourhood = false;
                lane.circuit = id;
                lane.clock = epoch - localStep;
                double x0 = t.xStreet(i0) + (i0 == 0 && mainOffset ? mainOffset : offsetFor(i0, true));
                double x1 = t.xStreet(i1) - (i1 == 0 && mainOffset ? mainOffset : offsetFor(i1, true));
                double z0 = t.zStreet(j0) + offsetFor(j0, false), z1 = t.zStreet(j1) - offsetFor(j1, false);
                lane.p = t.point(x0 + tightRadius, z1 - tightRadius);
                lane.x = x1 - x0 - 2. * tightRadius;
                lane.z = z1 - z0 - 2. * tightRadius;
                lane.u = t.u;
                lane.v = t.v;
                lane.yaw = t.yaw;
                lane.phase = phase * lane.lap();
                // Circuits on the long trunk carry irregular convoys. Keep
                // ordinary side-street and delivery populations unchanged.
                double interval = 94. + .58 * ((id * 2029u ^ t.seed) >> 12 & 127u);
                lane.active = mainOffset ? std::clamp(int(std::round(lane.lap() / interval)), 6, Lane::capacity)
                                         : Lane::normalCars;
                lane.intersections = 0;
                auto stop = [&](int i, int j, double s, bool across) {
                    if ((!i || !j) && t.occupied(i, j) && t.occupied(i - 1, j - 1))
                        lane.stops[lane.intersections++] = {lane.arc(s - 11.4 - t.stopExtension(i, j, across)),
                                                            across};
                };
                for (int n = 0; n < nz; ++n) {
                    stop(i0, j0 + n, z1 - tightRadius - t.zStreet(j0 + n), false);
                    stop(i1, j1 - n, lane.lap() * .5 + t.zStreet(j1 - n) - z0 - tightRadius, false);
                }
                for (int n = 0; n < nx; ++n) {
                    stop(i1 - n, j0, lane.z + tightArc + t.xStreet(i1 - n) - x0 - tightRadius, true);
                    stop(i0 + n, j1, lane.lap() * .5 + lane.z + tightArc + x1 - tightRadius - t.xStreet(i0 + n),
                         true);
                }
                populate(lane, walker, remote, id ^ t.seed);
            };
            if (!metro) {
                // Compact settlements keep four through circuits crossing the main roads.
                Random random{t.seed ^ 0x2fbb971u};
                for (int b : {-1, 1})
                    for (int a : {-1, 1}) {
                        int nx = std::min(t.nx, 1 + int(random.next() * 3.4));
                        int nz = std::min(t.nz, 1 + int(random.next() * 3.4));
                        for (int step = 0; step < nz; ++step) {
                            int j = b < 0 ? -step - 1 : step;
                            while (nx > 1 && !t.occupied(a < 0 ? -nx : nx - 1, j))
                                --nx;
                        }
                        add(a < 0 ? -nx : 0, a < 0 ? 0 : nx, b < 0 ? -nz : 0, b < 0 ? 0 : nz, used,
                            random.next());
                    }
            } else {
                // Disjoint blocks share a street in opposite directions. Keep all right turns
                // on their own side of the junction, including a partially developed waterfront.
                struct Candidate {
                    int west, east, north, south;
                    uint32_t id;
                    double score;
                };
                std::array<Candidate, localLimit> selected{};
                int n = 0;
                V q = t.local(eye);
                // Nested loops use different return streets. As the avenue
                // narrows the outside lane turns off first. The inside lane
                // remains free for intercity services and player navigation.
                const int local = t.avenue.pairs - 1;
                int stretch = local ? t.avenue.exit(1) : 0;
                for (int d = 1; d <= local; ++d) {
                    int number = t.avenue.pairs - d;
                    int exit = t.avenue.exit(number);
                    double offset = Avenue::offset(number);
                    for (int side : {-1, 1}) {
                        const int west = std::min(0, side * d), east = std::max(0, side * d);
                        auto id = uint32_t(0x4000 + d * 2 + (side < 0));
                        const double gap = std::max({t.xStreet(west) - q.x, q.x - t.xStreet(east),
                                                     t.zStreet(-exit) - q.z, q.z - t.zStreet(exit)});
                        if (gap > (find(id) >= 0 ? 480. : 390.))
                            continue;
                        Random phase{(t.seed ^ 0xf1ac0937u) + id * 0x9e3779b9u};
                        add(west, east, -exit, exit, id, phase.next(), offset);
                    }
                }
                auto offer = [&](int i, int u, int j, int v) {
                    if (local && i < local && u > -local && j < stretch && v > -stretch)
                        return;
                    double dx = std::max({0., t.xStreet(i) - q.x, q.x - t.xStreet(u)});
                    double dz = std::max({0., t.zStreet(j) - q.z, q.z - t.zStreet(v)});
                    if (dx * dx + dz * dz > 464. * 464.)
                        return;
                    uint32_t id = uint32_t((j + Town::limit) * 2 * Town::limit + i + Town::limit);
                    double score = std::sqrt(dx * dx + dz * dz) - (find(id) >= 0 ? 44. : 0.);
                    if (n == localLimit && selected.back().score <= score)
                        return;
                    int k = std::min(n, localLimit - 1);
                    while (k > 0 && score < selected[k - 1].score) {
                        selected[k] = selected[k - 1];
                        --k;
                    }
                    selected[k] = {i, u, j, v, id, score};
                    if (n < localLimit)
                        ++n;
                };
                for (int j = -t.nz; j < t.nz; j += 2) {
                    if (t.zStreet(j) > q.z + 464. || t.zStreet(j + 2) < q.z - 464.)
                        continue;
                    for (int i = -t.nx; i < t.nx; i += 2) {
                        if (t.xStreet(i) > q.x + 464. || t.xStreet(i + 2) < q.x - 464.)
                            continue;
                        if (t.occupied(i, j) && t.occupied(i + 1, j) && t.occupied(i, j + 1) &&
                            t.occupied(i + 1, j + 1))
                            offer(i, i + 2, j, j + 2);
                        else
                            for (int row = j; row < j + 2; ++row) {
                                bool left = t.occupied(i, row), right = t.occupied(i + 1, row);
                                if (left || right)
                                    offer(i + !left, i + 1 + right, row, row + 1);
                            }
                    }
                }
                for (int k = 0; k < n; ++k) {
                    auto a = selected[k];
                    Random phase{(t.seed ^ 0x49179abU) + a.id * 0x9e3779b9u};
                    add(a.west, a.east, a.north, a.south, a.id, phase.next());
                }
            }
        }
        int first = count;
        for (int i = 0; i < used; ++i) {
            auto& lane = routes[i];
            lane.first = first;
            std::fill_n(membership.begin() + (first - count), lane.active, uint8_t(i));
            first += lane.active;
        }
        excludeClaimed();
    }
    intercity(dt, epoch, eye, walker, remote, velocity, yaw, walkerVel);
    if (!used)
        return;
    localStep += dt;
    while (localStep >= period - 1.e-12) {
        localStep = std::max(0., localStep - period);
        for (int i = 0; i < used; ++i) {
            routes[i].clock = epoch - localStep;
            follow(routes[i].cars, &routes[i], walker, remote, velocity, yaw, walkerVel, this);
        }
    }
}
void Traffic::update(double dt, V walker, V remote, V remoteVel, double yaw, V walkerVel, bool enteringLane) {
    // Smooth constant-acceleration interpolation between controller ticks.
    // Longitudinal control uses relative speed and a dynamic bumper gap (IDM).
    accumulator += dt;
    while (accumulator >= period - 1.e-12) {
        accumulator = std::max(0., accumulator - period);
        follow(cars, nullptr, walker, remote, remoteVel, yaw, walkerVel, this, enteringLane);
        refresh();
    }
}
double Traffic::contact(V& p, double yaw, double width, double depth, double height, double mass, V& velocity,
                        double* spin, Bodywork* panels) {
    int i = tileX(p.x), j = tileZ(p.z);
    bool port = i >= 0 && j >= 0 && i < columns && j < rows;
    if (port && (p.y > 2.43 || p.y + height < 0.))
        return 0.;
    static_assert(routeLimit + highwayLimit <= 64);
    uint64_t mask = port ? field[j * columns + i] : 0u;
    if (!port) {
        constexpr double margin = 6.; // bounding circles of a striking pair
        for (int k = 0; k < used; ++k) {
            auto& l = routes[k];
            V d = p - l.p;
            if (!l.neighbourhood && (d.y > 2.43 || d.y + height < 0.))
                continue;
            double x = d.Dot(l.u), z = -d.Dot(l.v);
            double border =
                std::min({x + tightRadius, l.x + tightRadius - x, z + tightRadius, l.z + tightRadius - z});
            if (border >= -margin && border < margin + tightRadius)
                mask |= uint64_t(1) << k;
        }
        // The cached station may be one 100 ms step behind. Inflate the
        // broad phase by the maximum travel, then use the live oriented box.
        for (int k = 0; k < cruising; ++k)
            if ((p - motors[k].station.pos).GetSquaredLength() < 10. * 10.)
                mask |= uint64_t(1) << (used + k);
    }
    if (!mask)
        return 0.;
    V f = forward(yaw), r = right(yaw);
    double peak = 0.;
    for (int bit = 0; mask; ++bit, mask >>= 1) {
        if (!(mask & 1u))
            continue;
        bool loop = !port && bit < used;
        int first = port ? bit : loop ? routes[bit].first : localEnd() + bit - used;
        int end = first + (loop ? routes[bit].active : 1);
        for (int k = first; k < end; ++k) {
            if (!available(k))
                continue;
            Pilot other = pose(k);
            V d = p - other.pos;
            if (d.y + height < 0. || d.y > (identity(k) % 4 == 2 ? 2.327 : 1.889))
                continue;
            d.y = 0.;
            if (d.Dot(d) > std::max(34., (depth + 3.31) * (depth + 3.31)))
                continue;
            V g = forward(other.yaw), s = right(other.yaw);
            double penetration = 1.e12;
            V axis;
            for (auto a : {g, s, f, r}) {
                double projection = a.Dot(d);
                double overlap = width * fabs(r.Dot(a)) + depth * fabs(f.Dot(a)) + 1.028 * fabs(s.Dot(a)) +
                                 2.366 * fabs(g.Dot(a)) - fabs(projection);
                if (overlap <= 0.) {
                    penetration = 0.;
                    break;
                }
                if (overlap < penetration) {
                    penetration = overlap;
                    axis = projection < 0. ? -a : a;
                }
            }
            if (penetration <= 0.)
                continue;
            // Traffic keeps its path constraint. Project both momenta on the
            // active separating axis; friction and spin remain with the player.
            p += axis * (penetration + .001);
            double v = speed(k);
            double closing = v * g.Dot(axis) - velocity.Dot(axis);
            if (closing <= 0.)
                continue;
            peak = std::max(peak, closing);
            double align = g.Dot(axis);
            double impulse = closing * 1.041 / (1. / mass + align * align / 1660.);
            bool through = k >= localEnd();
            double after = std::clamp(v - align * impulse / 1660., 0., through ? 22.6 : 13.72);
            auto* district = port || through ? nullptr : &routes[bit];
            int idx = k - first;
            int ahead = through ? k : leader(k);
            double room =
                ahead == k
                    ? 120.
                    : (port ? arc(travel(ahead) - travel(k)) : district->arc(travel(ahead) - travel(k))) - 5.04;
            if (through) {
                auto& motor = motors[k - localEnd()];
                for (int m = 0; m < cruising; m++)
                    if (m != k - localEnd() && motor.path == motors[m].path)
                        room =
                            std::min(room, motor.path->cycle(motors[m].distance(roadStep) - travel(k)) - 5.04);
            }
            after = std::min(after, std::max(0., (room - .06) / period));
            double next = after * align - velocity.Dot(axis) + .041 * closing;
            if (panels && next > 3.25) {
                // The speed paid by this car is smaller than full closing
                // speed when the other vehicle can move. Use its contact
                // normal and the projected centres to locate the strike.
                panels->strike(next, -axis.Dot(r), -axis.Dot(f), std::clamp(-d.Dot(r) / (2. * width), -1., 1.),
                               std::clamp(-d.Dot(f) / (2. * depth), -1., 1.));
            }
            // The second body feels the opposite impulse. Map it to
            // the other vehicle's own frame even when it follows rails.
            if (impulse > 1660. * 3.25)
                fleet.strike(key(k), std::min(closing, impulse / 1660.), axis.Dot(s), axis.Dot(g),
                             std::clamp(d.Dot(s) / 2.056, -1., 1.), std::clamp(d.Dot(g) / 4.732, -1., 1.));
            velocity += axis * std::max(0., next);
            if (spin) {
                double arm = std::clamp(d.Dot(f), -depth, depth) * axis.Dot(r) -
                             std::clamp(d.Dot(r), -width, width) * axis.Dot(f);
                *spin = std::clamp(*spin - .157 * arm * next, -1.63, 1.63);
            }
            if (port)
                cars[k] = {arc(travel(k) - after * accumulator), after, 0.};
            else if (through) {
                auto& car = motors[k - localEnd()];
                car.motion = {travel(k) - after * roadStep, after, 0.};
                car.station = car.path->seated(car.motion.arcLength);
            } else {
                district->cars[idx] = {district->arc(travel(k) - after * localStep), after, 0.};
                if (district->neighbourhood)
                    district->seat(idx);
            }
        }
    }
    return peak;
}
void Traffic::save(std::ostream& f) const {
    f << "TRAFFIC " << accumulator << "\n";
    for (const auto& a : cars)
        f << a.arcLength << " " << a.speed << " " << a.accel << "\n";
}
bool Traffic::load(std::istream& f) {
    std::string tag;
    if (!(f >> tag >> accumulator) || tag != "TRAFFIC" || !(accumulator >= 0. && accumulator < period))
        return false;
    for (auto& a : cars) {
        if (!(f >> a.arcLength >> a.speed >> a.accel) ||
            !(a.arcLength >= 0. && a.arcLength < loop && a.speed >= 0. && a.speed <= 16. && a.accel >= -10. &&
              a.accel <= 3.))
            return false;
    }
    double total = 0.;
    for (int i = 0; i < count; i++) {
        if (!available(i))
            continue;
        int j = leader(i);
        double gap = j == i ? loop : arc(travel(j) - travel(i));
        if (gap < 4.89)
            return false;
        total += gap;
    }
    if (withdrawn != (1u << count) - 1 && fabs(total - loop) > .0001)
        return false;
    refresh();
    return true;
}
} // namespace tide
