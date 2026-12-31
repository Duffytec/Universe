#include "World.h"
#include "Landscape.h"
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
bool delivery(const Game& g, V centre, double heading, V size, Pilot& spot) {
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
