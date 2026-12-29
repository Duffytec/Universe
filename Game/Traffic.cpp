#include "World.h"
#include "Districts.h"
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
    for (int i = 0; i < count; ++i) {
        double s = loop * i / count;
        cars[i] = {s, std::min(9.76, sqrt(29. + corner(s) * 3.52)), 0.};
    }
    refresh();
}
double Traffic::travel(int i) const {
    if (i >= localEnd())
        return motors[i - localEnd()].distance(roadStep);
    if (i >= count) {
        auto& lane = routes[(i - count) / Lane::capacity];
        auto& car = lane.cars[(i - count) % Lane::capacity];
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
        auto& car = routes[(i - count) / Lane::capacity].cars[(i - count) % Lane::capacity];
        return std::max(0., car.speed + car.accel * localStep);
    }
    return std::max(0., cars[i].speed + cars[i].accel * accumulator);
}
bool Traffic::braking(int i) const {
    if (i >= localEnd())
        return motors[i - localEnd()].motion.accel < -.69 || speed(i) < .61;
    if (i >= count)
        return routes[(i - count) / Lane::capacity].cars[(i - count) % Lane::capacity].accel < -.69 ||
               speed(i) < .61;
    return cars[i].accel < -.69 || speed(i) < .61;
}
double Traffic::steer(int i) const {
    auto s = travel(i);
    if (i >= localEnd())
        return motors[i - localEnd()].path->wheel(s);
    if (i >= count) {
        auto& lane = routes[(i - count) / Lane::capacity];
        return atan(2.79 * wrap(lane.pose(s + 1.56).yaw - lane.pose(s - 1.56).yaw) / 3.12);
    }
    return atan(2.79 * wrap(roadAt(s + 1.56).yaw - roadAt(s - 1.56).yaw) / 3.12);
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
        return routes[(i - count) / Lane::capacity].pose(travel(i));
    return roadAt(travel(i));
}
void Traffic::refresh() {
    static_assert(count < 32);
    field.fill(0);
    for (int k = 0; k < count; k++) {
        V p = roadAt(cars[k].arcLength).pos;
        // One tick of travel plus the bounding circles of both vehicles.
        for (int j = tileZ(p.z - 7.6); j <= tileZ(p.z + 7.6); j++)
            for (int i = tileX(p.x - 7.6); i <= tileX(p.x + 7.6); i++)
                field[j * columns + i] |= 1u << k;
    }
}

