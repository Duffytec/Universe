#include "World.h"
#include "Landscape.h"
#include "MapMove.h"
#include "Roads.h"
#include "RangeDeck.h"
#include "Wharf.h"
namespace tide {

static_assert(Game::coachCount == MotorSkin::Inspection);
int MotorSkin::body() const {
    if (replacement >= 0)
        return replacement;
    if (key.source == MotorSource::Cycle)
        return Bike;
    if (key.source == MotorSource::Terminal)
        return Shuttle;
    if (key.source == MotorSource::Salvage)
        switch (key.id) {
        case 2:
            return Inspection;
        case 7:
            return Plant;
        case 11:
            return Flatbed;
        default:
            break;
        }
    return model;
}
int MotorSkin::donor() const {
    if (replacement < 0 && key.source == MotorSource::Salvage && key.id < nodes.size())
        return int(key.id);
    switch (body()) {
    case Inspection:
        return 2;
    case Plant:
        return 7;
    case Flatbed:
        return 11;
    default:
        return -1;
    }
}
MotorSkin MotorSkin::factory() const {
    auto out = *this;
    if (out.native >= 0)
        out.model = out.native;
    out.native = out.replacement = -1;
    return out;
}
MotorSkin MotorSkin::fitted(int type, V colour) const {
    if (type < 0 || type >= Count)
        return *this;
    auto out = factory();
    out.native = int8_t(out.model);
    out.replacement = int8_t(type);
    constexpr int service[] = {1, 4, 5, 6, 8};
    out.model = type < Inspection ? type : service[type - Inspection];
    out.finish = colour;
    if (out.finish == V{} && type == Inspection)
        out.finish = {.142, .307, .48};
    if (out.finish == V{} && type == Shuttle)
        out.finish = {.73, .902, .81};
    return out;
}

namespace {
// Run on a deliberate vehicle change only. Test the whole longitudinal
// envelope of the new body, including the overhang of a twelve-metre bus.
bool fits(const Game& g, V p, double yaw, V size, bool grounded) {
    V f = forward(yaw), r = right(yaw);
    const auto half = size.z * .5;
    const bool bike = size.z < 2.;
    const int n = bike ? 1 : std::max(1, int(std::ceil(size.z / 1.85)));
    const double z = std::max(half - (bike ? .32 : 1.06), 0.);
    for (int i = 0; i <= n; ++i) {
        V q = p + f * (z * (2. * i / n - 1.));
        double h = g.floorAt(q);
        if (grounded && (h < g.waterAt(q) - .11 || std::abs(h - p.y) > .41 + size.z * .145))
            return false;
        if (grounded)
            q.y = h + .016;
        if (!g.clearSurface(q, q, Mode::Car))
            return false;
        if (grounded && !bike) {
            for (int hand : {-1, 1}) {
                V tyre = q + r * (size.x * .415 * hand);
                if (std::abs(g.floorAt(tyre) - h) > .42)
                    return false;
            }
        }
    }
    for (int i = 0; i < g.traffic.total(); ++i) {
        if (!g.traffic.available(i))
            continue;
        V gap = g.traffic.pose(i).pos - p;
        if (gap.GetSquaredLength() > 140. || std::abs(gap.y) > 2.9)
            continue;
        double dz = std::max(std::abs(gap.Dot(f)) - z, 0.);
        if (std::hypot(dz, gap.Dot(r)) < size.x * .5 + 1.97)
            return false;
    }
    for (const auto& piece : g.work.pieces) {
        if (piece.site != g.site() || piece.onboard())
            continue;
        V gap = piece.p - p;
        double w = length(piece.size) * .5;
        if (std::abs(gap.y) < w + size.y && std::abs(gap.Dot(f)) < w + half &&
            std::abs(gap.Dot(r)) < w + size.x * .5)
            return false;
    }
    return true;
}

// Project a pickup onto a real street. All searches are bounded and run
// only on a change of seat. Do not keep routes or car proxies per block.
constexpr double deliveryRadius = 42.;
struct Drop {
    Pilot seat;
    double score;
};

// Test the rear gap as well as the present location. A vehicle materialising
// in the swept corridor of a fast follower would be struck before it can move.
bool gapFree(const Traffic& t, Pilot seat, V size) {
    V f = forward(seat.yaw), r = right(seat.yaw);
    for (int i = 0; i < t.total(); ++i) {
        if (!t.available(i))
            continue;
        auto car = t.pose(i);
        V d = car.pos - seat.pos;
        if (std::abs(d.y) > 3. || d.GetSquaredLength() > 2304.)
            continue;
        V v = forward(car.yaw) * t.speed(i);
        double z = d.Dot(f), x = d.Dot(r);
        if (std::abs(x) < 2.43 && z > 0. && z < size.z * .5 + 6.4)
            return false;
        for (double dt : {.35, .7, 1.05, 1.4})
            if (std::abs(z + v.Dot(f) * dt) < size.z * .5 + 3.15 &&
                std::abs(x + v.Dot(r) * dt) < size.x * .5 + 1.17)
                return false;
    }
    return true;
}
// Centre the lane between the crane rail footings and the bus stand.
// A 2.68 m coach still has a little over 0.20 m on either side.
constexpr double apron = .5 * (Berth::railZ + 15.24 + 1.16 + Berth::coachZ - 1.34);
double curb(double width) {
    return width > 6. ? Avenue::offset(0) : std::clamp(width * .47, 1.31, 2.46);
}
// Work in the lane's tangent frame, never the world axes. A short probe
// across a junction may return the crossing street; ignore that normal.
bool streetAxis(V p, V& direction, V& centre, double& width) {
    auto road = roadSample(p);
    V normal{road.dx, 0., road.dz};
    double r = length(normal);
    if (!road.paved(.56) || r < .05)
        return false;
    centre = p - normal;
    direction = {normal.z / r, 0., -normal.x / r};
    width = road.width;
    return true;
}
bool streetDelivery(const Game& g, V centre, double heading, V size, Pilot& out) {
    if (g.site())
        return false;
    std::vector<Drop> choices;
    choices.reserve(184);
    const V face = forward(heading);
    auto offer = [&](V p, V f, double penalty) {
        const double distance = flat(centre, p);
        if (distance > deliveryRadius)
            return;
        double score = distance + (1. - face.Dot(f)) * 5.2 + penalty;
        choices.push_back({{p, azimuth(f)}, score});
    };
    // A sea launch deck has only one dry crossing. Keep the assigned
    // vehicle on the service bridge and clear of the rocket and the ramp.
    if (int k = RangeDeck::near(centre)) {
        V deck = spaceport(k).deck;
        double x = std::clamp(centre.x - deck.x, -5., 34.);
        offer(deck + V{x, 0., RangeDeck::bridgeZ}, {x < 14. ? 1. : -1., 0., 0.}, -5.);
    }
    if (auto* port = nearbyBerth(centre)) {
        V pos = port->local(centre);
        for (double dx : {0., -6., 6., -14., 14.}) {
            double x = std::clamp(pos.x + dx, -91., 91.);
            for (double z : {apron, 72.})
                for (int side : {1, -1})
                    if (side * x < 31.)
                        offer(port->point(x, z), port->u * double(side), 0.);
        }
    }
    if (flat(centre, initial) < 201.) {
        auto lane = harbourLane(centre);
        auto cue = lane.cue(centre, face);
        if (cue.off <= deliveryRadius)
            for (int k = -20; k <= 20; ++k) {
                auto s = cue.progress + k * 2.;
                V f = unit(lane.sample(s + .41) - lane.sample(s - .41));
                offer(lane.sample(s), f, -10.);
            }
    }
    // The district traffic turns at 4.43 m. A long coach requires nearly
    // 10 m at full lock. Use the through street for these vehicles.
    // Pick the nearest straight part of each local traffic circuit. Its
    // analytic path needs no road graph, vehicle or scene allocation.
    for (int i = 0; !g.roadSkin().bus() && i < g.traffic.used; ++i) {
        const auto& line = g.traffic.routes[i];
        auto d = centre - line.p;
        if (std::abs(d.Dot(line.u) - line.x * .5) > line.x * .5 + 55. ||
            std::abs(d.Dot(line.v) + line.z * .5) > line.z * .5 + 55.)
            continue;
        const int count = int(std::ceil(line.lap() / 2.55));
        for (int k = 0; k < count; ++k) {
            double s = line.lap() * k / count;
            auto p = line.plan(s);
            if (flat(p.pos, centre) > deliveryRadius || line.nextTurn(s) < 13. || line.nextTurn(s - 8.) < 8.)
                continue;
            offer(p.pos, forward(p.yaw), -6.);
        }
    }
    // Unserved side streets. A high viewpoint supplies only x/z and a
    // bearing; fetch heights for finalists, not for all ray samples.
    struct Axis {
        V p, f;
    };
    std::vector<Axis> axes;
    for (int i = 0; i < 12; ++i) {
        V d = forward(heading + pi * i / 6.);
        for (double t = i ? 2.5 : 0.; t <= deliveryRadius; t += 2.5) {
            V f, p;
            double width;
            if (!streetAxis(centre + d * t, f, p, width))
                continue;
            p += f * (centre - p).Dot(f);
            if (std::any_of(axes.begin(), axes.end(),
                            [&](const Axis& a) { return flat(p, a.p) < 1.8 && std::abs(f.Dot(a.f)) > .965; }))
                break;
            axes.push_back({p, f});
            for (int hand : {1, -1}) {
                V along = f * double(hand), r{-along.z, 0., along.x};
                V lane = p + r * curb(width);
                for (double step : {0., -6., 6., -13., 13., -21., 21., -32., 32.}) {
                    auto q = lane + along * step;
                    auto bed = roadSample(q);
                    if (!bed.paved(.03) || bed.junction < 7. || !roadSample(q + along * 13.).paved(.55))
                        continue;
                    offer(q, along, roadSample(q + along * 57.).paved(.54) ? 0. : 16.);
                }
            }
            break;
        }
    }
    std::sort(choices.begin(), choices.end(), [](const Drop& a, const Drop& b) { return a.score < b.score; });
    int tested = 0;
    for (auto& pick : choices) {
        auto& car = pick.seat;
        car.pos.y = g.floorAt(car.pos);
        if (!gapFree(g.traffic, car, size))
            continue;
        if (++tested > 48)
            break;
        if (!fits(g, car.pos, car.yaw, size, true))
            continue;
        V f = forward(car.yaw);
        bool ok = true;
        auto last = car.pos;
        for (double a = size.z * .5; a <= size.z * .5 + 10.; a += 1.55) {
            V probe = car.pos + f * a;
            probe.y = g.floorAt(probe);
            if (std::abs(probe.y - last.y) > .32 * flat(probe, last) + .11 || probe.y < g.waterAt(probe) - .1 ||
                !g.clearSurface(probe, last, Mode::Car)) {
                ok = false;
                break;
            }
            last = probe;
        }
        if (ok) {
            out = car;
            return true;
        }
    }
    return false;
}

bool delivery(const Game& g, V centre, double heading, V size, Pilot& spot) {
    if (streetDelivery(g, centre, heading, size, spot))
        return true;
    // An aircraft can be surveying open sea, roofs or a steep slope.
    // Try the pilot's actual launch street before any rough terrain.
    if (g.mode == Mode::Drone && flat(g.body.pos, centre) > 6. && flat(g.body.pos, centre) < 530. &&
        streetDelivery(g, g.body.pos, g.body.yaw, size, spot))
        return true;
    // Limit the search even on a steep cliff or over open water. Keep the
    // pilot's chosen bearing unless a perpendicular street fits better.
    constexpr double angles[] = {0., pi * .5};
    for (double radius : {0., 3., 6., 10., 16., 24., 32.}) {
        int n = radius == 0. ? 1 : radius < 10. ? 8 : 16;
        for (int i = 0; i < n; ++i) {
            V p = centre + forward(heading + 2. * pi * i / n) * radius;
            p.y = g.floorAt(p);
            if (p.y < g.waterAt(p) - .11)
                continue;
            // The rear-driven cycle can lack the friction to start nose
            // uphill in powder. Use a local contour for its first metres.
            if (size.z < 2. && (g.alpine || g.powder(p))) {
                auto rise = [&](V axis) {
                    return (g.floorAt(p + axis * .56) - g.floorAt(p - axis * .56)) / 1.12;
                };
                if (rise(forward(heading)) > .086) {
                    V tangent{rise({0., 0., 1.}), 0., -rise({1., 0., 0.})};
                    if (tangent.Dot(forward(heading)) < 0.)
                        tangent = -tangent;
                    if (length(tangent) > .012 && fits(g, p, azimuth(tangent), size, true)) {
                        spot = {p, azimuth(tangent)};
                        return true;
                    }
                }
            }
            for (double a : angles) {
                double face = wrap(heading + a);
                if (fits(g, p, face, size, true)) {
                    spot = {p, face};
                    return true;
                }
            }
        }
    }
    return false;
}
} // namespace

const char* MapMove::place(Game& g, Geo destination, bool fly) {
    if (!allowed(g) || (!fly && (!g.roadSeat() || g.work.stripped)) ||
        !std::isfinite(destination.lon + destination.lat) || std::abs(destination.lat) > pi * .5)
        return "此处无法转运";
    V cursor = groundPoint(destination);
    if (!std::isfinite(cursor.x + cursor.z))
        return "请在地球表面选点";
    g.recallCamera();
    g.kit.close();
    g.panSurface = g.tiltSurface = 0.;
    if (fly) {
        // Move the flying camera, not the operator or the previous car.
        // A high support probe includes roof tops and bridge decks.
        bool launched = g.mode == Mode::Drone;
        const double above =
            launched ? std::clamp(g.drone.pos.y - std::max(g.floorAt(g.drone.pos), g.waterAt(g.drone.pos)), 12.,
                                  320.)
                     : 43.;
        double pitch = launched ? std::clamp(g.drone.pitch, -1.49, -.08) : -.51;
        if (!launched)
            g.switchSeat(false, false, nullptr);
        cursor.y = 18000.;
        cursor.y = std::max(g.floorAt(cursor), g.waterAt(cursor)) + above;
        bool clear = false;
        for (int i = 0; i < 12; ++i, cursor.y += 12.) {
            if (g.clearSurface(cursor, cursor, Mode::Drone)) {
                clear = true;
                break;
            }
        }
        if (!clear)
            return "上空有障碍，请移动准星";
        g.drone = {cursor, gridNorth(cursor), pitch};
        auto& drone = g.quad;
        int tilt = drone.uptilt;
        bool fpv = launched && drone.fpv;
        drone.start(g.drone);
        drone.uptilt = tilt;
        drone.fpv = fpv;
        g.droneCharge = 100.;
        g.traffic.neighbourhood(0., g.earth, cursor, g.body.pos, g.car.pos, g.streetSpeed, g.car.yaw, {});
        g.say("已到选点上空    定高    J 自动飞行");
        return nullptr;
    }
    // Populate traffic around the target before testing the lane. Include
    // parked cars and the swept positions of oncoming vehicles. Preserve
    // the driver's specific body, paint, damage and withdrawn traffic ID.
    cursor.y = surfaceHeight(0, cursor.x, cursor.z);
    g.traffic.neighbourhood(0., g.earth, cursor, cursor, cursor, {}, g.car.yaw, {});
    Pilot seat;
    const auto size = g.roadSkin().size();
    if (!delivery(g, cursor, gridNorth(cursor), size, seat) || !gapFree(g.traffic, seat, size) ||
        flat(seat.pos, cursor) > deliveryRadius + .01)
        return "无安全落车点    V 前往上空";
    g.car = seat;
    g.body = g.car;
    g.traffic.fleet.aboard = true;
    g.streetSpeed = {};
    g.velocity = g.vertical = g.steering = g.wheelAngle = g.wheelSpin = g.turnRate = g.lateralG = g.longG = 0.;
    g.roadPitch = g.roadBank = 0.;
    bool assist = g.motion.assist;
    g.motion = {};
    g.motion.assist = assist;
    g.swim = {};
    g.ski = {};
    g.water = {};
    g.ripples.stop();
    g.charge = 100.;
    g.say(roadSample(seat.pos).paved() ? "已到选点附近    W 起步    J 自动驾驶"
                                       : "已到选点附近    W 起步    J 地形巡航");
    return nullptr;
}

RoadPlan garageCruise(const Game& g) {
    if (!g.roadSeat() || g.site() || g.roadSkin().replacement < 0)
        return {};
    V p = g.car.pos, f = forward(g.car.yaw);
    auto aligned = [&](const RoadPlan& lane) {
        if (!lane.active())
            return false;
        auto c = lane.cue(p, f);
        return c.off < 1.7 &&
               unit(lane.sample(c.progress + 1.44) - lane.sample(c.progress - 1.44)).Dot(f) > .86;
    };
    if (int k = RangeDeck::near(p)) {
        V deck = spaceport(k).deck;
        auto q = p - deck;
        if (q.x >= -8. && q.x <= 37. && std::abs(q.z - RangeDeck::bridgeZ) < .79 && std::abs(f.x) > .97) {
            V west = deck + V{-6., 0., RangeDeck::bridgeZ}, east = deck + V{36., 0., RangeDeck::bridgeZ};
            return localRoad(f.x > 0. ? std::vector<V>{west, east} : std::vector<V>{east, west}, false);
        }
    }
    if (auto* b = nearbyBerth(p)) {
        auto q = b->local(p);
        for (double z : {apron, 72.})
            if (std::abs(q.z - z) < 1.9 && std::abs(f.Dot(b->u)) > .94 && std::abs(q.x) <= 97.) {
                double side = f.Dot(b->u) > 0. ? 1. : -1.;
                if (side * q.x < 72.)
                    return localRoad({b->point(-96. * side, z), b->point(96. * side, z)}, false);
            }
    }
    if (flat(p, initial) < 201.) {
        auto lane = harbourLane(p);
        if (aligned(lane))
            return lane;
    }
    for (int i = 0; !g.roadSkin().bus() && i < g.traffic.used; ++i) {
        auto& line = g.traffic.routes[i];
        auto d = p - line.p;
        if (std::abs(d.Dot(line.u) - line.x * .5) > line.x * .5 + 16. ||
            std::abs(d.Dot(line.v) + line.z * .5) > line.z * .5 + 16.)
            continue;
        int count = int(std::ceil(line.lap() / 4.));
        for (int k = 0; k < count; ++k) {
            auto a = line.plan(line.lap() * k / count);
            if (flat(a.pos, p) > 2.75 || forward(a.yaw).Dot(f) < .75)
                continue;
            for (int j = line.first; j < line.first + line.active; ++j) {
                if (!g.traffic.available(j))
                    continue;
                auto lane = convoyRoute(g.traffic, g.traffic.key(j));
                if (aligned(lane))
                    return lane;
                break;
            }
            break;
        }
    }
    // Reconstruct a local strip from the same signed offsets as the
    // asphalt, including bends. Stop before diverging into a new street.
    V axis, c;
    double w;
    if (!streetAxis(p, axis, c, w) || std::abs(axis.Dot(f)) < .83)
        return {};
    if (axis.Dot(f) < 0.)
        axis = -axis;
    V o = c + V{-axis.z, 0., axis.x} * curb(w);
    if (flat(p, o) > 2.6)
        return {};
    std::vector<V> path{o - axis * 6., o};
    path.reserve(122);
    for (int k = 0; k < 120; ++k) {
        V next = o + axis * 3., look, centre;
        if (!roadSample(next).paved(.59))
            break;
        double span;
        if (streetAxis(next, look, centre, span) && std::abs(look.Dot(axis)) > .94) {
            if (look.Dot(axis) < 0.)
                look = -look;
            V snap = centre + V{-look.z, 0., look.x} * curb(span);
            if (flat(next, snap) < .88) {
                next = snap;
                axis = look;
            }
        }
        path.push_back(next);
        o = next;
    }
    return path.size() >= 20 ? localRoad(std::move(path), false) : RoadPlan{};
}

const char* Game::chooseRide(int type, V colour) {
    if (!freeDrive)
        return "暂停时按 G 开启自由驾驶";
    if (!canBrowseGarage() || type < 0 || type >= garageCount ||
        !(colour.x >= 0. && colour.y >= 0. && colour.z >= 0. && length(colour) <= 2.))
        return "当前无法换车";
    if (type >= MotorSkin::Count) {
        auto next = Quad::Platform(type - MotorSkin::Count);
        if (mode == Mode::Drone) {
            if (next != quad.type) {
                changeQuad((int(quad.type) + 1) % Quad::Count == next ? 1 : -1);
                if (next != quad.type)
                    return "换机空间不足    请拉开距离";
            }
        } else {
            // First perform the dismount on a temporary state so a low
            // ceiling cannot strand the driver in the street.
            auto ready = std::make_unique<Game>(*this);
            if (ready->ski.on)
                ready->ski = {};
            ready->quad.type = next;
            ready->command(Command::Drone);
            if (ready->mode != Mode::Drone)
                return "暂时无法起飞";
            V launch = ready->drone.pos;
            if (!ready->clearSurface(launch, launch, Mode::Drone) || launch.y < ready->waterAt(launch) + .32)
                return "空间不足    请移至开阔处";
            *this = std::move(*ready);
        }
        droneCharge = 100.;
        say(quad.spec().name);
        return nullptr;
    }
    if (work.stripped)
        return "上辆车已拆解    先用 F 接管街上的车";
    auto& fleet = traffic.fleet;
    auto original = roadSkin();
    auto custom = original.fitted(type, colour);
    bool live = roadSeat();
    Pilot next = car;
    auto oldSize = original.size(), size = custom.size();
    // The clearing test uses the candidate's tyre width. No simulation
    // step runs until either the new position commits or both fields revert.
    fleet.current = custom;
    bool moving = live && (std::abs(velocity) > .3 || std::abs(motion.lateral) > .3 || std::abs(vertical) > .3);
    bool room =
        live && ((size.x <= oldSize.x && size.z <= oldSize.z) || fits(*this, car.pos, car.yaw, size, !moving));
    if (!room && (moving ||
                  !delivery(*this, live ? car.pos : active().pos, live ? car.yaw : active().yaw, size, next))) {
        fleet.current = original;
        return moving ? "车身空间不足    请驶离障碍" : "附近没有容纳该车的空地";
    }
    if (original.key.source != MotorSource::Personal && coach != custom.model)
        std::swap(panels[coach], panels[custom.model]);
    coach = custom.model;
    if (!live || !room) {
        ski = {};
        panSurface = tiltSurface = 0.;
        mode = Mode::Car;
        car = next;
        streetSpeed = {};
        velocity = steering = wheelAngle = turnRate = lateralG = longG = roadPitch = roadBank = 0.;
        wheelSpin = 0.;
        bool assist = motion.assist;
        motion = {};
        motion.assist = assist;
        thirdPerson = true;
        distanceFactor = 1.;
    } else if (original.body() != custom.body()) {
        // The driver retains momentum and steering. Re-seed wheel speed
        // from the road rather than inheriting another axle's slip.
        motion.initialized = false;
        motion.crank = motion.drive = motion.accel = motion.jerk = 0.;
        motion.heave = motion.heaveRate = motion.roll = motion.rollRate = 0.;
        motion.pitch = motion.pitchRate = 0.;
    }
    if (!alpine) {
        fleet.aboard = true;
        body = car;
        swim = {};
        vertical = 0.;
    }
    charge = 100.;
    say(coachName());
    return nullptr;
}
} // namespace tide
