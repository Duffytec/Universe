#include "World.h"
#include "Landscape.h"
#include <cctype>
#include <cstdio>
#include <string_view>
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <utility>

#include "RangeDeck.h"
namespace tide {
namespace {
struct Alias {
    const char* english;
    const char* chinese;
};
constexpr Alias aliases[] = {{"Sol", "太阳"},
                             {"Proxima Centauri", "比邻星"},
                             {"Vega", "织女星"},
                             {"Sirius", "天狼星"},
                             {"Altair", "牛郎星"},
                             {"Polaris", "北极星"},
                             {"Aldebaran", "毕宿五"},
                             {"Antares", "心宿二"},
                             {"Arcturus", "大角星"},
                             {"Betelgeuse", "参宿四"},
                             {"Rigel", "参宿七"},
                             {"Deneb", "天津四"},
                             {"Capella", "五车二"},
                             {"Canopus", "老人星"},
                             {"Rigil Kentaurus", "南门二"},
                             {"Vega", "织女一"},
                             {"Altair", "河鼓二"},
                             {"Polaris", "勾陈一"}};
} // namespace
const char* Catalog::localName(const std::string& name) {
    for (auto& a : aliases)
        if (name == a.english)
            return a.chinese;
    return "";
}
int Catalog::lookup(std::string query) const {
    if (query.empty())
        return -1;
    auto fold = [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); };
    if (std::all_of(query.begin(), query.end(), [](unsigned char c) { return c >= '0' && c <= '9'; })) {
        if (query.size() > 7)
            return -1;
        auto id = uint32_t(std::stoul(query));
        auto entry = std::lower_bound(stars.begin(), stars.end(), id,
                                      [](const Star& s, uint32_t v) { return s.id < v; });
        return entry != stars.end() && entry->id == id ? int(entry - stars.begin()) : -1;
    }
    for (auto& a : aliases) {
        if (std::string_view(a.chinese).find(query) != std::string_view::npos) {
            query = a.english;
            break;
        }
    }
    int match = -1;
    for (auto& n : names) {
        if (std::search(n.name.begin(), n.name.end(), query.begin(), query.end(), fold) == n.name.end())
            continue;
        if (n.name.size() == query.size())
            return int(n.index);
        if (match == -1)
            match = int(n.index);
    }
    return match;
}
// Colour temperature only. B−V alone cannot account for metallicity,
// interstellar reddening or the detailed spectra of hot and cool stars.
double Catalog::colorTemperature(size_t i) const {
    if (!hasColor(i) || i >= stars.size())
        return 0.;
    double v = stars[i].ci;
    if (v < -.4 || v > 2.)
        return 0.;
    return 4600. * (1. / (.92 * v + 1.7) + 1. / (.92 * v + .62));
}
void Catalog::read(const std::filesystem::path& data) {
    names.clear();
    loadLunarStates(data);
    loadRelief(data);
    auto bin = data / "hyg41.bin";
    const auto bytes = std::filesystem::file_size(bin);
    if (bytes == 0 || bytes % sizeof(Star) || bytes > 4000000)
        throw std::runtime_error("Invalid HYG data");
    stars.resize(bytes / sizeof(Star));
    std::ifstream f(bin, std::ios::binary);
    if (!f.read(reinterpret_cast<char*>(stars.data()), bytes))
        throw std::runtime_error("Short HYG data");
    for (size_t i = 1; i < stars.size(); ++i)
        if (stars[i - 1].id >= stars[i].id)
            throw std::runtime_error("Invalid HYG index order");
    spectrum.clear();
    types.clear();
    std::ifstream meta(data / "hyg41.spectra", std::ios::binary);
    if (meta) {
        uint32_t size = 0, count = 0;
        meta.read(reinterpret_cast<char*>(&size), sizeof size);
        meta.read(reinterpret_cast<char*>(&count), sizeof count);
        if (!meta || size != stars.size() || !count || count > 32768)
            throw std::runtime_error("Invalid spectral index");
        spectrum.resize(size);
        types.resize(count);
        meta.read(reinterpret_cast<char*>(spectrum.data()), size * 2);
        meta.read(reinterpret_cast<char*>(types.data()), count * 16);
        if (!meta ||
            std::any_of(spectrum.begin(), spectrum.end(), [&](uint16_t k) { return (k & 0x7fffu) >= count; }) ||
            std::any_of(types.begin(), types.end(), [](const auto& name) { return name.back() != 0; }))
            throw std::runtime_error("Truncated spectral table");
    }
    std::ifstream index(data / "hyg41.txt");
    Named n;
    while (index >> n.index && std::getline(index >> std::ws, n.name)) {
        if (n.index >= stars.size())
            throw std::runtime_error("Bad name index");
        if (n.name.size() && n.name.back() == '\r')
            n.name.pop_back();
        names.push_back(n);
    }
    if (names.empty())
        throw std::runtime_error("Missing HYG names");
}
V surveySite(int i) {
    const V location[] = {{-12, 0, 39}, {34, 0, 83}, {76, 0, 9}};
    V p = location[std::clamp(i, 0, 2)];
    p.y = groundHeight(p.x, p.z);
    return p;
}
bool Game::selectRoute(int id, bool trial) {
    if (system != 0 || transit() || deep() || (id != 1 && id != 2) || (id == 2 && !returned && !trial))
        return false;
    route = id;
    if (phase == Phase::Space) {
        toGate = true;
        if (autoNav)
            setGuidance(false);
    }
    say(route == 2 ? "已设定航线   /   比邻星 b" : "已设定航线   /   回声星域");
    return true;
}
Game::Game() {
    blocks.push_back({fabricator, {1.25, 0, .75}});
    blocks.push_back({{5.27, 0, -32}, {1.25, 0, 3.15}});
    blocks.push_back({pads[0], {2, 0, 3.2}});
    say("港区维护网络在线   /   生命信号  01");
}
const Pilot& Game::active() const {
    switch (mode) {
    case Mode::Car:
        return car;
    case Mode::Drone:
        return drone;
    case Mode::Ship:
        return ship;
    default:
        return body;
    }
}
Pilot& Game::active() {
    return const_cast<Pilot&>(std::as_const(*this).active());
}
const char* Game::coachName() const {
    return roadSkin().name();
}
V Game::driverEye() const {
    // Eye anchors transformed with the same chassis rig as the imported meshes.
    static const V seats[] = {{0., .90, -.45},          {-.378, 1.32, -.11},     {-.4142, 1.1755, .4241},
                              {-.3985, 1.3473, .2058},  {-.4101, 1.4447, .4059}, {-.5116, 1.6767, -.4152},
                              {-.5268, 1.6738, -.3673}, {-.4142, 1.1864, .6648}, {-.4142, 1.2096, .5383}};
    static_assert(std::size(seats) == coachCount);
    auto p = seats[coach];
    if (roadSkin().sealed()) {
        auto box = roadSkin().size();
        bool plant = roadSkin().plant();
        p = {plant ? 0. : -.22 * box.x, .78 * box.y,
             plant              ? .25
             : roadSkin().bus() ? -.397 * box.z
                                : -.13 * box.z};
    }
    if (cycling()) {
        // Chest-mounted riding view. Eye and the instrument bracket follow
        // the same rotation as the frame, independent of fork yaw.
        p = {0., 1.569, .169 - .039 * smooth(std::abs(velocity) / 11.)};
    }
    double bank = roadBank + motion.roll;
    V f = forward(car.yaw, roadPitch + motion.pitch * (cycling() ? .42 : 1.)), u = right(car.yaw);
    V side = u * cos(bank) + u.Cross(f) * sin(bank);
    return car.pos + side * p.x + side.Cross(f) * p.y - f * p.z + V(0., motion.heave, 0.);
}
void Game::repairCoach() {
    if (!roadSeat() || phase != Phase::Ground)
        return;
    if (!freeDrive &&
        (std::abs(velocity) > .25 || std::abs(motion.lateral) > .25 || std::abs(vertical) > .25)) {
        say("请先停车");
        return;
    }
    if (!panels[coach].peak()) {
        say("车身完好");
        return;
    }
    panels[coach] = {};
    say("车身已修复");
}
void Game::changeCoach(int delta) {
    if (!roadSeat() || phase != Phase::Ground)
        return;
    if (!freeDrive &&
        (std::abs(velocity) > .25 || std::abs(motion.lateral) > .25 || std::abs(vertical) > .25)) {
        say("请先停车");
        return;
    }
    int next = (coach + delta + coachCount) % coachCount;
    if (freeDrive) {
        if (const char* hint = chooseRide(next))
            say(hint);
        return;
    }
    if (traffic.fleet.current.key.source != MotorSource::Personal || roadSkin().replacement >= 0) {
        say("F 切换路上车辆    C 下车");
        return;
    }
    coach = next;
    traffic.fleet.current.model = coach;
    say(coachName());
}
V Game::eye() const {
    if (airborneCamera())
        return drone.pos;
    if (onThrusters()) {
        auto rig = trackingView();
        V cabin = ship.pos + V(0., lunarCabin(), 0.);
        return tracking() ? cabin - rig.z * rig.distance : cabin;
    }
    if (orbit())
        return ship.pos;
    if (entering()) {
        auto mount = trackingView();
        V cabin = ship.pos + V(0., 1.38, 0.);
        return tracking() ? cabin + V(0., 10. * descent.canopy, 0.) - mount.z * mount.distance : cabin;
    }
    if (powered()) {
        auto mount = trackingView();
        // The stack point follows the engines. Move the eye to the command module.
        V cabin = ship.pos + launch.direction() * launch.kit.stackHeight(launch.level);
        return tracking()
                   ? cabin - launch.direction() * mount.offset - mount.z * mount.distance - mount.y * mount.rise
                   : cabin;
    }
    if (mode == Mode::Ship) {
        V camera = ship.pos + V(0, 2.6, 0);
        if (phase == Phase::Descending && duration > 4.9) {
            V foot = pads[system] + V(0, 0, 6);
            foot.y = floorAt(foot) + 1.7 + .035 * sin(bob);
            camera = mix(camera, foot, smooth((duration - 4.9) / 1.1));
        }
        return camera;
    }
    if (roadSeat() && !following())
        return driverEye();
    if (mode == Mode::Car)
        return car.pos + V(0, 1.32 + motion.heave, 0);
    if (sailing())
        return body.pos + V(0., 1.05, 0.);
    if (mode == Mode::Drone)
        return quad.fpv && quad.live ? drone.pos + quad.q.turn(quad.spec().camera) : drone.pos;
    if (ski.on)
        return body.pos + V(0., 1.48 - .18 * ski.brake, 0.);
    return body.pos + V(0, 1.7 + .035 * sin(bob), 0);
}
Pilot Game::observer() const {
    if (airborneCamera())
        return drone;
    if (relay.connected) {
        V c = V{1.65 + .99 * relay.u(), .28, -8. - relay.v()};
        if (relay.chase)
            return {c + V{.92, 1.22, 1.55}, -.536, -.49};
        return {{3.135, 6.67, -7.69}, 0., -1.116};
    }
    const auto& a = active();
    if (!following() && sailing())
        return {eye(), wrap(a.yaw + panSurface), std::clamp(a.pitch * .78 + tiltSurface - .458, -1.23, 1.19)};
    if (!following() && mode == Mode::Car) {
        return {eye(), wrap(a.yaw + panSurface),
                std::clamp(a.pitch + tiltSurface + roadPitch * .83 + motion.pitch * .89 -
                               (roadSeat() && cycling()             ? .217
                                : roadSeat() && roadSkin().sealed() ? .07
                                                                    : 0.),
                           -1.28, 1.28)};
    }
    if (!following() && mode == Mode::Foot && ski.on)
        return {eye(), wrap(a.yaw + panSurface),
                std::clamp(.47 * a.pitch + tiltSurface + ski.pitch * .76 * cos(panSurface), -1.32, 1.32)};
    if (!following())
        return {eye(), a.yaw, a.pitch};
    const bool seat = mode == Mode::Car || sailing();
    double yaw = wrap(a.yaw + panSurface);
    double pitch = std::clamp(tiltSurface - (seat ? .269 : .212) + (seat ? 0. : a.pitch * .81), -1.32, .76);
    if (ski.on && mode == Mode::Foot)
        pitch = std::clamp(tiltSurface - .213 + .56 * ski.pitch * cos(panSurface), -1.3, .66);
    // Lift the follow camera over the cabin as the passenger looks aft.
    // The boom still tests the actual roof and any bridge overhead.
    if (mode == Mode::Foot) {
        if (auto vessel = nearFerry(a.pos); vessel && vessel->aboard(a.pos)) {
            double aft = smooth((vessel->Z.Dot(forward(yaw)) - .084) / .627);
            pitch += (std::min(pitch, -.715) - pitch) * aft;
        }
    }
    V center = a.pos + V(0.,
                         roadSeat() && roadSkin().special() ? roadSkin().size().y * .88
                         : seat                             ? 1.38
                         : mode == Mode::Foot               ? 1.42
                         : mode == Mode::Drone              ? .0245 * quad.spec().boom
                                                            : .028,
                         0.);
    double lengthM = (mode == Mode::Car && cycling()       ? 4.85
                      : roadSeat() && roadSkin().special() ? 5.1 + roadSkin().size().z * .94
                      : seat                               ? 7.85
                      : mode == Mode::Foot                 ? 3.96
                      : mode == Mode::Drone                ? quad.spec().boom
                                                           : 1.14) *
                     distanceFactor;
    const V target = center;
    if (mode == Mode::Drone) {
        center.y = std::max(center.y, floorAt(a.pos) + .207);
        pitch = std::min(pitch, asin(std::clamp((center.y - floorAt(a.pos) - .201) / lengthM, -1., 1.)));
    }
    if (mode == Mode::Car && !site())
        pitch = traffic.clearView(center, yaw, pitch, lengthM);
    // A full-length bus needs a longer boom. Lift it just enough to clear
    // container roofs, well before the ordinary wall test retracts it.
    if (roadSeat() && roadSkin().special() && !site()) {
        V back = -forward(yaw);
        for (int i = 3; i <= 12 && pitch > -.94; ++i) {
            double d = lengthM * (i / 12.) * cos(pitch);
            V q = center + back * d;
            double top = citySupport({q.x, center.y + 21., q.z}, &traffic.fleet);
            if (top < center.y)
                continue;
            pitch =
                std::min(pitch, std::max(-.94, -atan2(top + (roadSkin().bus() ? 3.15 : .94) - center.y, d)));
        }
    }
    V end = center - forward(yaw, pitch) * lengthM;
    if (mode == Mode::Foot)
        end += right(yaw) * .36;
    // Stop the boom before static walls and slopes. This changes the camera
    // only. Interactions, the wake grid and oxygen stay with the physical body.
    V pose = center;
    int steps = std::min(48, std::max(6, int(ceil(lengthM / .36))));
    for (int i = 1; i <= steps; ++i) {
        V probe = mix(center, end, i / double(steps));
        bool blocked = false;
        if (!site()) {
            if (auto boat = nearFerry(probe); boat && boat->blocked(probe, .16))
                blocked = true;
            if (cityObstacle(probe, .16, &traffic.fleet) || fieldObstacle(probe, .14))
                blocked = true;
            if (!blocked && blockedByDonor(probe, .14, .15, taken))
                blocked = true;
            for (const auto& b : blocks) {
                if (inside(b, probe, .15) && probe.y < 4.) {
                    blocked = true;
                    break;
                }
            }
        }
        if (!alpine && stage == 5 && hullBlocks(probe, .15) &&
            probe.y < pad().y + std::max(3.02, flight.kit.body().span.y + .06))
            blocked = true;
        if (blocked)
            break;
        double floor = floorAt(probe);
        if (probe.y < floor + .19)
            break;
        pose = probe;
    }
    if (length(pose - center) < (seat ? 2.42 : mode == Mode::Drone ? .446 * quad.spec().boom : .56))
        return {eye(), a.yaw, a.pitch};
    if (mode == Mode::Drone)
        pitch = atan2(target.y - pose.y, flat(target, pose));
    double surface = waterAt(pose);
    double over = waterAt(a.pos) - eye().y;
    if (mode == Mode::Foot && over > .11) {
        // Stay with the swimmer when a breaker crosses the boom. A camera
        // on the opposite side of the surface would lose the subject.
        double height = std::min(std::min(center.y + .19 + .37 * over, pose.y), surface - .23);
        pose.y = std::max(floorAt(pose) + .26, height);
        pitch = atan2(center.y - pose.y, flat(center, pose));
    } else if (surface > pose.y - .18 && over < .17) {
        pose.y = surface + .2;
        pitch = atan2(center.y - pose.y, flat(center, pose));
    }
    return {pose, yaw, pitch};
}
void Game::say(const char* s) {
    message = s;
    toastTime = 3.25;
}
double Game::ratio() const {
    auto gravity = [](int id) { return id == 1 ? nightRatio : 1.; };
    if (transit()) {
        double s = smooth(pathPhase());
        return gravity(system) * (1. - s) + gravity(destination()) * s;
    }
    if (system == 1 && deep())
        return echoRate(cruisePos, cruiseVector, positionOf(10, earth));
    return gravity(system) * gammaOf(beta());
}
Goal Game::goal() const {
    if (onRock())
        return {Target::Ship, {}, luna.mars ? "火星着陆器" : "月球着陆器"};
    if (alpine)
        return {Target::None, {}, "雪岭"};
    if (transit())
        return {Target::None, {}, "穿越中"};
    if (deep())
        return {Target::None, {}, cruiseName()};
    if (phase == Phase::Space) {
        if (toEarth())
            return {Target::Gate, core, "地球"};
        if (flight.martian)
            return {Target::Land, core, "火星"};
        if (toMoon())
            return {Target::Gate, aimingPoint(), "月球"};
        if (flight.lunar)
            return {Target::Gate, aimingPoint(), toGate ? "地球" : "月球"};
        return toGate ? Goal{Target::Gate, aimingPoint(), system ? "虫洞入口" : "土星虫洞"}
                      : Goal{Target::Land, landing,
                             system == 2 ? "赤原着陆区"
                             : system    ? "夜海着陆区"
                                         : "昼岸着陆区"};
    }
    if (phase != Phase::Ground)
        return {Target::None, {}, phase == Phase::Climbing ? "爬升中" : "着陆中"};
    if (outpost())
        return {Target::Ship, pad(), "登船"};
    if (!system && flat(active().pos, initial) > 420.)
        return {Target::None, {}, "地表勘探"};
    if (system == 2 && survey < 3)
        return {Target::Survey, surveySite(survey), "矿物露头", survey};
    if (system == 1 && !sampled)
        return {Target::Beacon, beacon, "测定时差"};
    if (stage == 5) {
        if (!system && sampled && !returned)
            return {Target::Station, fabricator, "提交观测记录"};
        return {Target::Ship, pad(), "登船"};
    }
    auto needed = plans[stage].bill();
    if (work.store.can(needed))
        return {Target::Station, fabricator, "制造台"};
    int best = -1;
    double dist = 1.e20;
    for (int i = 0; i < int(nodes.size()); ++i) {
        auto& n = nodes[i];
        if ((taken >> i & 1) || (n.pos.y > 0 && stage < 2))
            continue;
        Matter after = work.store;
        after.add(n.yield());
        // Prefer an accessible donor that fills this bill, then minimize the
        // remaining mass shortage, then choose the closest.
        double gap = 0.;
        for (int e = 0; e < Elements; ++e)
            gap += std::max(0., needed.kg[e] - after.kg[e]);
        double d = length(n.pos - active().pos) + gap * 2.;
        if (d < dist) {
            dist = d;
            best = i;
        }
    }
    if (best >= 0)
        return {Target::Node, nodes[best].pos, nodes[best].name, best};
    return {Target::Station, fabricator, "制造台"};
}
Goal Game::interact() const {
    if (onRock())
        return mode == Mode::Foot && flat(body.pos, V{}) < 6.8 ? Goal{Target::Ship, {}, "月球着陆器"}
                                                               : Goal{Target::None, {}, ""};
    Goal result{Target::None, {}, ""};
    const auto p = active().pos;
    double closest = 3.25;
    auto offer = [&](Target type, V pos, const char* name, int id = -1, double extra = 0) {
        double d = length(p - pos) - extra;
        if (d < closest) {
            closest = d;
            result = {type, pos, name, id};
        }
    };
    if (phase != Phase::Ground)
        return result;
    if (sailing())
        return result;
    if (mode == Mode::Foot) {
        if (site() <= 1 && !work.pieces.empty()) {
            auto ahead = forward(body.yaw);
            for (const auto& part : work.pieces) {
                if (part.order.product != JetPod || part.base < 0 || part.site != site())
                    continue;
                V d = part.p - p;
                double reach = length(d);
                if (reach > 5.28)
                    continue;
                double facing = d.Dot(ahead) / std::max(.001, flat(p, part.p));
                if (facing < -.12 && reach > 2.1)
                    continue;
                offer(Target::Skiff, part.p, part.obstructed ? "座位被挡住" : "驾驶水上底盘", part.id,
                      .38 + 1.65 * smooth((facing + .12) / .79));
            }
        }
        if (auto pick = closestPart(false, false, 3.3))
            if (pick->order.product != JetPod || pick->id != result.id)
                offer(Target::Part, pick->p, "查看与装配", pick->id, pick->radius());
    }
    if (alpine)
        return result;
    if (mode == Mode::Foot && result.type == Target::None)
        if (auto ship = nearFerry(p)) {
            if (ship->aboard(p))
                return {Target::Ferry, p, ship->moored() ? "下船到渡口" : "下水"};
            if (ship->moored() && ShuttleBoat::atPier(p) && p.x < -25.62)
                return {Target::Ferry, p, "登上渡船"};
            if (ship->ladder(p))
                return {Target::Ferry, p, "从尾梯登船"};
        }
    if (!system) {
        for (int i = 0; i < int(nodes.size()); ++i)
            if (!(taken >> i & 1)) {
                const auto& n = nodes[i];
                V probe = p + V(0., mode == Mode::Drone ? 0. : .78, 0.);
                double d = n.distance(probe);
                if (d < closest) {
                    closest = d;
                    result = {Target::Node, n.pos, n.name, i};
                }
            }
        if (mode == Mode::Foot)
            offer(Target::Station, fabricator, "制造台");
    } else if (system == 2) {
        if (survey < 3)
            offer(Target::Survey, surveySite(survey), "采集光谱", survey, 1.);
    } else if (mode == Mode::Foot)
        offer(Target::Beacon, beacon, "测定时差");
    if (stage == 5 && mode == Mode::Foot)
        offer(Target::Ship, pad(), "登船", -1, outpost() ? 5.6 : system ? 3.36 : 2.);
    return result;
}
bool Game::recoverShore() {
    if (system != 1 || !wash.free)
        return false;
    // Do not reset a hull into a crest. Recovery is an explicit game
    // action, distinct from the forces that took it off the landing gear.
    if (waterAt(pads[1]) > -.55)
        return false;
    wash = {};
    approach = {};
    attach();
    return true;
}
void Game::board() {
    if (outpost()) {
        if (length(body.pos - pad()) < 9.)
            startLaunch(true);
        return;
    }
    if (wash.free && (wash.tipped() || wash.wet > .1 || length(wash.velocity) > 1.)) {
        say("飞船未稳    退浪后按 R 回收");
        return;
    }
    wash = {};
    external = false;
    released = panShip = tiltShip = 0.;
    zoomShip = 1.;
    attach();
    flight.reset();
    swim = {};
    water = {};
    ripples.stop();
    if (!system && !outpost())
        flight.propellant = flight.kit.capacity();
    cruiseVector = {};
    mode = Mode::Ship;
    phase = Phase::Climbing;
    duration = 0;
    ship = {pad(), 0, .1};
    toGate = true;
    autoNav = false;
    velocity = 0;
    factory = false;
    say("升空序列启动   /   已锁定虫洞坐标");
}
void Game::dock() {
    recallCamera();
    wash = {};
    flight.lunar = false;
    flight.transferWarp = 0.;
    flight.plan.reset();
    earthPad = pads[0];
    external = false;
    mode = Mode::Foot;
    phase = Phase::Ground;
    velocity = vertical = 0;
    charge = 100;
    swim = {};
    water = {};
    ripples.stop();
    attach();
    body = {pad() + V(0, 0, flight.kit.orbiter() ? 6.34 : 6.), system ? pi : 0, system == 1 ? .29 : .035};
    body.pos.y = floorAt(body.pos);
    say(system == 2 ? "比邻星 b   /   赤原勘探区"
        : system    ? "夜海   /   地球时钟正在走快"
                    : "昼岸   /   已返回太阳系");
}
void Game::switchSeat(bool wantCar, bool leaving, const Piece* rover) {
    recallCamera();
    // Free exploration follows the vehicle even for a tour or an
    // older remote-drive save. Starting the drone should not put the
    // player back in the town where the drive began.
    const bool dismount = traffic.fleet.aboard || (freeDrive && mode == Mode::Car);
    if (mode == Mode::Car) {
        if (dismount)
            traffic.fleet.aboard = true;
        leaveVehicle();
        auto* piece = work.pilot ? work.find(work.pilot) : nullptr;
        V& coast = piece ? piece->v : streetSpeed;
        coast += forward(car.yaw) * velocity + right(car.yaw) * motion.lateral;
    }
    bool assist = motion.assist;
    motion = {};
    motion.assist = assist;
    steering = wheelAngle = turnRate = lateralG = longG = roadPitch = roadBank = 0.;
    panSurface = tiltSurface = 0.;
    if (work.pilot)
        car = roadCar;
    work.pilot = 0;
    velocity = 0;
    if (leaving) {
        mode = Mode::Foot;
        say(dismount ? "已下车    F 接管附近车辆" : "已断开遥控   /   返回本体");
        return;
    }
    ski = {};
    mode = wantCar ? Mode::Car : Mode::Drone;
    if (wantCar) {
        if (freeDrive && !site() && !rover) {
            traffic.fleet.aboard = true;
            body = car;
            swim = {};
            vertical = 0.;
        }
        V& coast = rover ? work.find(rover->id)->v : streetSpeed;
        const auto yaw = rover ? rover->yaw : car.yaw;
        velocity = coast.Dot(forward(yaw));
        motion.lateral = std::clamp(coast.Dot(right(yaw)), -32., 32.);
        coast -= forward(yaw) * velocity + right(yaw) * motion.lateral;
    }
    if (rover) {
        roadCar = car;
        work.pilot = rover->id;
        car = {rover->p - V(0., rover->size.y * .5, 0.), rover->yaw};
        if (freeDrive) {
            body = car;
            vertical = 0.;
            swim = {};
        }
        say("六轮勘探车    J 地形巡航    C 离开");
        return;
    }
    if (!wantCar) {
        drone = {body.pos + V(0, 3, 0), body.yaw, -.16};
        quad.start(drone);
    }
    say(wantCar ? (traffic.fleet.current.key.source == MotorSource::Personal ? "已连接 07 号无人车   /   C 返回"
                                                                             : "已连接上次驾驶的车    C 返回")
                : "无人机在线   /   空格上升   Ctrl 下降");
}
void Game::setFreeDrive(bool enabled) {
    if (!enabled && stage < 2)
        recallCamera();
    freeDrive = enabled;
    if (enabled) {
        charge = droneCharge = 100.;
        if (roadSeat() && !site()) {
            traffic.fleet.aboard = true;
            body = car;
            swim = {};
            vertical = 0.;
        }
        if (auto* pod = work.find(work.skipper))
            pod->drive.energy = 1.;
    } else if (phase == Phase::Ground && !system && !onRock()) {
        // A personal vehicle borrowed before the first craft unlock must
        // disconnect at the ski station as well as on the main world map.
        if (mode == Mode::Drone && stage < 2)
            command(Command::Drone);
        if (roadSeat() && stage < 1 && traffic.fleet.current.key.source == MotorSource::Personal)
            command(Command::Car);
    }
}
void Game::command(Command c) {
    if (sailing() && c != Command::Recall) {
        if (c == Command::Use)
            leaveSkiff();
        else if (c == Command::Battery) {
            auto& jet = work.find(work.skipper)->drive;
            if (jet.energy > .95)
                say("当前无需充电");
            else if (!work.store.take(battery()))
                say("电芯材料不足");
            else {
                jet.energy = std::min(1., jet.energy + .55);
                say("船用电芯已接入");
            }
        } else if (c != Command::Collect)
            say("E 离座后操作");
        return;
    }
    if (c == Command::Use && mode == Mode::Foot && !work.pieces.empty()) {
        auto hit = interact();
        if (hit.type == Target::Skiff) {
            boardSkiff(hit.id);
            return;
        }
    }
    if (c == Command::Satellite && phase == Phase::Space && drop.orbital) {
        V relative;
        if (dropView || surveyPosition(relative)) {
            dropView = !dropView;
            if (dropView) {
                external = true;
                freeLook = false;
            }
            say(dropView ? "正在跟踪测绘卫星   /   H 返回飞船" : "视角已返回飞船");
            return;
        }
    }
    if (c == Command::Satellite && nearMars()) {
        if (marsSurvey < 0.)
            sendSurvey(marsGravity);
        else
            say(marsSurvey >= scanTime ? "火星测绘数据已就绪" : "正在接收火星影像");
        return;
    }
    if (c == Command::Satellite && (onRock() || flight.lunar)) {
        if (lunarSurvey < 0.) {
            sendSurvey(moonGravity);
        } else
            say(lunarSurvey >= scanTime ? "月球测绘数据已就绪" : "正在接收月面影像");
        return;
    }
    if (lowFlight()) {
        verticalCommand(c);
        return;
    }
    if (onRock()) {
        boardRock(c);
        return;
    }
    if (entering()) {
        if (c == Command::Pilot) {
            descent.guide = !descent.guide;
            descent.warp = 0;
            say(descent.guide ? "自动再入" : "手动再入   /   方向键调整攻角和倾侧");
        }
        if (c == Command::Recall) {
            dock();
            say("再入中止   /   回收逃逸舱");
        }
        return;
    }
    if (powered()) {
        if (c == Command::Pilot) {
            launch.enableGuide(!launch.guided);
            say(launch.guided ? "自动制导" : "手动控制");
        }
        if (c == Command::Recall) {
            dock();
            say("发射取消   /   返回泊位");
        }
        return;
    }
    // A ship can be parked on snow. Honour the boarding prompt there,
    // except when G must first take the skis off.
    if (!ski.on && c == Command::Alternate && system && phase == Phase::Ground && mode == Mode::Foot &&
        stage == 5 && length(body.pos - pad()) < 6.61) {
        if (wash.free && (wash.wet > .1 || wash.up().y < .93 || length(wash.velocity) > .7)) {
            say("无法垂直起飞    退浪后按 R 回收");
            return;
        }
        wash = {};
        attach();
        startVertical(true);
        return;
    }
    if (mode == Mode::Foot && phase == Phase::Ground &&
        ((c == Command::Alternate && (ski.on || powder(body.pos))) || (c == Command::TideWait && alpine))) {
        changeSkis(c == Command::TideWait);
        return;
    }
    if (c == Command::Alternate && !system && stage == 5 && mode == Mode::Foot && !alpine &&
        length(body.pos - pad()) < (outpost() ? 9. : 6.)) {
        startLaunch();
        return;
    }
    if (transit()) {
        if (c == Command::Pilot)
            passage.trim = !passage.trim;
        return;
    }
    if (c == Command::Peaks) {
        enterPeaks();
        return;
    }
    if (c == Command::Satellite) {
        if (!system || deep() || stage != 5 || (phase != Phase::Ground && phase != Phase::Space)) {
            say(system ? "请在近轨或地表释放卫星" : "地球已有测绘网络");
        } else if (mapped())
            say("本星球已有测绘卫星");
        else if (satellites[system] < 0.) {
            sendSurvey(system);
        } else
            say("正在拼接地形数据");
        return;
    }
    if (c == Command::TideWait && system == 1 && mode == Mode::Foot) {
        if (body.pos.y < 4. || swim.wet > .02) {
            body.pos = lookout;
            body.yaw = 2.38;
            body.pitch = .124;
            body.pos.y = floorAt(body.pos);
            vertical = 0.;
            swim = {};
        }
        double interval = nextBreaker(nightTime());
        passBreakers(interval);
        earth += interval * ratio();
        proper += interval;
        stepSatellites(interval);
        if (std::abs(wrap(body.yaw - pi)) > 1.05)
            body.yaw = 2.38;
        if (std::abs(body.pitch - .29) > .32)
            body.pitch = .29;
        say("大浪将在 12 秒后抵达外海   /   留在高处");
        return;
    }
    if (deep()) {
        if (c == Command::Recall || c == Command::Drive) {
            drive.gateTarget = false;
            focus = home(system);
            if (length(cruisePos - positionOf(focus, earth)) < bodies[focus].radiusKm * 1.48)
                leaveCruise();
            else {
                autoNav = true;
                say("返回本地行星   /   T 航程加速");
            }
        } else if (c == Command::Alternate && !system) {
            pursueGate(false);
        } else if (c == Command::Pilot) {
            autoNav = !autoNav;
            say(autoNav ? "深空领航   /   按住 T 加速航程" : "手动巡航");
        }
        return;
    }
    if (c == Command::Drive) {
        startCruise();
        return;
    }
    if (factory) {
        if (c == Command::Use) {
            factory = false;
            return;
        }
        if ((c == Command::Build || c == Command::BoostBuild) && stage < 5) {
            const auto& p = plans[stage];
            bool fast = stage == 4 && c == Command::BoostBuild;
            if (!work.store.take(p.bill(fast))) {
                say("元素不足   /   拆解设备或在野外采矿");
                return;
            }
            boost = fast;
            work.turbo = fast;
            ++stage;
            if (stage == 1)
                say("道路接管已解锁   /   按 C 连接无人车");
            if (stage == 2)
                say("按 V 放飞无人机   /   可远程拾取");
            if (stage == 3)
                say("骨架已送至泊位");
            if (stage == 4)
                say("密封舱已安装");
            if (stage == 5)
                say("组装完成   /   前往海边泊位");
            factory = canBuild();
        }
        return;
    }
    if (orbit()) {
        if (flight.martian && c == Command::Pilot) {
            if (descendRock())
                landerControl(Lander::Guide);
            return;
        }
        if (flight.martian && (c == Command::Recall || c == Command::Alternate)) {
            startCruise();
            command(c);
            return;
        }
        if (c == Command::Pilot) {
            setGuidance(!autoNav);
            say(autoNav ? "已开启自动领航" : "已切换手动飞行");
        }
        if (c == Command::Alternate) {
            toGate = !toGate;
            setGuidance(false);
            say(flight.lunar ? (toGate ? "目标   /   地球" : "目标   /   月球")
                : toGate     ? "目标   /   虫洞"
                             : "目标   /   着陆区");
        }
        if (c == Command::Recall) {
            toGate = false;
            setGuidance(true);
            say("已请求返航");
        }
        return;
    }
    if (phase != Phase::Ground)
        return;
    if (c == Command::Recall) {
        traffic.fleet.aboard = false;
        ski = {};
        snowField.clear();
        panSurface = tiltSurface = 0.;
        if (outpost())
            returnPad();
        if (work.pilot)
            car = roadCar;
        work.pilot = 0;
        work.skipper = 0;
        swim = {};
        water = {};
        ripples.stop();
        mode = Mode::Foot;
        velocity = vertical = 0;
        charge = 100;
        bool recovered = recoverShore();
        bool ridge = system == 1 && (wash.free || waterAt(pads[1]) > -.55);
        body = ridge    ? Pilot{lookout, 2.38, .124}
               : alpine ? Pilot{{0, 0, 0}, 0, .035}
               : system ? Pilot{pad() + V(0, 0, 6), pi, .15}
                        : Pilot{initial};
        body.pos.y = floorAt(body.pos);
        say(ridge       ? "已撤回高地    退浪后按 R 回收飞船"
            : recovered ? "飞船已扶正并回收到着陆点"
                        : "应急回收完成   /   物资已保留");
        return;
    }
    if (c == Command::Collect) {
        collect();
        return;
    }
    if (c == Command::Reclaim) {
        auto p = closestPart();
        if (!p || !dismantle(p->id))
            if (!p)
                say("靠近打印件再回收");
        return;
    }
    if (c == Command::Battery) {
        double& level = mode == Mode::Drone ? droneCharge : charge;
        if (level > 95) {
            say("当前无需充电");
            return;
        }
        if (!work.store.take(battery())) {
            say("电芯材料不足   /   每地球时补充一组");
            return;
        }
        level = std::min(100., level + 55.);
        say("电芯已接入   /   恢复 55% 电量");
        return;
    }
    if (c == Command::Car || c == Command::Drone) {
        const bool wantCar = c == Command::Car;
        if (ski.on && (length(ski.v) > .24 || ski.air > 0.)) {
            say("滑行中，按住 S 停稳后再接管");
            return;
        }
        bool leaving = mode == (wantCar ? Mode::Car : Mode::Drone);
        const Piece* rover = wantCar && !leaving ? closestPart(true, true, 45.) : nullptr;
        if (!leaving) {
            if (wantCar && ((site() && !alpine) || work.stripped) && !rover) {
                say("接管范围内没有车辆");
                return;
            }
            if (!freeDrive && !rover && stage < (wantCar ? 1 : 2) &&
                !(wantCar && traffic.fleet.current.key.source != MotorSource::Personal)) {
                say("请先在制造台解锁");
                return;
            }
            if (freeDrive && !wantCar)
                droneCharge = 100.;
            if (!wantCar && droneCharge < 10) {
                say("等待无人机充电");
                return;
            }
        }
        switchSeat(wantCar, leaving, rover);
        return;
    }
    if (c != Command::Use)
        return;
    auto g = interact();
    switch (g.type) {
    case Target::Node: {
        auto n = nodes[g.id];
        taken |= 1u << g.id;
        work.store.add(n.yield());
        charge = std::min(100., charge + 12.);
        char s[160];
        std::snprintf(s, sizeof(s), "%s    %.1f L    /    + %.1f kg", n.name, n.litres(), n.yield().mass());
        say(s);
        break;
    }
    case Target::Station: {
        charge = 100;
        int supply = pendingCells();
        if (supply) {
            work.store.add(material(Feed::Circuit, .5 * supply));
            lastDelivery = int64_t(earth / 3600.);
            say("已领取港区储能站的电芯");
        }
        if (stage < 5)
            factory = true;
        else if (sampled && !returned) {
            returned = true;
            say("新航线已解锁   /   升空后按 M 选择比邻星 b");
        } else if (!supply)
            say("生命维持系统已充满");
        break;
    }
    case Target::Beacon:
        sampled = true;
        charge = 100;
        scanned = earth - proper;
        say("记录已写入   /   返回昼岸提交时差数据");
        break;
    case Target::Ferry:
        boardFerry();
        break;
    case Target::Survey:
        ++survey;
        charge = 100;
        if (survey == 3) {
            boost = true;
            say("光谱已集齐   /   加力引擎校准完成");
        } else
            say("光谱已采集   /   已标记下一处露头");
        break;
    case Target::Part:
        say("I 查看与装配   /   X 回收打印件");
        break;
    case Target::Ship:
        if (system)
            board();
        else
            startLaunch(true);
        break;
    default:
        say("请靠近标记点");
        break;
    }
}
void Game::look(double dx, double dy) {
    if (orbit() && freeLook) {
        if (dx == 0. && dy == 0.)
            return;
        if (!sightLabel.empty()) {
            auto angles = sightAngles();
            gazeYaw = angles.first;
            gazePitch = angles.second;
            sightLabel.clear();
        }
        gazeYaw = wrap(gazeYaw + dx / magnification);
        gazePitch = std::clamp(gazePitch + dy / magnification, -1.564, 1.564);
        return;
    }
    if (factory || (phase != Phase::Ground && !orbit()) || (orbit() && autoNav))
        return;
    if (phase == Phase::Space || deep() || transit()) {
        if (!flight.valid && phase == Phase::Space)
            setParking();
        if (!flight.plan.armed) {
            flight.mouse.x = std::clamp(flight.mouse.x + dy * 12., -1.5, 1.5);
            flight.mouse.y = std::clamp(flight.mouse.y - dx * 12., -1.5, 1.5);
        }
        return;
    }
    if (flyingCamera()) {
        quad.heading = wrap(quad.heading + dx);
        drone.pitch = std::clamp(drone.pitch + dy, -1.51, 1.32);
        return;
    }
    if (paired())
        return;
    if (mode == Mode::Car || sailing() || (ski.on && mode == Mode::Foot)) {
        panSurface = following() ? wrap(panSurface + dx) : std::clamp(panSurface + dx, -1.37, 1.37);
        tiltSurface = std::clamp(tiltSurface + dy, -1.02, .95);
        return;
    }
    if (mode == Mode::Drone) {
        if (!quad.live)
            quad.start(drone);
        quad.heading = wrap(quad.heading + dx);
        if (!quad.fpv)
            drone.pitch = std::clamp(drone.pitch + dy, -1.51, 1.32);
        return;
    }
    auto& p = active();
    p.yaw = wrap(p.yaw + dx);
    p.pitch = std::clamp(p.pitch + dy, -1.54, 1.54);
}
void Game::moveGround(V diff) {
    moveSurface(active().pos, diff, mode);
}
bool Game::hullBlocks(V v, double margin) const {
    V d = v - pad();
    if (system == 1 && wash.free) {
        // Expand the oriented hull by the vertical half capsule of the actor.
        double rise = mode == Mode::Drone ? 0. : .82;
        auto p = wash.pose.local(d + V{0., rise - lunarCabin(), 0.});
        auto y = wash.pose.local({0., rise, 0.});
        auto h = flight.kit.body().span * .5;
        return std::abs(p.x) < h.x * .94 + std::abs(y.x) + margin &&
               std::abs(p.y) < h.y + std::abs(y.y) + margin &&
               std::abs(p.z + .094) < h.z + std::abs(y.z) + margin;
    }
    const double yaw = hullYaw();
    V rel{d.Dot(right(yaw)), d.y, -d.Dot(forward(yaw))};
    const auto& kit = flight.kit;
    if (!kit.imported())
        return inside({{}, onRock() ? V(2.07, 0., 3.12) : V(2., 0., 3.2)}, rel, margin);
    rel.z += onRock() ? 0. : .094;
    double width = kit.body().span.x * .5 + .102;
    if (kit.orbiter()) {
        // A tapered footprint for the nose, delta wing and engine pod.
        width = std::clamp(1.02 + .58 * (rel.z + 2.07 + margin), 1.02, width);
        if (rel.z > 3.48 + margin)
            width = 1.57;
        if (std::abs(rel.z - kit.gearShift()) < 2.03 + margin)
            width = std::max(1.39, width);
    }
    return std::abs(rel.z) < kit.body().span.z * .5 + margin && std::abs(rel.x) < width + margin;
}
bool Game::clearSurface(V v, V p, Mode mode) const {
    if (luna.landed) {
        if (hullBlocks(v, mode == Mode::Car ? 1.36 : .36))
            return false;
        if (mode == Mode::Foot && flat(v, car.pos) < 1.2)
            return false;
        return floorAt(v) < v.y + (mode == Mode::Car ? .48 : .31);
    }
    if (site()) {
        if (streaming() && highlandObstacle(site(), v,
                                            mode == Mode::Car     ? 1.12
                                            : mode == Mode::Drone ? quad.spec().clearance
                                                                  : .31))
            return false;
        if (mode == Mode::Foot) {
            double support = floorAt(v);
            if (support > v.y + .294)
                return false;
            if (alpine && support > v.y + 1.21 * flat(v, p) + .002)
                return false;
        } else if (mode == Mode::Drone && floorAt(v) > v.y + .04)
            return false;
        if (alpine)
            return true;
        return (mode == Mode::Drone && !wash.free &&
                v.y - pad().y > std::max(4., flight.kit.body().span.y + .28)) ||
               !hullBlocks(v, .4);
    }
    double clearance = mode == Mode::Car     ? (cycling() ? .318 : 1.15)
                       : mode == Mode::Drone ? quad.spec().clearance
                                             : .32;
    if (RangeDeck::blocks(v, clearance, 104.))
        return false;
    if ((outpost() || (stage == 5 && flight.kit.imported())) &&
        (mode != Mode::Drone || v.y < earthPad.y + std::max(4., flight.kit.body().span.y + .28)) &&
        hullBlocks(v, clearance))
        return false;
    if (v.y > 8.22 && std::abs(v.z + 81.) < 3. && RailLine::at(earth).occupied(v, clearance))
        return false;
    if (auto boat = nearFerry(v); boat && boat->blocked(v, clearance))
        return false;
    if (patrol.blocks(v, p, clearance) || cityObstacle(v, clearance, &traffic.fleet) ||
        traffic.fleet.blocks(v, clearance) || fieldObstacle(v, clearance))
        return false;
    if (mode != Mode::Drone && floorAt(v) > v.y + (mode == Mode::Car ? .57 : .32))
        return false;
    if (blockedByDonor(v, clearance, mode == Mode::Drone ? (quad.spec().skids + quad.spec().crown.y) : 1.73,
                       taken))
        return false;
    for (const auto& b : blocks)
        if (inside(b, v,
                   mode == Mode::Car     ? (cycling() ? .42 : 1.7)
                   : mode == Mode::Drone ? clearance
                                         : .42) &&
            (mode != Mode::Drone || v.y < 4.))
            return false;
    return true;
}
void Game::moveSurface(V& p, V diff, Mode mode) {
    V x = p + V(diff.x, 0, 0);
    if (diff.x != 0. && clearSurface(x, p, mode))
        p = x;
    V z = p + V(0, 0, diff.z);
    if (diff.z != 0. && clearSurface(z, p, mode))
        p = z;
}
bool hitSphere(V a, V b, V center, double r, double& t) {
    V d = b - a, q = a - center;
    const double A = d.Dot(d), B = q.Dot(d), C = q.Dot(q) - r * r;
    if (C <= 0) {
        t = 0;
        return true;
    }
    const double disc = B * B - A * C;
    if (disc < 0 || A < 1e-20 || B >= 0)
        return false;
    t = C / (-B + sqrt(disc));
    return t >= 0 && t <= 1;
}
void Game::fly(const Control& in, double dt) {
    if (transit()) {
        through(dt, in);
        return;
    }
    if (deep()) {
        cruise(in, dt);
        return;
    }
    if (!orbit()) {
        duration += dt;
        double t = saturate(duration / 6.);
        bool up = phase == Phase::Climbing;
        double h = up ? t : 1. - t;
        ship.pos = pad() + V(0, 6000 * h * h * h, 0);
        velocity = (up ? 1. : -1.) * 3. * h * h;
        if (up)
            ship.pitch = .1 + .165 * h;
        else {
            // Match the last orbital pose, then rotate into the local landing frame.
            double k = smooth(duration / 2.17);
            ship.yaw = wrap(entryYaw + wrap((system ? pi : 0.) - entryYaw) * k);
            double target = (system == 1 ? .29 : .035) - .31 * h;
            ship.pitch = entryPitch + (target - entryPitch) * k;
        }
        if (t >= 1.) {
            if (up) {
                approach = {};
                ship.pos = landing;
                phase = Phase::Space;
                toGate = true;
                velocity = 0;
                auto at = unit(aimingPoint() - landing);
                ship.pitch = asin(std::clamp(at.y, -1., 1.));
                ship.yaw = azimuth(at);
                setParking();
                say("O 轨道设计   /   F 前往虫洞");
            } else
                dock();
        }
        return;
    }
    if (!autoNav || flight.approach) {
        coast(in, dt);
        return;
    }
    // Emergency terminal capture. Translation is handled by the transfer drive.
    const double vmax = boost ? 110. : 72.;
    V dest = toGate ? gate : landing;
    // For a manual detour around the planet, direct the return path above the limb.
    double blocked = 0;
    if (autoNav && hitSphere(ship.pos, dest, core, radius + 3.4, blocked)) {
        V n = unit(ship.pos - core), toward = unit(dest - core);
        V tangent = unit(toward - n * n.Dot(toward));
        if (length(tangent) < .5)
            tangent = V(1, 0, 0);
        dest = core + n * (radius + 40) + tangent * 130;
    }
    // A recovery route can start behind the mouth. Follow a tangent around it
    // until the line of sight to the pad clears the capture sphere.
    double avoid;
    if (system && autoNav && !toGate && hitSphere(ship.pos, dest, gate, throat + .025, avoid)) {
        V n = unit(ship.pos - gate), aim = unit(dest - gate);
        V tangent = unit(aim - n * aim.Dot(n));
        if (length(tangent) < .5)
            tangent = unit(n.Cross(std::abs(n.x) > .9 ? V(0, 1, 0) : V(1, 0, 0)));
        dest = gate + n * (throat + 17) + tangent * 76;
    }
    V d = unit(dest - ship.pos);
    if (autoNav) {
        double s = 1. - exp(-6. * dt);
        ship.yaw = wrap(ship.yaw + wrap(azimuth(d) - ship.yaw) * s);
        ship.pitch += (asin(std::clamp(d.y, -1., 1.)) - ship.pitch) * s;
    }
    double desired = std::min(vmax, 10. + length(dest - ship.pos) * .85);
    velocity += (desired - velocity) * (1. - exp(-dt * 3.2));
    V q = ship.pos + d * velocity * dt;
    flight.attitude = Quaternion::view(ship.yaw, ship.pitch);
    if (orbitContact(ship.pos, q, true))
        return;
    if (length(q - core) < radius + 2)
        q = core + unit(q - core) * (radius + 2);
    if (length(q - core) > 4000 && length(q - core) > length(ship.pos - core))
        q = core + unit(q - core) * std::max(4000., length(ship.pos - core));
    ship.pos = q;
}
void Game::step(const Control& sampled, double dt) {
    const Control idle{};
    const Control& in = relay.connected ? idle : sampled;
    if (relay.mode() != Relay::Manual || relay.connected || relay.fraction < 1. || relay.flash > 0. ||
        relay.bump > 0.) {
        int held = -1;
        if (relay.connected && relay.mode() == Relay::Manual)
            held = sampled.move > .4      ? 2
                   : sampled.move < -.4   ? 3
                   : sampled.strafe > .4  ? 0
                   : sampled.strafe < -.4 ? 1
                                          : -1;
        relay.step(dt, held);
    }
    stepHatch(dt);
    if (!in.wait)
        touchdownHold = false;
    if (lowFlight()) {
        stepVertical(in, dt);
        // Holding time warp through touchdown must not immediately skip
        // 30 seconds per tick of gameplay on the beach. Require release.
        if (in.wait && phase == Phase::Ground)
            touchdownHold = true;
        return;
    }
    if (landingRock()) {
        approachRock(in, dt);
        return;
    }
    if (luna.landed) {
        exploreRock(in, dt);
        return;
    }
    if (entering()) {
        stepEntry(in, dt);
        return;
    }
    if (powered()) {
        stepLaunch(in, dt);
        return;
    }
    released = std::max(0., released - dt);
    if (factory)
        return;
    if (deep()) {
        flash = std::max(0., flash - dt * .86);
        toastTime = std::max(0., toastTime - dt);
        if (freeLook)
            look(in.turn * dt * 1.8, in.tilt * dt * 1.35);
        cruise(in, dt);
        return;
    }
    // Large clock jumps would skip both the docking and the contact surface.
    // On the deck keep steering, hydrostatics and contact at their normal rate.
    const bool fast = in.wait && !touchdownHold && mode == Mode::Foot && !ski.on;
    if ((in.wait && sailing()) || (fast && !site() && (ShuttleBoat::atPier(body.pos) || nearFerry(body.pos)))) {
        Control accelerated = in;
        accelerated.wait = false;
        for (int j = 0; j < 6; ++j)
            step(accelerated, dt);
        return;
    }
    double elapsed = dt * (fast ? 3600. : 1.);
    if (phase == Phase::Space) {
        if (!system && toGate && autoNav && !flight.lunar) {
            pursueGate(true);
            return;
        }
        elapsed = orbitalDelta(in, dt);
        // Resolve a swept conic event before charging either clock. A 2400x
        // warp step can otherwise spend almost 20 s beyond the mouth.
        double gap = (length(ship.pos - gate) - throat) * orbitalScale(system);
        bool firing = flight.plan.armed && flight.plan.continuous && flight.plan.program[0].wait <= 1.e-9;
        // Split warped coast exactly at the atmospheric interface. A shallow
        // orbit can dip below it and rise back above in one display frame.
        if (!system && !flight.martian && !autoNav && !firing && elapsed > 0. &&
            (flight.lunar || length(ship.pos - core) > 18500.))
            elapsed = limitPatch(elapsed);
        if (!system && !flight.lunar && !autoNav && !firing && flight.throttle == 0. && !in.rcs &&
            elapsed > 0.) {
            auto p = orbitState();
            double edge = bodies[home(attractor())].radiusKm + safeHeight(attractor()),
                   mu = gravityKm(attractor());
            if (length(p.r) - edge < elapsed * (length(p.v) + .012 * elapsed) && p.r.Dot(p.v) < 0.) {
                double hit;
                if (interceptHeight(p, mu, edge, elapsed, hit))
                    elapsed = std::min(elapsed, hit + 1.e-7);
            }
        }
        if (system && !flight.lunar && !firing && flight.throttle == 0. && !in.rcs &&
            (!autoNav || flight.approach) &&
            gap < elapsed * (length(flight.velocity) + elapsed * .012) + .0001) {
            double t = 0.;
            V hit;
            if (encounter(orbitState(), system, elapsed, t, hit))
                elapsed = std::min(elapsed, t + 1.e-7);
        }
    }
    double dilation = ratio();
    if (fast && system == 1)
        passBreakers(elapsed);
    proper += elapsed;
    earth += elapsed * dilation;
    if (rain.active() && rainZone())
        rain.update(elapsed);
    stepSatellites(elapsed);
    flash = std::max(0., flash - dt * .86);
    toastTime = std::max(0., toastTime - dt);
    if (phase != Phase::Space || freeLook)
        look((mode == Mode::Car || sailing() || mode == Mode::Drone) ? 0. : in.turn * dt * 1.8,
             in.tilt * dt * 1.35);
    if (mode == Mode::Ship) {
        fly(in, phase == Phase::Space ? elapsed : dt);
        return;
    }
    if (fast) {
        if ((system == 1 && body.pos.y < 4.) || swim.wet > .02) {
            // A 30-second wait step can skip the crest entirely. Move to
            // the same refuge used by the tide planner before advancing.
            if (outpost() && earthPad.y < -1.99) {
                say("海上无法等待   /   E 登船    R 回收");
                return;
            }
            body.pos = system == 1 ? lookout : pad() + V(0., 0., 6.);
            swim = {};
            body.pos.y = floorAt(body.pos);
            vertical = 0.;
            say("已回到高地等待潮水");
        }
        return;
    }
    if (!site()) {
        settleVehicles(dt);
        const auto& ev = work.pilot && mode != Mode::Car ? roadCar : car;
        V speed = mode == Mode::Car ? forward(ev.yaw) * velocity + right(ev.yaw) * motion.lateral : streetSpeed;
        V pace = mode == Mode::Foot
                     ? (forward(body.yaw) * in.move + right(body.yaw) * in.strafe) * (in.sprint ? 7.5 : 4.2)
                     : V{};
        V remote = work.stripped && !work.pilot ? V(1.e6) : ev.pos;
        if (flat(active().pos, initial) < 650. || flat(body.pos, initial) < 650.)
            traffic.update(dt, body.pos, remote, speed, ev.yaw, pace,
                           mode == Mode::Car && (in.move > .02 || in.brake > .02 || velocity > .2));
        traffic.neighbourhood(dt, earth, active().pos, body.pos, remote, speed, ev.yaw, pace);
        patrol.update(dt, earth, active().pos, body.pos, remote);
    }
    // City tours can cover hundreds of kilometres. The idle operator at
    // the trailhead stays powered while driving the trial car remotely.
    if (!freeDrive && (!touring || !roadSeat()))
        charge -= dt * (system ? .28 : .12) * (mode == Mode::Foot && in.sprint ? 2. : 1.);
    if (charge <= 0) {
        command(Command::Recall);
        say("生命维持耗尽   /   已紧急回收");
        return;
    }
    if (mode != Mode::Drone && !paired())
        droneCharge = std::min(100., droneCharge + dt * 3.);
    V startFoot = body.pos, startCar = car.pos;
    groundForces(in, dt);
    if (traffic.fleet.aboard || (freeDrive && work.pilot))
        body = car;
    snowStep(startFoot, startCar, dt);
    if (mode == Mode::Drone)
        flyQuad(in, dt);
    ripples.update(eye(), site(), water, dt);
}
} // namespace tide
