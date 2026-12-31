#include "ScoutPilot.h"
#include "RoadPilot.h"
#include "Landscape.h"
#include "Wharf.h"
#include "Viaduct.h"
#include "RangeDeck.h"

namespace tide {
namespace {
double summit(const Game& g, V p) {
    // The district index ranges from each town's base to 205 m
    // above it. Keep the roof query inside
    // that range, even at towns two kilometres above sea level.
    if (!g.site()) {
        if (RangeDeck::near(p, 15.))
            return 117.;
        auto h = earthFloor(p.x, p.z);
        p.y = h + 190.;
        // Trees and power lines are obstructions, not landing floors.
        // Clear their local height envelope without raycasting every
        // trunk. Vegetation shares the same climate factor as Landscape.
        double canopy = 14.8;
        if (h > -.38)
            canopy += 14.4 * smooth((regionAt(p.x, p.z).forest - .51) * 2.36);
        return std::max({h + canopy, citySupport(p, &g.traffic.fleet), g.waterAt(p)});
    }
    p.y = 9000.;
    return std::max(g.floorAt(p) + (g.alpine ? 13.75 : 0.), g.waterAt(p));
}
double stopping(double d, double a) {
    return std::sqrt(2. * a * std::max(.0, d));
}
bool mooring(const Game& g, V pos, double beam, double yaw) {
    if (g.site())
        return false;
    // The fixed pier spans the surface even as the water falls below the
    // walking height. Give the pilot room to round the end before turning.
    if (ShuttleBoat::overPier(pos, beam + 2.5) ||
        (std::abs(pos.x - ShuttleBoat::berthX) < ShuttleBoat::halfBeam + beam + 3.2 &&
         std::abs(pos.z - ShuttleBoat::berthZ) < ShuttleBoat::halfLength + beam + 1.8))
        return true;
    if (auto* jetty = nearbyBerth(pos, beam)) {
        V speed{};
        if (jetty->contact(pos, speed, yaw, V(2. * beam, .81, 2.7 * beam)))
            return true;
    }
    std::array<Pier, 8> pile;
    int n = crossingPiles(pos, beam + .45, pile);
    for (int k = 0; k < n; ++k)
        if (flat(pile[k].centre, pos) < beam + pile[k].radius + .32)
            return true;
    return false;
}
// Test the actual timetable, including curves and the berth dwell, only in
// the home harbour. Leave a margin for the skiff's acceleration and chop.
// A fixed forward ray alone confuses a ferry crossing ahead with a sandbar.
double ferryConflict(const Game& g, V p, V path, double surge, double beam, double remaining) {
    if (g.site() || p.x < -158. || p.x > 15. || p.z < -156. || p.z > 142.)
        return 0.;
    // Once committed, clear the crossing. Stopping in the lane can put
    // the skiff directly under the next bow.
    double lane = ShuttleBoat::laneDistance(p);
    if (lane < beam + 3.2)
        return 0.;
    const auto& ships = g.ferries().ships;
    double v = std::clamp(surge, 0., 7.);
    double cruise = std::max(v, 5.1);
    double ramp = (cruise - v) / 2.;
    for (int k = 0; k < SeaTraffic::count; ++k) {
        if (flat(ships[k].centre, p) > 106.)
            continue;
        ShuttleBoat ferry;
        for (double t = .25; t <= 9.5; t += .25) {
            ferry.steer(k, g.earth + t);
            double a = std::min(t, ramp);
            // Approximate acceleration from rest at 2 m/s² to cruise.
            double along = std::min(v * a + a * a + (t - a) * cruise, remaining);
            V d = p + path * along - ferry.centre;
            double pad = beam + 1.26 + .275 * t;
            // A helm change and wind can reduce progress. Sweep the interval
            // from a slow approach to the expected position in ferry space.
            double trail = along * .38;
            d -= path * (.5 * trail);
            if (std::abs(d.Dot(ferry.R)) <
                    ShuttleBoat::halfBeam + pad + .5 * trail * std::abs(path.Dot(ferry.R)) &&
                std::abs(d.Dot(ferry.Z)) <
                    ShuttleBoat::halfLength + pad + .5 * trail * std::abs(path.Dot(ferry.Z)))
                return t;
        }
    }
    return 0.;
}
double skim(const Game& g, V p) {
    double w = g.waterAt(p);
    p.y = w + .4;
    // The walkable deck is handled by ferryConflict(), never as seabed.
    if (auto* ferry = g.nearFerry(p))
        p.y = ferry->centre.y - .5;
    return w - g.floorAt(p);
}
} // namespace
const char* ScoutPilot::status() const {
    if (tracking())
        return state == Climb ? "跟拍    避障" : "跟车航拍";
    switch (state) {
    case Lost:
        return "车辆离开范围    悬停";
    case Plotting:
        return carrier == Mode::Car ? "勘察坡度" : "检查水深";
    case Climb:
        return "自动爬升";
    case Cruise:
        return carrier == Mode::Drone ? "自动飞行" : carrier == Mode::Car ? "地形巡航" : "自动航行";
    case Brake:
        return "接近航点";
    case Hold:
        if (carrier == Mode::Car && offset > 2.)
            return "可达边界    驻车";
        return carrier == Mode::Drone ? "到达    悬停"
               : carrier == Mode::Car ? "到达    驻车"
                                      : "到达    减速漂航";
    case Yield:
        return "礼让渡船";
    case Shoal:
        return "浅滩    请接管";
    case Obstacle:
        return "前方受阻    请接管";
    case LowPower:
        return "电量低    B 补能";
    default:
        return "手动";
    }
}
const char* ScoutPilot::waterTarget(const Game& g, V point) {
    auto p = g.active().pos;
    const double d = flat(p, point);
    if (!(d > 3.) || !std::isfinite(d))
        return "请将准星移到前方";
    auto pod = g.helmPod();
    if (!pod || (!g.freeDrive && pod->drive.energy < .006))
        return "请先按 B 接入电芯";
    if (!g.freeDrive && d > pod->drive.energy * 4800.)
        return "电量有限    请选近处航点";
    point.y = g.waterAt(point);
    auto beam = std::clamp(g.work.pieces[pod->base].radius(), 1.18, 3.2);
    if (!g.site() && ShuttleBoat::laneDistance(point) < beam + 4.8)
        return "渡船航道    请改选航道外的水面";
    if (mooring(g, point, beam, azimuth(point - p)))
        return "航点被挡住    请选择开阔水面";
    if (skim(g, point) < .58)
        return "航点水深不足";
    return nullptr;
}
const char* ScoutPilot::preflight(Game& g, double d) {
    auto& q = g.quad;
    if (!g.freeDrive && g.droneCharge < 4.)
        return "电量低   B 补能";
    if (q.live && q.top().y < .44)
        return "先按 X 恢复定高";
    auto& spec = q.spec();
    if (!g.freeDrive && d > g.droneCharge * .01 * spec.minutes * 60. * spec.cruise * .78)
        return "电量有限    请选近处航点";
    if (q.stopped)
        g.switchMotors();
    if (!q.live || q.mode != Quad::Height)
        q.select(Quad::Height, g.drone);
    return nullptr;
}
const char* ScoutPilot::engage(Game& g, V point) {
    if (!available(g) && !(g.mode == Mode::Car && g.phase == Phase::Ground))
        return "当前载具不可用";
    bool air = g.mode == Mode::Drone;
    auto p = g.active().pos;
    double d = flat(p, point);
    if (!(d > 3.) || !std::isfinite(d))
        return "请将准星移到前方";
    V original = point;
    if (g.mode == Mode::Car) {
        point.y = g.floorAt(point);
        if (!std::isfinite(point.y) || !g.clearSurface(point, point, Mode::Car) ||
            g.waterAt(point) > point.y + .34)
            return "航点受阻    请选择可通行的地面";
        if (!parkingSpot(g, point))
            return "坡面过陡    请在平缓处选点";
        d = flat(point, p);
        if (d < 2.)
            return "停车点已在车旁";
    } else if (air) {
        if (auto err = preflight(g, d))
            return err;
    } else {
        if (auto reason = waterTarget(g, point))
            return reason;
    }
    release();
    carrier = g.mode;
    state = air ? Climb : Cruise;
    start = p;
    requested = original;
    offset = flat(original, point);
    target = point;
    target.y = air ? summit(g, point) + 10. : carrier == Mode::Car ? point.y : g.waterAt(point);
    altitude = std::max(p.y, target.y);
    distance = d;
    course = azimuth(target - p);
    if (carrier == Mode::Skiff && !g.site()) {
        // The inside channel ends at the pier. A ray fan would see free
        // water on alternate sides of the ferry berth and turn back into
        // the dead end. Keep both outside corners until the stern clears.
        const auto& jet = *g.helmPod();
        double beam = std::clamp(g.work.pieces[jet.base].radius(), 1.18, 3.2);
        double quay = ShuttleBoat::dockZ, track = ShuttleBoat::berthX;
        if ((start.z - quay) * (target.z - quay) < 0. && std::min(start.x, target.x) > track &&
            std::max(start.x, target.x) < -6.) {
            double side = target.z > start.z ? 1. : -1.;
            double outer = track - ShuttleBoat::halfBeam - beam - 7.9;
            double north = ShuttleBoat::berthZ - ShuttleBoat::halfLength - beam - 6.2;
            double south = quay + beam + 10.1;
            waypoints = {{outer, 0., side > 0 ? north : south}, {outer, 0., side > 0 ? south : north}, target};
        }
    }
    if (carrier == Mode::Car)
        surveyTrail(g);
    return nullptr;
}
double ScoutPilot::airClearance(const Game& g, bool scan, V dir, double lookAhead, double minimum) {
    auto p = g.drone.pos;
    auto& q = g.quad;
    auto& spec = q.spec();
    double along = q.velocity.Dot(dir);
    if (scan) {
        double y = summit(g, p);
        double top = std::max(y + 10., minimum);
        double room = 1.e4;
        // Probe the intended flight path, including both rotor tips.
        // Narrow obstacles are checked densely inside braking distance.
        double span = std::max(.63, spec.clearance + .35);
        V side = {-dir.z * span, 0., dir.x * span};
        for (double s = 0.; s < lookAhead;) {
            s = std::min(lookAhead, s + (s < 19. ? 1.6 : s < 39. ? 2.8 : 5.6));
            V probe = p + dir * s;
            double level = summit(g, probe);
            if (s < 35.)
                level = std::max({level, summit(g, probe + side), summit(g, probe - side)});
            if (level + 6. > p.y)
                room = std::min(room, s);
            top = std::max(top, level + 10.);
        }
        height = top;
        clear = room;
    }
    if (q.impact > .14 || q.top().y < .34)
        state = Obstacle;
    if (!g.freeDrive && g.droneCharge <= 2.)
        state = LowPower;
    if (state == Obstacle || state == LowPower)
        return -1.;
    // Hold the last safe altitude over a gap. Descend slowly after
    // crossing a rooftop, well clear of the trailing edge.
    if (height > altitude || age < .06)
        altitude = height;
    else
        altitude = std::max(height, altitude - .047);
    double vertical = altitude - p.y;
    double vz = std::clamp(vertical * .92 - .16 * q.velocity.y, -std::min(2., spec.descend), spec.climb);
    input.lift = std::abs(vz) < .042 ? 0. : vz / (vz > 0. ? spec.climb : spec.descend);
    return stopping(clear - 5.7 - .68 * std::max(.0, along), 2.33);
}
void ScoutPilot::air(const Game& g, bool scan) {
    auto p = g.drone.pos;
    auto& q = g.quad;
    auto& spec = q.spec();
    V dir = target - p;
    dir.y = 0.;
    dir = dir / std::max(.02, distance);
    double along = q.velocity.Dot(dir);
    double vmax = std::min(spec.cruise, 10.4);
    double cruise =
        std::min({vmax, .73 * distance, stopping(distance - .043 - std::max(0., along) * .64, 2.28)});
    double cap = airClearance(g, scan, dir, std::min(74., distance), start.y);
    if (cap < 0.)
        return;

    speed = std::min(cruise, cap);
    if (distance < .63 && std::hypot(q.velocity.x, q.velocity.z) < .47)
        state = Hold;
    if (state == Hold && distance < 1.38)
        speed = std::clamp(distance * .62 - along * .28, 0., .76);
    else
        state = cap < cruise ? Climb : distance < 19. ? Brake : Cruise;
    if (distance > 3.)
        course = azimuth(dir);
    input.turn = std::clamp(wrap(course - q.heading) * 1.47, -.75, .75);
    input.move = speed * dir.Dot(forward(q.heading)) / spec.cruise;
    input.strafe = speed * dir.Dot(right(q.heading)) / spec.cruise;
}
void ScoutPilot::boat(const Game& g, bool scan) {
    auto& pod = *g.helmPod();
    auto& jet = pod.drive;
    auto& hull = g.work.pieces[pod.base];
    auto p = pod.p;
    auto f = forward(pod.yaw), r = right(pod.yaw);
    double u = pod.v.Dot(f), side = pod.v.Dot(r);
    if (!g.freeDrive && jet.energy <= .003)
        state = LowPower;
    if (state == Hold || state == Shoal || state == Obstacle || state == LowPower) {
        input.brake = 1.;
        return;
    }
    if (next + 1 < waypoints.size() && flat(p, waypoints[next]) < 5.5) {
        ++next;
        holdSide = 0;
        scan = true;
    }
    bool turn = next + 1 < waypoints.size();
    V guide = turn ? waypoints[next] : target;
    double leg = turn ? flat(p, guide) : distance;
    double bearing = azimuth(guide - p);
    if (scan) {
        double beam = std::clamp(hull.radius(), 1.18, 3.2);
        auto reach = [&](double yaw, double extent) {
            V f = forward(yaw), wing = right(yaw) * beam;
            for (double d = 2.; d <= extent; d += d < 14. ? 1.6 : 2.6) {
                V q = p + f * d;
                if (skim(g, q) < .52 || skim(g, q - wing) < .52 || skim(g, q + wing) < .52 ||
                    mooring(g, q, beam, yaw))
                    return d;
            }
            return 1.e4;
        };
        double range = std::min(39., leg);
        clear = reach(pod.yaw, range);
        // The forward ray limits speed. Test other headings only
        // when the route actually passes through a shoal. A short
        // heading memory keeps us on one side of the obstruction.
        double open = std::abs(wrap(pod.yaw - bearing)) < .028 ? clear : reach(bearing, range);
        course = bearing;
        if (open < range && distance > 3.) {
            double best = -1.e6, travel = 0.;
            for (int n = 0; n < 15; ++n) {
                int step = (n + 1) / 2 * (n % 2 == 0 ? -1 : 1);
                double deviation = .229 * step;
                double room = !n ? open : reach(bearing + deviation, range);
                double yaw = wrap(bearing + deviation);
                double score = std::min(room, range) * (.7 + .3 * cos(deviation)) - 4.3 * std::abs(deviation) -
                               2.8 * std::abs(wrap(pod.yaw - yaw));
                if (turnSide * step < 0 && holdSide > 0.)
                    score -= 6.;
                if (score > best) {
                    best = score;
                    course = yaw;
                    travel = room;
                }
            }
            if (travel < 5. && clear < 6.)
                state = Shoal;
            if (travel > 9. && std::abs(wrap(course - bearing)) > .13) {
                turnSide = wrap(course - bearing) < 0. ? -1 : 1;
                holdSide = 31;
            }
        } else if (holdSide > 0.)
            --holdSide;
        if (state != Shoal) {
            double encounter = ferryConflict(g, p, forward(course), u, beam, leg);
            if (encounter > 0.)
                waitUntil = std::max(waitUntil, age + std::clamp(encounter * .62, 1.1, 3.));
        }
    }
    if (distance < 3.5) {
        state = Hold;
        input.brake = 1.;
        speed = 0.;
        return;
    }
    double err = wrap(course - pod.yaw);
    if (state == Shoal || age < waitUntil) {
        if (state != Shoal)
            state = Yield;
        input.brake = 1.;
        speed = 0.;
        return;
    }
    double space = std::min(clear - 3.5, leg - 1.7);
    speed = std::min({6.65, stopping(space - .95 * std::max(0., u), 1.44), std::max(.0, space * .97)});
    // A narrow roll radius of gyration (< 0.5 m) leaves little margin
    // for the pilot. Account for the actual assembly, even if a small
    // deck accessory is attached in place of stabilising outriggers.
    // Slow *before* the gate and ease off when roll is still developing.
    if (hull.inertia.z < .50 * .50 * hull.mass()) {
        double lean = std::abs(hull.bank + .28 * jet.roll);
        double reserve = 1. - smooth((lean - .16) / .52);
        speed = std::min(speed, (turn ? 3.42 : 5.15) * (.55 + .45 * reserve));
    }
    speed *= saturate((std::cos(err) - .29) * 1.47);
    double steer = wrap(err - std::clamp(side / std::max(2., u) * .59, -.32, .32));
    input.strafe = std::clamp(steer * 1.66 - jet.turn * 1.06, -1., 1.);
    if (speed < u - .65 || (speed < .3 && u > .7))
        input.brake = std::clamp((u - speed) * .55, .24, 1.);
    else
        input.move = std::clamp(.155 * speed + .32 * (speed - u), 0., 1.);
    state = speed < 4.8 ? Brake : Cruise;
}
Control ScoutPilot::update(const Game& g, Control manual, double dt) {
    if (carrier == Mode::Car && engaged()) {
        if (!current(g) || RoadPilot::takeover(manual)) {
            release();
            return manual;
        }
        if (state == Plotting) {
            surveyTrail(g);
            Control hold;
            hold.brake = 1.;
            hold.lowRange = true;
            return hold;
        }
        survey -= dt;
        clock -= dt;
        age += dt;
        if (clock <= 0.) {
            distance = flat(g.car.pos, target);
            input = {};
            trail(g, survey <= 0.);
            if (survey <= 0.)
                survey += .125;
            clock += 1. / 30.;
        }
        input.tilt = manual.tilt;
        if (moving() && speed > 1. && std::abs(g.velocity) < .22 && age > gearTime + .6)
            waiting += dt;
        else
            waiting = 0.;
        if (waiting > 3.6) {
            state = Obstacle;
            input = {};
            input.brake = 1.;
        }
        return input;
    }
    bool airframe = carrier == Mode::Drone;
    if (!current(g) || (airframe && (g.quad.mode != Quad::Height || g.quad.stopped)) ||
        (!airframe && !g.helmPod()) || RoadPilot::takeover(manual) || std::abs(manual.lift) > .022 ||
        (airframe && (std::abs(manual.roll) > .022 || manual.collective >= 0.))) {
        release();
        return manual;
    }
    survey -= dt;
    clock -= dt;
    age += dt;
    if (clock <= 0.) {
        distance = flat(g.active().pos, target);
        input = {};
        if (airframe && subject) {
            if (moving())
                pursuit(g, survey <= 0.);
        } else if (airframe)
            air(g, survey <= 0.);
        else
            boat(g, survey <= 0.);
        if (survey <= 0.)
            survey += .125;
        clock += .05;
    }
    input.tilt = manual.tilt;
    if (tracking())
        input.subject = target + travel * (.05 - clock) - g.drone.pos;
    double v = airframe ? length(g.quad.velocity) : std::hypot(g.swim.v.x, g.swim.v.z);
    waiting = state != Hold && state != Yield &&
                      ((!airframe && std::abs(input.strafe) < .23) || speed > .72 || state == Climb) && v < .25
                  ? waiting + dt
                  : 0.;
    if (waiting > 4.5)
        state = Obstacle;
    if (!moving() && state != Hold) {
        input = {};
        if (!airframe)
            input.brake = 1.;
    }
    return input;
}
} // namespace tide
