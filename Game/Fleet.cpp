#include "World.h"
#include "Landscape.h"
#include "Intercity.h"
#include "Wharf.h"
#include <cstdio>
#include <istream>
#include <ostream>

namespace tide {
V coachPaint(int index) {
    static const V finishes[] = {{.98, .382, .106},  {.906, .976, .991}, {.16, .54, .78},
                                 {.321, .687, .58},  {.96, .774, .422},  {.704, .773, .828},
                                 {.288, .592, .674}, {.814, .167, .14},  {.964, .782, .493}};
    static_assert(std::size(finishes) == Game::coachCount);
    return finishes[index];
}
V MotorSkin::paint() const {
    return finish == V{} ? coachPaint(model) : finish;
}
DriveSpec MotorSkin::drive() const {
    if (printed())
        return {520., 57., 101. * 10.5 * .951, .8};
    static constexpr DriveSpec tuning[] = {
        {1550., 193., 3964., .431}, {1480., 163., 3650., .39},  {1690., 245., 4470., .49},
        {1820., 196., 4300., .613}, {2030., 224., 4820., .818}, {2490., 190., 5360., .951},
        {2690., 214., 5890., 1.04}, {1390., 230., 3910., .464}, {1080., 126., 2680., .398}};
    static_assert(std::size(tuning) == Game::coachCount);
    if (bicycle()) // 29 kg electric cycle plus a suited 85 kg rider
        return {114., 1.44, 132., .335};
    if (bus())
        return {11920., 398., 22920., 3.56};
    if (plant())
        return {7160., 220., 14900., 3.7};
    return tuning[model];
}
V MotorSkin::size() const {
    if (printed())
        return {2.15, 1.62, 3.34};
    if (survey())
        return {2.125, 1.997, 4.505};
    if (bicycle())
        return {.625, 1.148, 1.871};
    if (bus())
        return {2.68, 3.11, 12.48};
    if (int id = donor(); id >= 0)
        return nodes[id].size;
    return {2.05, model == 5 || model == 6 ? 2.1 : model == 0 ? 1.26 : 1.54, 4.63};
}
const char* MotorSkin::name() const {
    if (printed())
        return "六轮勘探车";
    if (bicycle())
        return "电助力单车";
    if (bus())
        return "港区接驳巴士";
    if (replacement == Inspection)
        return "巡检车";
    if (replacement == Plant)
        return "工程车";
    if (replacement == Flatbed)
        return "平板运输车";
    if (int id = donor(); id >= 0)
        return nodes[id].name;
    static const char* const names[]{"Concept GT", "Prius",  "E24",   "Estate 79", "Scout 90",
                                     "Cargo 75",   "Bus 75", "GT 72", "City 84"};
    static_assert(std::size(names) == Game::coachCount);
    return names[model];
}
bool motorDonor(int id) {
    return id == 2 || (id >= 7 && id <= 11);
}
StreetMotor salvageMotor(int id) {
    if (!motorDonor(id))
        return {};
    const auto& n = nodes[id];
    const int model = id == 2 ? 1 : id == 7 ? 4 : id == 8 ? 2 : id == 9 ? 3 : id == 10 ? 6 : 5;
    return {{{MotorSource::Salvage, uint64_t(id)}, model, {.72, .776, .85}}, n.pos + V(0., n.base, 0.), n.yaw};
}
StreetMotor bayMotor(V pos, double yaw, V up, int model) {
    static const V bodies[] = {{.254, .305, .351}, {.813, .835, .853}, {.623, .634, .646},
                               {.204, .256, .285}, {.427, .163, .117}, {.731, .709, .629},
                               {.258, .297, .326}, {.176, .261, .359}, {.377, .229, .198}};
    return {{MotorID::stationary(pos), model, bodies[model]}, pos, wrap(yaw), up};
}
StreetMotor cycleMotor(V pos, double yaw) {
    return {{MotorID::bicycle(pos), 8, V(1.)}, pos, wrap(yaw)};
}
StreetMotor busMotor(const Berth& b) {
    V pos = b.point(b.coach(), b.coachZ, .018);
    return {{MotorID::stationary(pos, true), 6, (b.port & 2) ? V(.837, .912, .933) : V(.743, .906, .796)},
            pos,
            wrap(b.yaw + pi * .5)};
}
MotorID Traffic::key(int i) const {
    if (i < count)
        return {MotorSource::Harbour, uint64_t(i)};
    if (i >= localEnd())
        return {MotorSource::Service, motors[i - localEnd()].token};
    auto& lane = routes[circuit(i)];
    return {MotorSource::Street, (uint64_t(settlement) << 32) | uint32_t(lane.circuit * 17u + ordinal(i))};
}
StreetMotor Traffic::vehicle(int i) const {
    Pilot p = pose(i);
    StreetMotor a;
    a.pos = p.pos;
    a.yaw = wrap(p.yaw);
    a.up = right(p.yaw).Cross(forward(p.yaw, p.pitch));
    a.skin.key = key(i);
    if (i < count) {
        static const V paint[] = {V(.863, .925, .975), V(.313, .649, .714), V(.721, .785, .81),
                                  V(1., .765, .357), V(.642, .829, .978)};
        constexpr int road[] = {1, 2, 6, 5, 7, 3, 6, 5, 4, 8, 6, 5, 2, 1, 6, 5, 3, 8, 6, 5, 1, 4, 6, 5};
        static_assert(std::size(road) == count);
        a.skin.model = road[i];
        a.skin.finish = paint[(i / 3 + i * 2) % 5];
    } else {
        constexpr int model[] = {1, 6, 5, 2, 3, 8, 6, 1, 7, 5, 4, 6};
        uint32_t hue = identity(i) * 0x85ebca6bu;
        if (i < localEnd())
            hue ^= settlement;
        hue = (hue ^ (hue >> 16)) * 0x7feb352du;
        a.skin.model = model[(hue >> 11) % std::size(model)];
        a.skin.finish = coachPaint((hue >> 4) % Game::coachCount) * (.746 + .254 * (hue & 15) / 15.);
    }
    return a;
}
const Bodywork* Fleet::damage(MotorID key) const {
    for (const auto& a : marks)
        if (a.key == key)
            return &a.panels;
    return nullptr;
}
void Fleet::strike(MotorID key, double speed, double across, double along, double x, double z) {
    if (speed <= 3.25 || !key.traffic())
        return;
    for (auto& a : marks)
        if (a.key == key) {
            a.panels.strike(speed, across, along, x, z);
            return;
        }
    Strike fresh{key, {}};
    if (!fresh.panels.strike(speed, across, along, x, z))
        return;
    if (marks.size() >= history)
        marks.erase(marks.begin());
    marks.push_back(fresh);
}
bool Fleet::has(MotorID key) const {
    if (current.key == key)
        return true;
    for (const auto& a : rest)
        if (a.car.skin.key == key)
            return true;
    return false;
}
bool Fleet::blocks(V p, double margin) const {
    for (const auto& a : rest) {
        auto d = p - a.car.pos;
        if (std::abs(d.x) > 9. + margin || std::abs(d.z) > 9. + margin || d.y < -.58)
            continue;
        auto box = a.car.skin.size();
        if (d.y < box.y && std::abs(d.Dot(right(a.car.yaw))) < .5 * box.x + margin &&
            std::abs(d.Dot(forward(a.car.yaw))) < .5 * box.z + margin)
            return true;
    }
    return false;
}
void Traffic::excludeClaimed() {
    if (fleet.rest.empty() && fleet.current.key.source == MotorSource::Personal)
        return;
    // A claimed closed-loop slot remains empty until its route streams
    // out. There is no invisible car to stop behind or to collide with.
    for (int i = 0; i < localEnd(); ++i)
        if (fleet.has(key(i))) {
            if (i < count)
                withdrawn |= 1u << i;
            else
                routes[circuit(i)].withdrawn |= 1u << ordinal(i);
        }
    for (int j = 0; j < cruising;) {
        if (!fleet.has(key(localEnd() + j))) {
            ++j;
            continue;
        }
        if (j != cruising - 1)
            motors[j] = std::move(motors[cruising - 1]);
        motors[--cruising] = {};
    }
}
int Traffic::leader(int i) const {
    int first = i < count ? 0 : routes[circuit(i)].first;
    int n = i < count ? count : routes[circuit(i)].active;
    for (int j = 1; j < n; ++j) {
        int index = first + (i - first + j) % n;
        if (available(index))
            return index;
    }
    return i;
}
bool Game::canTransfer() const {
    return phase == Phase::Ground && !onRock() && (!site() || alpine || !work.pieces.empty()) &&
           (mode == Mode::Foot || mode == Mode::Drone || mode == Mode::Car) && !factory;
}
// Both direct handoff and the depth-resolved picker use the same roster.
// Keep the hot reticle path allocation-free. Resolve velocity only for
// the accepted target, or once for a paused picker session.
template <class Offer>
static void eachStreetTarget(const Game& g, const std::vector<StreetMotor>& bays, V eye, Offer offer) {
    for (const auto& p : g.work.pieces) {
        if (p.id == g.work.pilot || p.site != g.site() || !p.rover() || p.order.socket != Loose ||
            (p.p - eye).GetSquaredLength() > 228. * 228.)
            continue;
        V f = forward(p.yaw, p.pitch), r = right(p.yaw);
        V up = unit((r * cos(p.bank) + r.Cross(f) * sin(p.bank)).Cross(f));
        StreetMotor machine;
        machine.skin.key = {MotorSource::Printed, uint64_t(p.id)};
        machine.pos = p.p - up * (p.size.y * .5);
        machine.up = up;
        machine.yaw = p.yaw;
        offer(machine);
    }
    if (g.site()) {
        // The alpine valley has one shared garage position. No city
        // traffic, bays or salvage from the coast exist in this frame.
        if (g.alpine && (g.mode != Mode::Car || g.work.pilot) && !g.work.stripped) {
            const auto& p = g.work.pilot ? g.roadCar : g.car;
            offer({g.roadSkin(), p.pos, p.yaw});
        }
        return;
    }
    const auto& traffic = g.traffic;
    const auto& fleet = traffic.fleet;
    for (int i = flat(eye, initial) < 607. ? 0 : Traffic::count; i < traffic.total(); ++i) {
        if (!traffic.available(i))
            continue;
        auto a = traffic.vehicle(i);
        const auto range = i < Traffic::count ? 318. : 378.;
        if ((eye - a.pos).GetSquaredLength() < range * range)
            offer(a, i);
    }
    for (const auto& b : bays)
        if (!fleet.has(b.skin.key))
            offer(b);
    if (flat(eye, initial) < 600.)
        for (int id = 2; id <= 11; ++id)
            if (motorDonor(id) && !(g.taken & (1u << id)))
                offer(salvageMotor(id));
    for (const auto& parked : fleet.rest)
        if ((parked.car.pos - eye).GetSquaredLength() < 376. * 376.)
            offer(parked.car, -1, length(parked.coast));
    if ((g.mode != Mode::Car || g.work.pilot) && !g.work.stripped) {
        const auto& p = g.work.pilot ? g.roadCar : g.car;
        offer({g.roadSkin(), p.pos, p.yaw});
    }
}
std::vector<MotorTarget> Game::streetTargets(const std::vector<StreetMotor>& bays, V eye) const {
    std::vector<MotorTarget> all;
    if (canTransfer())
        eachStreetTarget(*this, bays, eye, [&](const StreetMotor& a, int lane = -1, double drift = 0.) {
            const double d = (a.centre() - eye).GetSquaredLength();
            if (d < 2500. * 2500.) {
                double speed = lane >= 0 ? traffic.speed(lane) : drift;
                if (a.skin.printed())
                    if (auto* p = work.find(int(a.skin.key.id)))
                        speed = std::hypot(p->v.x, p->v.z);
                all.push_back({a, std::sqrt(d), speed});
            }
        });
    return all;
}
MotorTarget Game::aimVehicle(const std::vector<StreetMotor>& bays, V eye, V ray, const V* sample) const {
    MotorTarget choice;
    if (!canTransfer())
        return choice;
    const auto origin = active().pos;
    double best = 1.e9;
    // The chase camera looks down at the player's own roof. Traffic ahead
    // is above the centre ray, even when the cars are perfectly aligned.
    // Use a narrow horizontal lane on screen, never a wider cone for depth
    // picks. Prefer an exact crosshair hit over a vehicle high in the frame.
    const bool boom = !sample && mode == Mode::Car && following() && ray.y > -.8;
    const V screenUp = boom ? unit(V{0., 1., 0.} - ray * ray.y) : V{};
    auto offer = [&](const StreetMotor& a, int lane = -1, double drift = 0.) {
        const V rel = a.centre() - eye;
        const double z = rel.Dot(ray), d2 = rel.Dot(rel);
        // A nearby door can be used without aiming down at the sill. At
        // distance require a precise sightline. Prefer the frontmost roof.
        if (d2 > 2500. * 2500.)
            return;
        if (sample) {
            // The return is already depth resolved. Require it on the
            // actual cabin or wheels, not a neighbouring road or lamppost.
            V local = *sample - a.pos;
            V f = unit(a.up.Cross(right(a.yaw))), side = unit(f.Cross(a.up));
            V size = a.skin.size();
            double h = local.Dot(a.up);
            if (h < .134 || h > size.y + .24 || std::abs(local.Dot(side)) > size.x * .5 + .103 ||
                std::abs(local.Dot(f)) > size.z * .5 + .204)
                return;
            double cost = local.GetSquaredLength();
            if (cost < best) {
                best = cost;
                choice = {a, std::sqrt(d2), lane >= 0 ? traffic.speed(lane) : drift};
            }
            return;
        }
        const bool near = mode == Mode::Foot && (a.pos - origin).GetSquaredLength() < 36.;
        const double width = a.skin.bicycle() ? .446 : a.skin.bus() ? 2.3 : 1.04;
        const double lateral2 = std::max(0., d2 - z * z);
        const double cone = width + std::clamp(.054 * z, 0., 6.75);
        double rank = (z < .32 ? 2. : lateral2 / (cone * cone)) + .0016 * z;
        if (!near && (z < .32 || lateral2 > cone * cone)) {
            if (!boom || z < .32 || z > 86.)
                return;
            const double rise = rel.Dot(screenUp);
            const double miss = std::max(0., lateral2 - rise * rise);
            if (rise < 0. || rise > z * .32 || miss > cone * cone)
                return;
            rank = 1.5 + miss / (cone * cone) + .012 * z + .6 * rise / z;
        }
        if (near)
            rank = std::min(rank, .65 + .017 * length(a.pos - origin));
        if (rank >= best)
            return;
        best = rank;
        choice = {a, std::sqrt(d2), lane >= 0 ? traffic.speed(lane) : drift};
    };
    eachStreetTarget(*this, bays, eye, offer);
    return choice;
}
bool Game::takeWheel(const MotorTarget& target) {
    if (!canTransfer() || !target)
        return false;
    auto& fleet = traffic.fleet;
    // A second transfer is atomic even when coming from a printed rover.
    const auto key = target.unit.skin.key;
    if (key.source == MotorSource::Printed) {
        // This short-lived pick refers to the workshop root. Never turn it
        // into a copy in Fleet, or a second materials claim in a save.
        if (!key.id || key.id > uint64_t(INT32_MAX) || work.pilot == int(key.id))
            return false;
        const Piece* p = work.find(int(key.id));
        if (!p || p->site != site() || !p->rover() || p->order.socket != Loose ||
            length(p->p - target.unit.pos) > 15. || flat(p->p, active().pos) > 2600.)
            return false;
        switchSeat(true, false, p);
        thirdPerson = true;
        distanceFactor = 1.;
        wheelSpin = 0.;
        return true;
    }
    if (site() && !(alpine && key == fleet.current.key && !work.stripped))
        return false;
    const auto& ev = work.pilot ? roadCar : car;
    const bool selected = key == fleet.current.key && !work.stripped;
    if (selected && mode == Mode::Car && !work.pilot)
        return false;
    StreetMotor next = target.unit;
    V coast{};
    Bodywork dent{};
    double spin = 0., angle = 0.;
    size_t where = fleet.rest.size();
    for (size_t i = 0; i < fleet.rest.size(); ++i)
        if (fleet.rest[i].car.skin.key == key) {
            where = i;
            break;
        }
    bool resumingService = where < fleet.rest.size() && fleet.rest[where].run.service != 0;
    if (selected) {
        next = {roadSkin(), ev.pos, ev.yaw};
        dent = panels[coach];
        coast = streetSpeed;
        spin = wheelSpin;
    } else if (where < fleet.rest.size()) {
        const auto& stored = fleet.rest[where];
        next = stored.car;
        coast = stored.coast;
        spin = stored.spin;
        angle = stored.run.steer;
        dent = stored.damage;
    } else if (key.traffic()) {
        int i = 0;
        for (; i < traffic.total(); ++i)
            if (traffic.available(i) && traffic.key(i) == key)
                break;
        if (i == traffic.total())
            return false;
        next = traffic.vehicle(i);
        coast = forward(next.yaw) * traffic.speed(i);
        spin = wrap(traffic.travel(i) / .344);
        angle = traffic.steer(i);
    } else if (key.source == MotorSource::Salvage) {
        if (key.id >= nodes.size() || !motorDonor(int(key.id)) || (taken & (1u << key.id)))
            return false;
        next = salvageMotor(int(key.id));
    } else if (key.source == MotorSource::Cycle) {
        if (key != MotorID::bicycle(next.pos))
            return false;
        next = cycleMotor(next.pos, next.yaw);
    } else if (!key.bay() || key != MotorID::stationary(next.pos, key.source == MotorSource::Terminal))
        return false;
    if (next.skin.model < 0 || next.skin.model >= coachCount || length(next.pos - target.unit.pos) > 15. ||
        length(next.pos - active().pos) > 2600.)
        return false;
    const bool printed = work.pilot != 0;
    if (work.pilot) {
        if (auto* p = work.find(work.pilot))
            p->v += forward(car.yaw) * velocity + right(car.yaw) * motion.lateral;
        work.pilot = 0;
        car = roadCar;
    }
    if (where < fleet.rest.size())
        fleet.rest.erase(fleet.rest.begin() + where);
    bool handedOver = false;
    if (!selected && !work.stripped) {
        if (fleet.rest.size() >= Fleet::limit) {
            // Recycle a remote, ordinary street vehicle first. Never drop
            // the player's original car, harbour convoy or finite salvage.
            size_t victim = 0;
            double farthest = -1.;
            for (size_t j = 0; j < fleet.rest.size(); ++j) {
                auto& a = fleet.rest[j].car;
                auto src = a.skin.key.source;
                if (src == MotorSource::Personal || src == MotorSource::Harbour || src == MotorSource::Salvage)
                    continue;
                double d = (a.pos - next.pos).GetSquaredLength();
                if (d > farthest) {
                    victim = j;
                    farthest = d;
                }
            }
            fleet.rest.erase(fleet.rest.begin() + victim);
        }
        V drift = streetSpeed;
        if (mode == Mode::Car && !printed)
            drift += forward(car.yaw) * velocity + right(car.yaw) * motion.lateral;
        fleet.rest.push_back({{roadSkin(), car.pos, car.yaw}, panels[coach], drift, wheelSpin});
        if (mode == Mode::Car && !printed && !motion.handbrake &&
            (key.source == MotorSource::Service || resumingService))
            handedOver = enterService(traffic, fleet.rest.back());
        panels[coach] = {};
    }
    if (key.traffic()) {
        auto it =
            std::find_if(fleet.marks.begin(), fleet.marks.end(), [&](const auto& a) { return a.key == key; });
        if (it != fleet.marks.end()) {
            dent = it->panels;
            fleet.marks.erase(it);
        }
    }
    if (key.source == MotorSource::Salvage)
        taken |= 1u << key.id;
    recallCamera();
    work.stripped = false;
    fleet.current = next.skin;
    fleet.aboard = true;
    traffic.excludeClaimed();
    coach = next.skin.model;
    panels[coach] = dent;
    car = {next.pos, wrap(next.yaw)};
    velocity = coast.Dot(forward(car.yaw));
    streetSpeed = {0., coast.y, 0.};
    bool assist = motion.assist;
    motion = {};
    motion.assist = assist;
    motion.lateral = coast.Dot(right(car.yaw));
    wheelSpin = spin;
    wheelAngle = std::clamp(angle, -.68, .68);
    steering = std::clamp(wheelAngle * (1. + .003 * velocity * velocity) / .6, -1., 1.);
    turnRate = velocity * tan(angle) / (2. * runningGear().halfBase);
    lateralG = longG = 0.;
    roadPitch = asin(std::clamp(-next.up.Dot(forward(car.yaw)), -.74, .74));
    roadBank = asin(std::clamp(-next.up.Dot(right(car.yaw)), -.74, .74));
    ski = {};
    body = car;
    vertical = 0.;
    swim = {};
    panSurface = tiltSurface = 0.;
    distanceFactor = 1.;
    thirdPerson = true;
    mode = Mode::Car;
    char text[164];
    std::snprintf(text, sizeof(text),
                  handedOver ? "%s    原车继续行驶    J 自动驾驶    C 下车" : "%s    J 自动驾驶    C 下车",
                  coachName());
    say(text);
    return true;
}
void Game::leaveVehicle() {
    auto& fleet = traffic.fleet;
    if (!fleet.aboard)
        return;
    const V f = forward(car.yaw), r = right(car.yaw);
    auto* piece = work.pilot ? work.find(work.pilot) : nullptr;
    V box = piece ? piece->size : roadSkin().size();
    if (piece && piece->first >= 0)
        box.x = box.z = 2. * piece->radius();
    auto stepOut = [&](V p) {
        p.y = floorAt(p);
        if (std::abs(p.y - car.pos.y) > 2. || !clearSurface(p, p, Mode::Foot))
            return false;
        for (int i = 0; !site() && i < traffic.total(); ++i)
            if (traffic.available(i) && (traffic.pose(i).pos - p).GetSquaredLength() < 7.)
                return false;
        body = {p, car.yaw};
        return true;
    };
    bool clear = false;
    for (double n : {0., .86, 2.1, 3.9}) {
        for (int d : {-1, 1})
            if (stepOut(car.pos + r * (d * (box.x * .5 + .66 + n))) ||
                stepOut(car.pos + f * (d * (box.z * .5 + 1. + n)))) {
                clear = true;
                break;
            }
        if (clear)
            break;
    }
    if (!clear)
        body = {car.pos + V(0., box.y + .18, 0.), car.yaw};
    fleet.aboard = false;
    vertical = 0.;
    swim = {};
}
void Game::settleVehicles(double dt) {
    for (auto& a : traffic.fleet.rest) {
        if (a.run.service) {
            carryService(traffic, a, active().pos, dt);
            continue;
        }
        if (a.coast == V{})
            continue;
        V& p = a.car.pos;
        V v{a.coast.x, 0., a.coast.z};
        double speed = length(v);
        if (speed < .05) {
            a.coast = {};
            continue;
        }
        // Unattended cars brake to rest, with no tyre or engine update.
        double k = std::max(0., 1. - 7.4 * dt / speed);
        V target = p + v * (.5 * dt * (1. + k));
        target.y = floorAt(target);
        if (std::abs(p.y - target.y) > 1. ||
            cityObstacle(target, a.car.skin.bicycle() ? .32 : 1., &traffic.fleet) ||
            fieldObstacle(target, a.car.skin.bicycle() ? .32 : 1.)) {
            a.coast = {};
            continue;
        }
        a.spin = wrap(a.spin + (target - p).Dot(forward(a.car.yaw)) / .344);
        a.coast = v * k;
        p = target;
    }
}
namespace {
void vectorOut(std::ostream& s, V v) {
    s << ' ' << v.x << ' ' << v.y << ' ' << v.z;
}
bool vectorIn(std::istream& s, V& v, double limit) {
    return (s >> v.x >> v.y >> v.z) && length(v) <= limit;
}
void skinOut(std::ostream& s, const MotorSkin& a, bool custom) {
    s << ' ' << int(a.key.source) << ' ' << a.key.id << ' ' << a.model;
    vectorOut(s, a.finish);
    if (custom)
        s << ' ' << int(a.native) << ' ' << int(a.replacement);
}
bool skinIn(std::istream& s, MotorSkin& a, bool empty, bool custom) {
    int type;
    if (!(s >> type >> a.key.id >> a.model) || type < (empty ? 0 : 1) || type > int(MotorSource::Cycle) ||
        a.model < 0 || a.model >= Game::coachCount || !vectorIn(s, a.finish, 2.) || a.finish.x < 0. ||
        a.finish.y < 0. || a.finish.z < 0.)
        return false;
    a.key.source = MotorSource(type);
    a.replacement = a.native = -1;
    if (custom) {
        int base, body;
        if (!(s >> base >> body) || base < -1 || base >= Game::coachCount || body < -1 ||
            body >= MotorSkin::Count || ((base < 0) != (body < 0)) ||
            (body >= 0 && (!type || a.fitted(body, {}).model != a.model)))
            return false;
        a.native = int8_t(base);
        a.replacement = int8_t(body);
    }
    switch (a.key.source) {
    case MotorSource::Cycle:
        return a.factory().model == 8;
    case MotorSource::Harbour:
        return a.key.id < Traffic::count;
    case MotorSource::Service:
        return a.key.id <= 0xffffffffu;
    case MotorSource::Salvage:
        return a.key.id < nodes.size() && motorDonor(int(a.key.id));
    case MotorSource::None:
    case MotorSource::Personal:
        return !a.key.id;
    default:
        return true;
    }
}
} // namespace
void Fleet::saveMarks(std::ostream& out) const {
    out << "IMPACTS " << marks.size() << '\n';
    for (auto& a : marks) {
        out << int(a.key.source) << ' ' << a.key.id;
        for (auto d : a.panels.dent)
            out << ' ' << int(d);
        out << '\n';
    }
}
bool Fleet::loadMarks(std::istream& in) {
    std::string tag;
    int count;
    if (!(in >> tag >> count) || tag != "IMPACTS" || count < 0 || count > history)
        return false;
    marks.clear();
    for (int i = 0; i < count; ++i) {
        Strike a;
        int type;
        if (!(in >> type >> a.key.id) || type < int(MotorSource::Harbour) || type > int(MotorSource::Service))
            return false;
        a.key.source = MotorSource(type);
        if ((a.key.source == MotorSource::Harbour && a.key.id >= Traffic::count) ||
            (a.key.source == MotorSource::Service && a.key.id > 0xffffffffu) || has(a.key) || damage(a.key))
            return false;
        for (auto& d : a.panels.dent) {
            int v;
            if (!(in >> v) || v < 0 || v > 255)
                return false;
            d = uint8_t(v);
        }
        if (!a.panels.peak())
            return false;
        marks.push_back(a);
    }
    return true;
}
bool Fleet::customized() const {
    return current.replacement >= 0 ||
           std::any_of(rest.begin(), rest.end(), [](const auto& b) { return b.car.skin.replacement >= 0; });
}
void Fleet::save(std::ostream& out) const {
    const bool custom = customized();
    out << (custom ? "FLEET2 " : "FLEET ") << aboard << ' ' << rest.size();
    skinOut(out, current, custom);
    out << '\n';
    for (const auto& a : rest) {
        out << "PARK";
        skinOut(out, a.car.skin, custom);
        vectorOut(out, a.car.pos);
        out << ' ' << a.car.yaw << ' ' << a.spin;
        vectorOut(out, a.coast);
        for (auto d : a.damage.dent)
            out << ' ' << int(d);
        out << '\n';
    }
}
bool Fleet::load(std::istream& in, bool allowCustom) {
    std::string tag;
    int n;
    if (!(in >> tag >> aboard >> n) || n < 0 || n > limit)
        return false;
    const bool custom = tag == "FLEET2" && allowCustom;
    if ((!custom && tag != "FLEET") || !skinIn(in, current, true, custom))
        return false;
    rest.clear();
    marks.clear();
    for (int i = 0; i < n; ++i) {
        ParkedMotor a;
        if (!(in >> tag) || tag != "PARK" || !skinIn(in, a.car.skin, false, custom) || has(a.car.skin.key) ||
            !vectorIn(in, a.car.pos, 1.e8) || !(in >> a.car.yaw >> a.spin) ||
            !(fabs(a.car.yaw) <= 2 * pi && fabs(a.spin) <= 3.15) || !vectorIn(in, a.coast, 300.))
            return false;
        for (auto& d : a.damage.dent) {
            int x;
            if (!(in >> x) || x < 0 || x > 255)
                return false;
            d = uint8_t(x);
        }
        rest.push_back(a);
    }
    return true;
}
} // namespace tide