namespace {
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
Pilot Traffic::Lane::pose(double s) const {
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
namespace {
template <size_t N>
void follow(std::array<Traffic::Vehicle, N>& cars, const Traffic::Lane* lane, V walker, V remote, V remoteVel,
            double yaw, V walkerVel, const Traffic* highway = nullptr) {
    constexpr int count = N;
    constexpr double period = Traffic::period;
    auto cycle = [lane](double s) { return lane ? lane->arc(s) : arc(s); };
    auto atDistance = [lane](double s) { return lane ? lane->pose(s) : roadAt(s); };
    for (auto& car : cars) {
        car.arcLength = cycle(car.arcLength + car.shift(period));
        car.speed = std::max(0., car.speed + car.accel * period);
    }
    auto next = cars;
    for (int i = 0; i < count; i++) {
        auto& car = cars[i];
        auto& lead = cars[(i + 1) % count];
        double s = car.arcLength, v = car.speed, front = lead.speed;
        double gap = cycle(lead.arcLength - s) - 5.04;
        if (lane) {
            double halt = lane->signalGap(s, v);
            if (halt < gap) {
                gap = halt;
                front = 0.;
            }
        }
        auto here = atDistance(s);
        auto detect = [&](V point, V velocity, double width, double length, double heading) {
            V delta = point - here.pos;
            if (delta.y > 2.32 || delta.y < -2. || delta.Dot(delta) > 42. * 42. || gap < 0.)
                return;
            for (double d = 0.; d < std::min(36., gap + 6.); d += 2.) {
                auto at = atDistance(s + d);
                V f = forward(at.yaw), r = right(at.yaw);
                double a = std::abs(sin(heading - at.yaw)), b = std::abs(cos(heading - at.yaw));
                V predicted = point - at.pos;
                double longitudinal = predicted.Dot(f);
                if (fabs(longitudinal) > 1.32)
                    continue;
                // Sweep the complete crossing interval, from our nose entering
                // the other vehicle's lane to our tail clearing it. A sample
                // at a single future instant misses fast perpendicular traffic.
                double travel = d + longitudinal;
                double bow = 2.54 + length * b + width * a;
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
        detect(remote, remoteVel, 1.033, 2.309, yaw);
        if (highway) {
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
        double goal = 1.54 + approach;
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
        if (!closest.exists()) {
            used = 0;
            intercity(dt, epoch, eye, walker, remote, velocity, yaw, walkerVel);
            return;
        }
        const auto& t = closest;
        const bool same = used && settlement == t.seed;
        const bool metro = (t.place >= 0 || t.city.valid()) && (t.nx > 2 || t.nz > 2);
        if (metro || !same) {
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
            auto add = [&](int i0, int i1, int j0, int j1, uint32_t id, double phase) {
                auto& lane = routes[used++];
                int before = find(id);
                if (before >= 0) {
                    lane = old[before];
                    return;
                }
                int nx = i1 - i0, nz = j1 - j0;
                lane.circuit = id;
                lane.clock = epoch - localStep;
                double x0 = t.xStreet(i0) + offsetFor(i0, true), x1 = t.xStreet(i1) - offsetFor(i1, true);
                double z0 = t.zStreet(j0) + offsetFor(j0, false), z1 = t.zStreet(j1) - offsetFor(j1, false);
                lane.p = t.point(x0 + tightRadius, z1 - tightRadius);
                lane.x = x1 - x0 - 2. * tightRadius;
                lane.z = z1 - z0 - 2. * tightRadius;
                lane.u = t.u;
                lane.v = t.v;
                lane.yaw = t.yaw;
                lane.phase = phase * lane.lap();
                lane.intersections = 0;
                auto stop = [&](int i, int j, double s, bool across) {
                    if ((!i || !j) && t.occupied(i, j) && t.occupied(i - 1, j - 1))
                        lane.stops[lane.intersections++] = {lane.arc(s - 11.4), across};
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
                for (int i = 0; i < Lane::capacity; ++i) {
                    double d = lane.arc(lane.phase + lane.clock * 6.1 + lane.lap() * i / Lane::capacity);
                    for (int avoid = 0; avoid < 6; ++avoid) {
                        auto q = lane.pose(d).pos;
                        if (flat(q, walker) > 13. && flat(q, remote) > 18.)
                            break;
                        d = lane.arc(d - 9.1);
                    }
                    lane.cars[i] = {d, std::min(8.1, sqrt(13.54 + lane.nextTurn(d) * 3.21)), 0.};
                }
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
                std::array<Candidate, routeLimit> selected{};
                int n = 0;
                V q = t.local(eye);
                auto offer = [&](int i, int u, int j, int v) {
                    double dx = std::max({0., t.xStreet(i) - q.x, q.x - t.xStreet(u)});
                    double dz = std::max({0., t.zStreet(j) - q.z, q.z - t.zStreet(v)});
                    if (dx * dx + dz * dz > 464. * 464.)
                        return;
                    uint32_t id = uint32_t((j + Town::limit) * 2 * Town::limit + i + Town::limit);
                    double score = std::sqrt(dx * dx + dz * dz) - (find(id) >= 0 ? 44. : 0.);
                    if (n == routeLimit && selected.back().score <= score)
                        return;
                    int k = std::min(n, routeLimit - 1);
                    while (k > 0 && score < selected[k - 1].score) {
                        selected[k] = selected[k - 1];
                        --k;
                    }
                    selected[k] = {i, u, j, v, id, score};
                    if (n < routeLimit)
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
void Traffic::update(double dt, V walker, V remote, V remoteVel, double yaw, V walkerVel) {
    // Smooth constant-acceleration interpolation between controller ticks.
    // Longitudinal control uses relative speed and a dynamic bumper gap (IDM).
    accumulator += dt;
    while (accumulator >= period - 1.e-12) {
        accumulator = std::max(0., accumulator - period);
        follow(cars, nullptr, walker, remote, remoteVel, yaw, walkerVel);
        refresh();
    }
}
double Traffic::contact(V& p, double yaw, double width, double depth, double height, double mass, V& velocity,
                        double* spin) {
    int i = tileX(p.x), j = tileZ(p.z);
    bool port = i >= 0 && j >= 0 && i < columns && j < rows;
    if (port && (p.y > 2.43 || p.y + height < 0.))
        return 0.;
    static_assert(capacity - count <= 64);
    uint64_t mask = port ? field[j * columns + i] : 0u;
    if (!port) {
        constexpr uint32_t laneMask = (1u << Lane::capacity) - 1u;
        constexpr double margin = 6.; // bounding circles of a striking pair
        for (int k = 0; k < used; ++k) {
            auto& l = routes[k];
            V d = p - l.p;
            if (d.y > 2.43 || d.y + height < 0.)
                continue;
            double x = d.Dot(l.u), z = -d.Dot(l.v);
            double border =
                std::min({x + tightRadius, l.x + tightRadius - x, z + tightRadius, l.z + tightRadius - z});
            if (border >= -margin && border < margin + tightRadius)
                mask |= laneMask << (k * Lane::capacity);
        }
        // The cached station may be one 100 ms step behind. Inflate the
        // broad phase by the maximum travel, then use the live oriented box.
        for (int k = 0; k < cruising; ++k)
            if ((p - motors[k].station.pos).GetSquaredLength() < 10. * 10.)
                mask |= uint64_t(1) << (used * Lane::capacity + k);
    }
    if (!mask)
        return 0.;
    V f = forward(yaw), r = right(yaw);
    double peak = 0.;
    for (int k = port ? 0 : count; mask; ++k, mask >>= 1) {
        if (!(mask & 1u))
            continue;
        Pilot other = pose(k);
        V d = p - other.pos;
        if (d.y + height < 0. || d.y > (identity(k) % 4 == 2 ? 2.327 : 1.889))
            continue;
        d.y = 0.;
        if (d.Dot(d) > 34.)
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
        auto* district = port || through ? nullptr : &routes[(k - count) / Lane::capacity];
        int idx = port ? 0 : (k - count) % Lane::capacity;
        double room = through ? 120.
                      : port  ? arc(travel((k + 1) % count) - travel(k)) - 5.04
                              : district->arc(travel(k - idx + (idx + 1) % Lane::capacity) - travel(k)) - 5.04;
        if (through) {
            auto& motor = motors[k - localEnd()];
            for (int m = 0; m < cruising; m++)
                if (m != k - localEnd() && motor.path == motors[m].path)
                    room = std::min(room, motor.path->cycle(motors[m].distance(roadStep) - travel(k)) - 5.04);
        }
        after = std::min(after, std::max(0., (room - .06) / period));
        double next = after * align - velocity.Dot(axis) + .041 * closing;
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
        } else
            district->cars[idx] = {district->arc(travel(k) - after * localStep), after, 0.};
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
        double gap = arc(travel((i + 1) % count) - travel(i));
        if (gap < 4.89)
            return false;
        total += gap;
    }
    if (fabs(total - loop) > .0001)
        return false;
    refresh();
    return true;
}
} // namespace tide
