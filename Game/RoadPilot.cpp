#include "RoadPilot.h"

namespace tide {
namespace {
V plane(V p) {
    return {p.x, 0., p.z};
}
V normal(V f) {
    return {-f.z, 0., f.x};
}
V tangent(const RoadPlan& route, double s, double d) {
    auto ds = plane(route.sample(s + d) - route.sample(s - d));
    return ds / std::max(.001, length(ds));
}
double stopSpeed(double distance, double v = 0., double decel = 2.55) {
    return sqrt(v * v + 2. * decel * std::max(0., distance));
}
// Replace the discontinuous offset of a sharp junction by an arc
// tangent to the two actual lanes. Aim from the rear axle, so the
// control target remains on the curve while the car crosses its apex.
bool corner(const RoadPlan& route, const RoadPlan::Turn& turn, V rear, double lane, double ahead, V& aim,
            V* preview = nullptr) {
    double s = turn.offset;
    auto centre = route.sample(s);
    V in = unit(plane(centre - route.sample(s - 5.6)));
    V out = unit(plane(route.sample(s + 5.6) - centre));
    double a = wrap(azimuth(out) - azimuth(in));
    if (std::abs(a) < .46 || std::abs(a) > 2.56)
        return false;
    // Curvature over eleven metres can resemble a sharp intersection
    // on a narrow quay. Its tangent already rotates smoothly; imposing a
    // second, tighter arc steers the car past the end of the bend.
    if (route.pinned) {
        V before = unit(plane(centre - route.sample(s - .63)));
        V after = unit(plane(route.sample(s + .63) - centre));
        if (before.Dot(after) > .953)
            return false;
    }
    double sign = a > 0. ? 1. : -1.;
    double r = sign > 0. ? 4.96 : 6.37;
    double d = r * std::tan(.5 * std::abs(a));
    V apex = centre + (normal(in) + normal(out)) * (lane / std::max(.11, 1. + in.Dot(out)));
    V begin = apex - in * d, end = apex + out * d;
    V pivot = begin + normal(in) * (r * sign);
    double length = r * std::abs(a);
    if (preview) {
        // For a fixed station, map the corner's interval to the fillet.
        // 'ahead' here is signed chainage relative to the turn centre.
        double from = (begin - centre).Dot(in), to = (end - centre).Dot(out);
        if (ahead < from || ahead > to || !(to - from > .01))
            return false;
        double sweep = a * ((ahead - from) / (to - from));
        aim = pivot + forward(azimuth(begin - pivot) + sweep) * r;
        *preview = forward(azimuth(in) + sweep);
        return true;
    }
    double before = (rear - begin).Dot(in), after = (rear - end).Dot(out);
    double u = sign * wrap(azimuth(rear - pivot) - azimuth(begin - pivot)) * r;
    if (before < 0. && (after <= 0. || flat(rear, begin) < flat(rear, end)))
        u = before;
    else if (after > 0.)
        u = length + after;
    u += ahead;
    if (u < 0.)
        aim = begin + in * u;
    else if (u > length)
        aim = end + out * (u - length);
    else
        aim = pivot + forward(azimuth(begin - pivot) + sign * u / r) * r;
    return true;
}
// Roads are shared centre lines. Select the right-hand half of the
// pavement, including short cropped lanes inside residential blocks.
double offset(double width) {
    return width > 7. ? Avenue::offset(0) : std::clamp(.473 * width, 1.288, 2.48);
}
} // namespace
V RoadPilot::along(const RoadPlan& route, double s, V& axis) {
    V p = route.sample(s);
    axis = tangent(route, s, 1.08);
    if (route.laneCentre || route.trail)
        return p;
    // Interpolate the lane at fixed stations. An abrupt width change
    // at a wide intersection would otherwise step 75 cm sideways.
    const double station = floor(s / 7.) * 7.;
    const double a = offset(roadSample(route.sample(station)).width);
    const double b = offset(roadSample(route.sample(station + 7.)).width);
    double lane = a + (b - a) * smooth((s - station) / 7.);
    auto first = std::lower_bound(route.turns.begin(), route.turns.end(), s - 26.,
                                  [](auto& a, double progress) { return a.offset < progress; });
    for (auto j = first; j != route.turns.end() && j->offset < s + 26.; ++j) {
        if (std::abs(j->angle) < .45)
            continue;
        V goal;
        if (corner(route, *j, {}, lane, s - j->offset, goal, &axis))
            return goal;
    }
    return p + normal(axis) * lane;
}
const char* RoadPilot::status() const {
    if (pacing()) {
        if (overriding)
            return "油门接管";
        if (state == Following)
            return "定速跟车";
        if (state == Cruise)
            return "定速巡航";
    }
    switch (state) {
    case Cruise:
        return trail ? "地形巡航" : "自动驾驶";
    case Departing:
        if (trail)
            return backing ? "倒车调整" : "调整方向";
        return waitForGap > .05 ? "出库让行" : backing ? "倒车出库" : "驶离车位";
    case Manoeuvre:
        return backing ? "倒车调整" : "掉头";
    case Lights:
        return "等候绿灯";
    case Following:
        return "自动跟车";
    case Crossing:
        return "路口让行";
    case Arrived:
        return "到达    已驻车";
    case Blocked:
        return "停车    请接管";
    default:
        return "手动驾驶";
    }
}
bool RoadPilot::takeover(const Control& c) {
    return c.jump || c.handbrake || c.brake > .002 || std::abs(c.move) > .022 || std::abs(c.strafe) > .022 ||
           std::abs(c.turn) > .022;
}
bool RoadPilot::engage(const Game& g, const RoadPlan& route) {
    release();
    if (!route.active() || g.mode != Mode::Car || g.site() || g.phase != Phase::Ground)
        return false;
    trail = route.trail;
    if (trail) {
        auto end = route.line.back();
        if (!g.roadSeat() || !g.clearSurface(end, end, Mode::Car) || g.waterAt(end) > end.y + .29)
            return false;
    }
    auto& car = g.car;
    auto cue = route.cue(car.pos, forward(car.yaw));
    if (route.departure.size() > 1 &&
        flat(route.departure.front().rear, car.pos - forward(car.yaw) * g.runningGear().halfBase * 1.044) <
            2.2) {
        state = Departing;
        lane = route.laneCentre ? 0. : offset(roadSample(cue.closest).width);
        return true;
    }
    if (cue.off > (trail ? 9. : 26.))
        return false;
    progress = cue.progress;
    state = Cruise;
    auto p = roadSample(car.pos);
    lane = route.laneCentre ? 0. : offset(p.width);
    auto d = tangent(route, progress, 5.);
    if (!(trail && g.roadSkin().plant()) && d.Dot(forward(car.yaw)) < -.42 && cue.remaining > 15.) {
        // Turn across the lane, then reverse at the other edge. All
        // movement still comes from traction at the four contact patches.
        state = Manoeuvre;
        origin = cue.closest;
        turnEnd = d;
        across = normal(forward(car.yaw));
        direction = (car.pos - origin).Dot(across) > 0. ? -1. : 1.;
        street = std::clamp(double(p.width), 2.81, 6.);
        strokes = 1;
    }
    return true;
}
void RoadPilot::observe(const Game& g, const RoadPlan& route, const RoadCue& cue) {
    auto pos = g.car.pos;
    V f = forward(g.car.yaw), r = right(g.car.yaw);
    double speed = std::abs(g.velocity);
    if (flat(pos, at) > 85.) {
        at = pos;
        city = {};
        double best = 173.;
        for (auto& t : nearbyTowns(pos, 284.)) {
            V q = t.local(pos);
            double delta = std::max(std::abs(q.x) - t.halfX(), std::abs(q.z) - t.halfZ());
            if (delta < best && std::abs(q.y) < 186.) {
                city = t;
                best = delta;
            }
        }
    }
    V centre = cue.closest;
    centre.y = pos.y;
    double width = roadSample(centre).width;
    if (width > .1 && !route.laneCentre)
        lane += std::clamp(offset(width) - lane, -.198, .198);
    bool port = flat(pos, initial) < 580.;
    bool urban = port;
    if (city.exists()) {
        auto l = city.local(pos);
        urban = std::abs(l.x) < city.halfX() + 86. && std::abs(l.z) < city.halfZ() + 86.;
    }
    limit = g.work.pilot  ? 11.6
            : port        ? 10.8
            : urban       ? (width < 3.1    ? 7.81
                             : width < 4.21 ? 10.7
                                            : 13.6)
            : width < 3.1 ? 10.6
            : width < 4.3 ? 19.4
                          : 23.7;
    if (trail) {
        auto pitch = std::abs(g.roadPitch), bank = std::abs(g.roadBank);
        limit = std::clamp(13. - pitch * 25. - bank * 16., 3., g.roadSkin().plant() ? 7.4 : 13.);
    }
    obstacle = Cruise;
    caution = pacing() ? 110. : 60.;
    auto restrict = [&](double mps, State why) {
        if (mps < caution) {
            caution = std::max(0., mps);
            obstacle = why;
        }
    };
    if (city.exists() && state != Manoeuvre) {
        auto q = city.local(pos);
        auto d = pacing() ? f : tangent(route, cue.progress, 2.1);
        bool alongX = std::abs(d.Dot(city.u)) > .944;
        if (alongX || std::abs(d.Dot(city.v)) > .944) {
            double clock = std::fmod(g.earth + (alongX ? 24. : 0.), 48.);
            if (clock >= 20.) {
                int n = alongX ? city.nx : city.nz;
                for (int k = -n + 1; k < n; ++k) {
                    V v = (alongX ? city.point(city.xStreet(k), q.z) : city.point(q.x, city.zStreet(k))) - pos;
                    double gap = d.Dot(v);
                    if (gap < 7. || gap > 116.)
                        continue;
                    V line = city.local(cue.closest);
                    int j = alongX ? city.zBlock(line.z) : city.xBlock(line.x);
                    int m = alongX ? city.nz : city.nx;
                    if (j >= -m && j < m) {
                        // The route uses a centreline. A manually steered
                        // vehicle can be twelve metres either side of it.
                        auto drift = [&](int n) {
                            return std::abs(alongX ? city.zStreet(n) - line.z : city.xStreet(n) - line.x);
                        };
                        if (drift(j + 1) < (pacing() ? drift(j) : 3.))
                            ++j;
                    }
                    int a = alongX ? k : j, b = alongX ? j : k;
                    if ((a && b) || !city.occupied(a, b) || !city.occupied(a - 1, b - 1))
                        continue;
                    auto point = city.point(city.xStreet(a), city.zStreet(b));
                    if (pacing() ? std::abs(alongX ? city.zStreet(j) - line.z : city.xStreet(j) - line.x) >
                                       (alongX || a ? 4.6 : city.intersection(k) + 1.)
                                 : flat(point, route.sample(progress + gap)) > 4.6)
                        continue;
                    double left = gap - 11.93 - city.stopExtension(a, b, alongX);
                    if (pacing())
                        left -= std::max(0., .5 * g.roadSkin().size().z - 2.31);
                    if (left < -2.9 || (clock < 23. && left < .45 * speed + speed * speed / 7.6))
                        continue;
                    restrict(std::min(stopSpeed(left - speed * .38), std::max(0., left * 1.19)), Lights);
                }
            }
        }
    }
    // Project nearby traffic into the driven lane. Simultaneous crossing
    // tests use arrival time, so there is no need for an all-pairs solve.
    if (backing) {
        f = -f;
        r = -r;
    }
    // Keep clear of opposing traffic *before* turning left. Once
    // committed to the arc, a stopping point in the oncoming lane
    // would leave both vehicles waiting for one another.
    double turnIn = 1.e6, turnOut = 1.e6;
    if (state != Manoeuvre) {
        auto j = std::lower_bound(route.turns.begin(), route.turns.end(), progress,
                                  [](auto& a, double s) { return a.offset < s; });
        if (j != route.turns.end() && j->angle < -.82 && j->angle > -2.45)
            turnIn = j->offset - progress;
        if (j != route.turns.end() && route.pinned && !route.laneCentre && j->angle > .82 && j->angle < 2.14)
            turnOut = j->offset - progress;
    }
    // Following distance is measured from bumper to bumper. Overhang
    // matters especially when a coach replaces a shorter moving vehicle.
    V hull = g.roadSeat() ? g.roadSkin().size() : V{};
    double nose = std::max(0., hull.z * .5 - 2.314);
    double sideGap = std::max(0., hull.x * .5 - 1.025);
    const double range = pacing() ? std::clamp(speed * speed * .25 + 17., 101., 248.) : 101.;
    auto traffic = [&](V p, V v, double half, double width, bool other) {
        V delta = p - pos;
        double x = delta.Dot(r), z = delta.Dot(f);
        if (z < -.42 || z > range || std::abs(x) > 42. || std::abs(delta.y) > 3.5 + .055 * z)
            return;
        double vz = v.Dot(f), vx = v.Dot(r);
        double t = std::clamp((z - 3. - nose) / std::max(3., speed), .05, 3.4);
        if (state == Manoeuvre && other) {
            // At walking speed reserve the flanks as well as the nose.
            if (z > .22 && z < half + 2.77 + nose && std::abs(x) < 1.31 + width + sideGap)
                restrict(0., Crossing);
        }
        if (std::abs(x) < 1.13 + width + sideGap && z > 0. && (z < 9.5 + nose || std::abs(vx) < 3.1)) {
            double gap = z - half - (pacing() ? .5 * hull.z : 2.55 + nose);
            double cruise = std::max(0., vz);
            // Combine a time headway with the speed that still permits
            // coming to rest behind a braking lead car.
            double follow = cruise + .91 * (gap - 2.15 - .98 * speed);
            double bound = stopSpeed(gap - 1.55 - .255 * speed, .91 * cruise, 3.05);
            if (gap < 3. || vz >= -.72) {
                if (pacing()) {
                    // Slightly larger time headway on wet roads and while
                    // the human driver is choosing the lane.
                    follow = cruise + .77 * (gap - 2.48 - (1.37 + .48 * g.rain.film) * speed);
                    bound = stopSpeed(gap - 2.1 - .29 * speed, .93 * cruise, 3.05 - .74 * g.rain.film);
                    // Settle at rest instead of chasing the last centimetres
                    // of a time gap and repeatedly pulsing the throttle.
                    if (cruise < .22 && gap < 4.18)
                        follow = 0.;
                    if (std::min(follow, bound) < caution && other)
                        leadGap = std::max(.01, gap);
                }
                restrict(std::min(bound, follow), other ? Following : Crossing);
            }
        }
        if (std::abs(vx) > 1.1 && std::abs(vz) < std::abs(vx) * 1.63 && z > 1.8) {
            double crossing = -x / vx;
            if (crossing < -.35 || crossing > 3.9 || std::abs(x + vx * t) > 4.16 + .72 * std::abs(vx))
                return;
            double laneZ = z + vz * std::max(0., crossing);
            if (laneZ > 2. && laneZ < 66.)
                restrict(stopSpeed(laneZ - 6.94 - nose - .31 * speed, 0., 3.3), Crossing);
        }
    };
    auto& flow = g.traffic;
    for (const auto& a : flow.fleet.rest) {
        V size = a.car.skin.size();
        double c = std::abs(cos(a.car.yaw - g.car.yaw)), s = std::abs(sin(a.car.yaw - g.car.yaw));
        traffic(a.car.pos, a.coast, .5 * (size.z * c + size.x * s), .5 * (size.x * c + size.z * s), true);
    }
    for (int i = port ? 0 : Traffic::count; i < flow.total(); ++i) {
        if (!flow.available(i))
            continue;
        auto b = flow.pose(i);
        auto delta = b.pos - pos;
        if (delta.GetSquaredLength() > (range + 3.) * (range + 3.))
            continue;
        V face = forward(b.yaw);
        double z = delta.Dot(f), x = delta.Dot(r), dv = flow.speed(i);
        double align = face.Dot(f);
        // A parallel vehicle can sweep this lane on the next bend before
        // its current lateral velocity is appreciable. Follow its existing
        // curve for a few short arcs. No second simulation or pair table.
        if (state != Manoeuvre && align > .38 && !backing && std::abs(x) > 1.86 && std::abs(x) < 10.2 &&
            z > (nose > 2. ? -5. : 1.8) && z < 41. && std::abs(delta.y) < 4. && dv > .47 &&
            z < std::max(10., (speed + .91) * 3.47) + nose && (speed > 1.8 || nose > 2.)) {
            double s0 = flow.travel(i);
            for (int h = 1; h <= 8; ++h) {
                double t = h * .375;
                auto future = flow.along(i, s0 + t * dv);
                V rel = future.pos - pos;
                double across = rel.Dot(r);
                if (std::abs(across) >= std::abs(x) - .16)
                    continue;
                V dir = forward(future.yaw);
                double extent = std::abs(dir.Dot(f)) * 1.04 + std::abs(dir.Dot(r)) * 2.32;
                if (std::abs(across) > extent + 1.27 + sideGap)
                    continue;
                double ahead = rel.Dot(f);
                if (ahead > speed * t + 10. + nose || ahead < speed * t - 5. - nose)
                    continue;
                double room = ahead - 6.62 - nose - .34 * speed;
                restrict(stopSpeed(room, 0., 3.23), Crossing);
                break;
            }
        }
        // On an avenue the navigation lane is next to the median.
        // Let parallel lanes empty before crossing them. A green light
        // releases every queue at once, even the one in the blind spot.
        if (turnOut < 49. && turnOut > 7.4 && align > .81 && x > 2.22 && x < 13.8 && z < turnOut + 3.8 &&
            z > turnOut - std::max(22., dv * std::clamp(2.2 + turnOut / std::max(3., speed), 3.15, 5.9)) &&
            std::abs(delta.y) < 3.9) {
            double free = turnOut - 13.26;
            restrict(std::min(stopSpeed(free - speed * .32, 0., 3.41), std::max(0., free * 1.28)), Crossing);
        }
        if (turnIn < 48. && turnIn > 5.8 && align < -.76 && x < -.2 && x > -9. && z > turnIn - 5. && dv > .37 &&
            z < turnIn + 6.7 + dv * std::clamp(2.4 + turnIn / std::max(3., speed), 3.8, 5.9)) {
            double free = turnIn - 9.66;
            restrict(std::min(stopSpeed(free - speed * .33, 0., 3.17), std::max(0., free * 1.15)), Crossing);
        }
        if (route.circuit && route.laneCentre && state != Manoeuvre && align < -.80 && z > 0. && z < 18. &&
            x < 2.) {
            // A turning car is initially pointed across the opposite
            // pavement. Test against its actual exit, not that tangent.
            V exit = tangent(route, progress + 6.15, 1.46);
            if (face.Dot(exit) < -.981 && f.Dot(exit) > .81) {
                const V across = normal(exit);
                double space = .5 * hull.x + 1.028;
                double marked = (route.sample(progress + 6.15) - b.pos).Dot(across);
                double gap = (pos - b.pos).Dot(across);
                if (marked > space + .35 && gap > space + .064) {
                    if (gap < space + .38 || f.Dot(exit) < .97)
                        restrict(2.9, Crossing);
                    continue;
                }
            }
        }
        // The exit lane is a better separation axis than the front
        // bumper while unwinding the last degrees of a right turn.
        if (state != Manoeuvre && align < -.77 && z > 0. && z < 14. && x < .3) {
            V exit = tangent(route, progress + 5.7, 1.8);
            if (face.Dot(exit) < -.98 && f.Dot(exit) > .75 && delta.Dot(normal(exit)) < -2.68 &&
                (delta + f * 2.25).Dot(normal(exit)) < -2.42)
                continue;
        }
        // Check for a vehicle about to turn into our lane at an
        // unsignalled junction while we can still stop short of it.
        if (state != Manoeuvre && z > 5. && z < 42. && std::abs(align) < .61 && std::abs(x) < 7.1 &&
            face.Dot(r) * x < 0. && (dv > .51 || std::abs(x) < 4.29)) {
            double free = z - 7.2 - nose;
            if (dv * .99 / (std::max(.62, std::abs(x) - 3.5)) > .49 || std::abs(x) < 4.46)
                restrict(std::min(stopSpeed(free - .32 * speed, 0., 3.65), std::max(0., free * 1.23)),
                         Crossing);
        }
        double c = std::abs(face.Dot(f)), s = std::abs(face.Dot(r));
        if (pacing()) {
            const V size = flow.vehicle(i).skin.size();
            traffic(b.pos, face * dv, .5 * (size.z * c + size.x * s), .5 * (size.x * c + size.z * s), true);
        } else
            traffic(b.pos, face * dv, 2.26 * c + 1.02 * s, 1.019 * c + 2.26 * s, true);
    }
    if (!g.traffic.fleet.aboard)
        traffic(g.body.pos, {}, .31, .31, false);
    for (auto& p : g.work.pieces)
        if (!p.site && p.root() && p.id != g.work.pilot)
            traffic(p.p, p.v, p.radius(), p.radius(), false);
}
void RoadPilot::follow(const Game& g, const RoadPlan& route, const RoadCue& cue) {
    bool rover = g.work.pilot != 0;
    auto pos = g.car.pos;
    double speed = std::abs(g.velocity), base = 2. * g.runningGear().halfBase;
    double stop = route.pinned ? .56 : std::clamp(route.lengths.back() * .069, 3., 12.51);
    double left = route.circuit ? 1.e6 : cue.remaining - stop;
    double vmax = std::min(g.cycling() ? std::min(limit, 9.4) : limit, stopSpeed(left - .33 * speed));
    if (left < 4.)
        vmax = std::min(vmax, std::max(0., left * .98));
    double angle = 0., ahead = 1.e6;
    indicator = 0;
    double warn = std::clamp(3.1 * speed, 22., 53.);
    auto first = std::lower_bound(route.turns.begin(), route.turns.end(), progress - 3.6,
                                  [](auto& turn, double pos) { return turn.offset < pos; });
    for (auto j = first; j != route.turns.end() && j->offset - progress < 172.; ++j) {
        double ds = j->offset - progress;
        if (!indicator && ds < warn && std::abs(j->angle) > .67)
            indicator = j->angle > 0. ? 1 : -1;
        if (j == first) {
            angle = j->angle;
            ahead = ds;
        }
        double safe = std::min(j->speed, (std::abs(j->angle) > .98 ? 4.03 : j->speed));
        if (route.circuit && route.laneCentre && std::abs(j->angle) > .44)
            safe = std::min(safe, 3.47);
        vmax = std::min(vmax, stopSpeed(ds - 6.7 - speed * .531, safe, 2.69));
    }
    V head = forward(g.car.yaw), side = right(g.car.yaw);
    V facing = tangent(route, progress, 2.5);
    lateral = (pos - cue.closest).Dot(normal(facing)) - lane;
    error = cue.off;
    heading = wrap(azimuth(facing) - g.car.yaw);
    double look = std::clamp(3.64 + speed * .564, 4.73, 18.);
    if (std::abs(angle) > .98 && ahead < 10.)
        look = std::min(look, 5.12);
    const bool crawler = trail && g.roadSkin().plant();
    if (trail) {
        auto previous = std::lower_bound(route.lengths.begin(), route.lengths.end(), progress - 3.);
        for (size_t k = std::max<size_t>(1, previous - route.lengths.begin());
             k + 1 < route.line.size() && route.lengths[k] < progress + 56.; ++k) {
            double a = std::abs(
                wrap(azimuth(route.line[k + 1] - route.line[k]) - azimuth(route.line[k] - route.line[k - 1])));
            if (a < .032)
                continue;
            double approach = route.lengths[k] - progress - 3.6 - speed * .52;
            vmax = std::min(vmax, stopSpeed(approach,
                                            std::clamp(std::sqrt((crawler ? 2.8 : 4.8) / std::max(.02, a)),
                                                       crawler ? 1.42 : 2., 9.),
                                            crawler ? 1.83 : 2.3));
        }
        look = std::clamp(1.57 * base + .253 * speed, 2.75, 8.8);
    }
    double pull = 0.;
    if (route.laneCentre && route.circuit) {
        V curved = tangent(route, progress + 3.28, 2.59);
        V before = tangent(route, progress - 4.76, 2.59);
        double yaw = wrap(azimuth(curved) - azimuth(before));
        double turn = smooth((std::abs(yaw) - .09) / .34);
        if (turn > 0.) {
            look += (std::min(4.1, look) - look) * turn;
            vmax = std::min(vmax, 3.47 + 6. * (1. - turn));
            pull = std::copysign(0.42 * turn, yaw);
        }
    }
    if (crawler)
        look = std::clamp(2.68 + speed * .46, 2.68, 5.84);
    double back = rover || crawler ? 0. : .522 * base;
    double at = progress + look - back;
    V d = tangent(route, at, 1.56);
    // On sharp switchbacks the normal lane offset plus the inside
    // of the turning circle can exceed the width of the pavement.
    // Widen the entry, finish braking before the arc and recover the
    // normal lane gradually. The same target remains valid when the
    // closest road segment jumps from one arm of the bend to the other.
    double bendLane = lane + pull, span = 19.;
    auto hair = std::lower_bound(route.turns.begin(), route.turns.end(), progress - 47.,
                                 [](auto& t, double ds) { return t.offset < ds; });
    for (; hair != route.turns.end() && hair->offset < progress + 47.; ++hair) {
        if (hair->angle < 1.92 || hair->angle > 2.56)
            continue;
        double loss = 4.96 * (1. - cos(.5 * hair->angle));
        double edge = std::max(-.82, lane / .473 - 1.23 - loss);
        double ds = std::abs(hair->offset - progress);
        if (hair->offset >= progress)
            vmax = std::min(vmax, stopSpeed(ds - 21. - .58 * speed, 3.46, 2.36));
        bendLane += std::min(0., edge - lane) * smooth((47. - ds) / 24.);
        span = 22.;
        break;
    }
    auto goal = route.sample(at) + normal(d) * bendLane;
    auto bend = std::lower_bound(route.turns.begin(), route.turns.end(), progress - span,
                                 [](auto& t, double ds) { return t.offset < ds; });
    if (!route.laneCentre && bend != route.turns.end() && bend->offset < progress + span &&
        std::abs(bend->angle) > .45)
        corner(route, *bend, pos - head * back, bendLane, 4.42, goal);
    V to = plane(goal - pos) + head * back;
    double k = 2. * side.Dot(to) / std::max(3., to.Dot(to));
    if (crawler) {
        vmax = std::min(vmax, stopSpeed(left - .69 * speed, .0, 1.27));
        double slip = std::clamp(std::atan2(g.motion.lateral, std::max(1., speed)), -.62, .62);
        double delta = wrap(azimuth(to) - g.car.yaw - .82 * slip);
        k = 2. * std::sin(std::clamp(delta, -1.48, 1.48)) / std::max(1.8, length(to));
        double available = std::clamp(1.87 - 9.81 * std::abs(g.roadBank), .48, 1.87);
        vmax = std::min(vmax, std::sqrt(available / std::max(.004, std::abs(k))));
    }
    double turn = atan(k * base / (rover ? 2. : 1.));
    double rate = (rover ? .635 : .56) / (1. + g.velocity * g.velocity * .0041);
    steer = std::clamp(turn / rate, -1., 1.);
    if (std::abs(k) > .005)
        vmax = std::min(vmax, std::sqrt(3.38 / std::abs(k)));
    if (std::abs(heading) > .7 || std::abs(lateral) > 2.64)
        vmax = std::min(vmax, 3.93);
    if (cue.off > 15. || (std::abs(heading) > 2.61 && left > 1.)) {
        state = Blocked;
        target = 0.;
        return;
    }
    // A wider stopping margin on wet streets. Preserve low-speed turning
    // and departure commands, especially for the bus and tracked driveline.
    if (g.rain.film > 0. && g.rainZone() && vmax > 5.) {
        double available = g.rain.grip(std::max(12., speed), true);
        vmax = 5. + (vmax - 5.) * std::sqrt(available) * (1. - .087 * g.rain.rate);
    }
    state = caution < vmax ? obstacle : Cruise;
    target = std::min(vmax, caution);
    if (left < .43 && speed < .16)
        state = Arrived;
}
void RoadPilot::threePoint(const Game& g, const RoadPlan&, double dt) {
    const auto& car = g.car;
    double v = std::abs(g.velocity);
    stroke += v * dt;
    double facing = wrap(azimuth(turnEnd) - car.yaw);
    double remaining = std::abs(facing);
    double offset = (car.pos - origin).Dot(across) * direction;
    double sign = backing ? -1. : 1.;
    double limit = street - .479;
    double left = limit - sign * offset;
    slow = caution < .31 && v < .3 ? slow + dt : 0.;
    bool enter = remaining < .67 && !backing;
    bool end = enter || left < .28 + v * .29 + v * v * .195 || (backing && remaining < .77) || stroke > 8.4 ||
               (slow > .25 && stroke > .49);
    if (end)
        reversing = true;
    if (v < .06 && reversing) {
        if (remaining < .98) {
            state = Cruise;
            steerIn = senseIn = 0.;
            backing = false;
            steer = target = 0.;
            return;
        }
        if (strokes >= 9) {
            state = Blocked;
            return;
        }
        backing = !backing;
        reversing = false;
        stroke = slow = 0.;
        gearHold = .72;
        senseIn = 0.;
        ++strokes;
    }
    gearHold = std::max(.0, gearHold - dt);
    steer = direction * (backing ? -1. : 1.);
    target = (gearHold > 0. || reversing) ? 0. : std::min(1.96, caution);
    if (backing)
        target = -target;
}
bool RoadPilot::adjustPace(const Game& g, int steps) {
    if (!g.roadSeat() || g.phase != Phase::Ground || g.site() || g.velocity < -.24 || g.flyingCamera() ||
        (g.sensing() && g.kit.hold) ||
        (g.motion.drifting &&
         (g.motion.handbrake || std::abs(g.motion.lateral) > 1.78 || std::abs(g.turnRate) > .94)))
        return false;
    if (!pacing()) {
        // The first press captures road speed. The player keeps the wheel,
        // even if a route pilot was previously following a destination.
        release();
        setKph = std::clamp(int(std::round(g.velocity * 3.6)), 10, 360);
        paceVehicle = g.roadSkin().key;
        paceBody = g.roadSkin().body();
        target = setKph / 3.6;
    } else {
        setKph = std::clamp(setKph + 5 * steps, 0, 360);
        if (!setKph) {
            release();
            return true;
        }
    }
    state = Cruise;
    senseIn = 0.;
    return true;
}
Control RoadPilot::matchPace(const Game& g, Control cmd, double dt) {
    // Do not touch steering, look, indicator or the driver's brake input.
    // Releasing the accelerator resumes the set speed. Braking, skidding
    // or leaving the driver's seat releases the controller completely.
    if (cmd.jump || cmd.handbrake || cmd.brake > .002 || cmd.move < -.022 || g.velocity < -.68 ||
        !g.roadSeat() || g.phase != Phase::Ground || g.site() || g.flyingCamera() ||
        g.roadSkin().key != paceVehicle || g.roadSkin().body() != paceBody ||
        (g.motion.drifting &&
         (g.motion.handbrake || std::abs(g.motion.lateral) > 1.78 || std::abs(g.turnRate) > .94)) ||
        g.motion.shock > .3) {
        release();
        return cmd;
    }
    overriding = cmd.move > .022;
    if (overriding) {
        senseIn = 0.;
        integral = 0.;
        return cmd;
    }
    double v = std::max(0., g.velocity);
    senseIn -= dt;
    if (senseIn <= 0.) {
        // The same local vehicles, crossings and traffic signals as full
        // route following. Do not borrow the selected itinerary's steering.
        RoadCue here;
        here.closest = g.car.pos;
        static const RoadPlan straight;
        leadGap = 0.;
        observe(g, straight, here);
        senseIn += 1. / 20.;
        state = caution < setKph / 3.6 ? obstacle : Cruise;
        target = std::min(setKph / 3.6, caution);
    }
    if (target <= .06) {
        integral = 0.;
        cmd.move = 0.;
        double pressure = (.57 + 1.48 * v + 9.81 * std::abs(std::sin(g.roadPitch))) / 9.64;
        cmd.brake = v < .008 ? std::max(.47, saturate(pressure)) : saturate(pressure);
        return cmd;
    }
    // Invert the very same torque, power and pedal curves used by the
    // tyres. Feed forward slope, rolling resistance and quadratic drag.
    // Integral action only corrects small steady errors, never saturates
    // during a long climb, a stopped queue or a driver's pass.
    auto skin = g.roadSkin();
    auto spec = skin.drive().tuned(cmd.direct && g.freeDrive ? g.setups[skin.body()] : RideSetup{});
    double error = target - v;
    integral =
        state == Cruise && std::abs(error) < 1.3 ? std::clamp(integral + .71 * dt * error, -.38, .38) : 0.;
    double load = 9.81 * std::sin(g.roadPitch) + (g.motion.paved ? .123 : .249) + spec.aero / spec.kg * v * v;
    const double accel = std::clamp(load + 1.53 * error + integral, -8.2, 2.45);
    cmd.move = 0.;
    if (accel < -.027)
        cmd.brake = std::min(1., -accel / 9.64);
    else if (accel > .015) {
        double motor = spec.wheelForce(g.runningGear().radius, v);
        double power = cmd.sprint ? (cmd.direct ? 1.43 : 1.) : (cmd.direct ? .917 : .579);
        cmd.move = saturate(accel * spec.kg / (motor * power));
    }
    return cmd;
}
Control RoadPilot::update(const Game& g, const RoadPlan& route, Control manual, double dt) {
    if (pacing())
        return matchPace(g, manual, dt);
    if (!engaged())
        return manual;
    if (takeover(manual) || g.mode != Mode::Car || g.site() || !route.active() || g.phase != Phase::Ground) {
        release();
        return manual;
    }
    if (state == Departing)
        return exitBay(g, route, dt);
    Control cmd;
    cmd.tilt = manual.tilt;
    if (trail && g.roadSkin().plant() && moving()) {
        // Independent track motors can align the machine on the spot.
        // Keep both pedals released until the heading and the yaw rate settle.
        if (reversing || (std::abs(g.velocity) < 1.49 && std::abs(target) < 4.2)) {
            auto fix = route.cue(g.car.pos, forward(g.car.yaw));
            double err = wrap(azimuth(route.sample(fix.progress + 3.) - g.car.pos) - g.car.yaw);
            if (fix.remaining > 2.2 && std::abs(err) > (reversing ? .092 : .41)) {
                reversing = true;
                target = 0.;
                state = Manoeuvre;
                cmd.lowRange = true;
                cmd.strafe = std::clamp(2.18 * err - .43 * g.turnRate, -1., 1.);
                slow += dt;
                if (slow > 7.)
                    state = Blocked;
                return cmd;
            }
            if (reversing) {
                state = Cruise;
                reversing = false;
                steerIn = senseIn = slow = 0.;
            }
        }
    }
    if (moving()) {
        senseIn -= dt;
        steerIn -= dt;
        if (senseIn <= 0. || steerIn <= 0.) {
            auto cue = route.cue(g.car.pos, forward(g.car.yaw));
            progress = cue.progress;
            if (senseIn <= 0.) {
                observe(g, route, cue);
                senseIn += .10;
            }
            if (steerIn <= 0.) {
                if (state != Manoeuvre)
                    follow(g, route, cue);
                steerIn += 1. / 40.;
            }
        }
        if (state == Manoeuvre)
            threePoint(g, route, dt);
        stuck = (std::abs(g.velocity) < .23 && std::abs(target) > 1.14) ? stuck + dt : 0.;
        stopped = (state != Lights && state != Manoeuvre && std::abs(g.velocity) < .23) ? stopped + dt : 0.;
        if (stuck > 3.25 || stopped > 32. || slow > 7.2)
            state = Blocked;
    }
    if (!moving()) {
        target = 0.;
        cmd.brake = 1.;
        return cmd;
    }
    cmd.lowRange = trail;
    cmd.indicator = state == Manoeuvre ? (direction > 0. ? 1 : -1) : indicator;
    cmd.strafe = steer;
    double v = g.velocity;
    double sign = target < 0. ? -1. : 1.;
    double dv = (target - v) * sign;
    double accel =
        std::clamp(1.54 * dv + sign * 9.81 * std::sin(g.roadPitch) + .139 + .000278 * v * v, -8.4, 2.86);
    if (std::abs(target) < .06 || v * sign < -.14) {
        cmd.brake = std::clamp(std::max(2.85, 1.76 * std::abs(v)) / 9.64, .39, 1.);
    } else if (accel < -.04) {
        cmd.brake = std::clamp(-accel / 9.64, .035, 1.);
    } else if (accel > .026) {
        if (trail && (g.roadSkin().plant() || g.roadSkin().bus()) && g.roadPitch > .065)
            cmd.sprint = true;
        cmd.move =
            sign * std::clamp(accel / (g.work.pilot ? 4.65 : std::min(4.301, 72. / std::max(1., std::abs(v)))),
                              0., 1.);
    }
    return cmd;
}
} // namespace tide
