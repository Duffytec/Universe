#include "Intercity.h"
#include "Landscape.h"
#include "Practice.h"
#include "Viaduct.h"
#include <chrono>
#include <iostream>
#include <map>
#include <set>
using namespace tide;

namespace {
void check(bool ok, const char* text) {
    if (!ok) {
        std::cerr << text << "\n";
        std::exit(1);
    }
}
bool inRange(const RoadArc& a, V p) {
    for (size_t i = 1; i < a.path.size(); ++i) {
        V d = a.path[i] - a.path[i - 1], delta = p - a.path[i - 1];
        d.y = delta.y = 0.;
        double t = saturate(delta.Dot(d) / std::max(1.e-8, d.Dot(d)));
        if ((delta - d * t).GetSquaredLength() <= 3000. * 3000.)
            return true;
    }
    return false;
}
void network(bool full) {
    std::set<uint64_t> links;
    size_t cities = 0, probes = 0;
    double km = 0., correction = 0., grade = 0., worst = 0.;
    Game g;
    for (const auto& place : townSites()) {
        if (place.rank < 11)
            continue;
        if (++cities % 47 && !full && place.name != "Yangquan" && place.name != "Haifa" &&
            place.name != "Chongqing" && place.name != "Hong Kong" && place.name != "Braga")
            continue;
        auto net = roadNetwork(place.pos, 4010.);
        for (const auto& a : net.routes) {
            if (a.width > 5. || !inRange(a, place.pos))
                continue;
            uint64_t id = (uint64_t(net.towns[a.a].seed) << 32) + net.towns[a.b].seed;
            if (!links.insert(id).second)
                continue;
            auto line = ServiceRoute::make(net, a);
            check(line && line->entries.size() == 2 && line->lap > 250., "missing connection or turn");
            check(length(line->at(.02).pos - line->at(.02 - line->lap).pos) < 1.e-6, "discontinuous seam");
            int count = int(ceil(line->lap / 4.82));
            double ds = line->lap / count;
            V last = line->seated(-ds).pos;
            km += line->lap * .001;
            for (int k = 0; k < count; ++k) {
                double cap;
                auto state = line->at(k * ds, &cap);
                V p = state.pos;
                p.y = roadLevel(p);
                grade = std::max(grade, std::abs(p.y - last.y) / ds);
                correction = std::max(correction, std::abs(p.y - state.pos.y));
                worst = std::max(worst, std::abs(g.floorAt(p) - p.y));
                ++probes;
                if (!roadSample(p).paved() || districtObstacle(p, 1.26) || worst > .18 || correction > 2. ||
                    grade > .123 || !(cap > 1. && cap <= 21.)) {
                    std::cerr << place.name << " link " << id << " at " << k * ds << " of " << line->lap
                              << " m\n";
                    check(false, "grade, clearance, support, road paint or speed cap");
                }
                last = p;
            }
        }
    }
    std::cout << links.size() << " connections, " << km << " km, " << probes << " wheel samples, peak grade "
              << grade << " correction " << correction << " m, support error " << worst << " m\n";
    check(links.size() > (full ? 5000u : 75u), "no representative links");
}
// Compare the rendered body envelope on both axes of each vehicle.
double overlap(Pilot a, Pilot b) {
    V d = b.pos - a.pos;
    if (d.GetSquaredLength() > 32. || abs(d.y) > 1.8)
        return -90.;
    auto f = forward(a.yaw), r = right(a.yaw), g = forward(b.yaw), s = right(b.yaw);
    double depth = 1e12;
    for (auto axis : {f, r, g, s}) {
        depth = std::min(depth, 2.25 * (abs(axis.Dot(f)) + abs(axis.Dot(g))) +
                                    .991 * (abs(axis.Dot(r)) + abs(axis.Dot(s))) - abs(axis.Dot(d)));
    }
    return depth;
}

void queues(bool full) {
    V far(1.e7, 0., 1.e7);
    double longest = 0.;
    size_t views = 0, visits = 0;
    for (auto exercise : {Exercise::Causeway, Exercise::EastBank, Exercise::Gorge, Exercise::Escarpment,
                          Exercise::FirstLight}) {
        Game g;
        startExercise(g, exercise);
        auto path = g.traffic.services[0];
        check(path && path->entries.size() == 2, "missing warm route");
        for (int phase = 0; phase < (full ? 8 : 1); ++phase)
            for (int j = 0; j < 3; ++j) {
                V eye = j ? path->entries[j - 1].centre : g.active().pos;
                Traffic traffic;
                std::map<uint32_t, int> waiting;
                std::array<Pilot, Traffic::capacity> pilot;
                double speed = 0.;
                int seen = 0;
                for (int step = 0; step < (full ? 3300 : 1060); ++step) {
                    double t = step * .1 + phase * 39.317;
                    traffic.neighbourhood(.1, g.earth + t, eye, far, far, {}, 0., {});
                    check(traffic.total() <= Traffic::capacity, "over traffic budget");
                    for (int k = Traffic::count; k < traffic.total(); ++k)
                        pilot[k] = traffic.pose(k);
                    for (int k = traffic.localEnd(); k < traffic.total(); ++k) {
                        auto p = pilot[k].pos;
                        if (flat(eye, p) > 390.)
                            continue;
                        double v = traffic.speed(k);
                        ++seen;
                        speed += v;
                        int& timer = waiting[traffic.identity(k)];
                        timer = v < .05 ? timer + 1 : 0;
                        longest = std::max(longest, timer * .1);
                        check(v >= 0. && v <= 22.6 && timer < 600, "stalled queue or invalid speed");
                        if (step % 8 == 0)
                            check(roadSample(p).paved() && std::abs(g.floorAt(p) - p.y) < .17,
                                  "traffic off road");
                        for (int n = Traffic::count; n < k; ++n)
                            if (overlap(pilot[k], pilot[n]) > .06) {
                                std::cerr << "collision exercise " << int(exercise) << " observer " << j
                                          << " at " << t << " s " << k << " vs " << n << "\n";
                                check(false, "traffic overlap");
                            }
                    }
                }
                check(seen > 200 && speed / seen > 3.2 && waiting.size() >= 5, "empty or jammed service");
                ++views;
                visits += seen;
            }
    }
    std::cout << views << " traffic views, " << visits << " active samples, longest stop " << longest << " s\n";
}

void layers() {
    const V centres[] = {
        {923517.180353, 800.343241, -576503.325143},   {4981567.657727, 139.644527, -6202325.781116},
        {9583746.035038, 265.496924, -4239056.896075}, {8077772.783589, 714.193236, -5799909.054667},
        {9269864.255072, 176.026691, -5225029.210861}, {13798092.047338, 564.719004, 6628153.941168}};
    int passed = 0, piles = 0;
    double slope = 0., jump = 0.;
    for (auto p : centres) {
        // A one-metre change on the cut slope (not the roadway) used to
        // exceed 20 m when the nearest road changed at the crossing.
        for (int z = -133; z <= 133; z += 2)
            for (int x = -133; x <= 133; x += 2) {
                double h = earthFloor(p.x + x, p.z + z);
                slope = std::max({slope, std::abs(h - earthFloor(p.x + x + 1., p.z + z)),
                                  std::abs(h - earthFloor(p.x + x, p.z + z + 1.))});
            }
        for (auto& bridge : nearbyBridges(p, 128.))
            if (bridge.pier()) {
                ++piles;
                for (int side : {-1, 1}) {
                    V toe = bridge.pile(side);
                    check(toe.y - bridge.depth <= earthFloor(toe.x, toe.z) - 1., "ungrounded bridge footing");
                }
            }
        int both = 0;
        auto net = roadNetwork(p, 410.);
        for (auto& arc : net.routes) {
            bool crossing = false;
            for (size_t j = 1; j < arc.path.size(); ++j) {
                V a = arc.path[j - 1], d = arc.path[j] - a;
                d.y = 0.;
                if (flat(a + d * saturate((p - a).Dot(d) / d.Dot(d)), p) < .01)
                    crossing = true;
            }
            if (!crossing)
                continue;
            auto route = ServiceRoute::make(net, arc);
            if (!route)
                continue;
            double along = 0., best = 100.;
            for (auto& knot : route->nodes)
                if (flat(p, knot.p) < best) {
                    best = flat(p, knot.p);
                    along = knot.s;
                }
            if (best > 23.)
                continue;
            Game vehicle;
            startExercise(vehicle, Exercise::Causeway);
            vehicle.car = route->seated(along - 36.);
            vehicle.body = vehicle.car;
            vehicle.traffic = Traffic{};
            double travelled = 0.;
            int collisions = 0, off = 0, steps = 0;
            double dev = 0.;
            for (; steps < 120 * 23 && travelled < 72.; steps++) {
                auto& car = vehicle.car;
                V aim = route->at(along - 36. + travelled + 6.).pos;
                double err = wrap(azimuth(aim - car.pos) - car.yaw);
                Control hand;
                hand.strafe = std::clamp(err * 3.65, -1., 1.);
                hand.move = std::clamp((10. - vehicle.velocity) * .43, 0., 1.);
                hand.brake = std::clamp((vehicle.velocity - 10.2) * .32, 0., .56);
                auto before = car.pos;
                vehicle.step(hand);
                travelled += length(car.pos - before);
                jump = std::max(jump, std::abs(car.pos.y - before.y));
                dev = std::max(dev, length(car.pos - route->seated(along - 36. + travelled).pos));
                collisions += vehicle.water.contacts;
                off += !roadSample(car.pos).paved();
            }
            if (travelled >= 72. && !off && !collisions && dev < 1.5)
                ++passed;
            ++both;
        }
        check(both == 2, "missing level");
    }
    check(passed == 12 && piles > 19 && slope < 3.7 && jump < .09, "underpass, cutting or deck failure");
    std::cout << passed << " ascents/underpasses, " << piles << " supports, steepest bank " << slope
              << ", largest vertical step " << jump << "\n";
}
void controls() {
    Game g;
    startExercise(g, Exercise::Causeway);
    V far(1.e7, 0., 1.e7);
    Traffic fleet;
    auto path = g.traffic.services[0];
    check(bool(path), "no coastal link");
    // An isolated car approaching a stopped walker on the open road.
    double s = 165.;
    auto eye = path->seated(s);
    auto walker = path->seated(s + 54.).pos;
    fleet.services[0] = path;
    fleet.seen = fleet.serviceCentre = eye.pos;
    fleet.cruising = 1;
    auto& car = fleet.motors[0];
    car = {{s, 14.6, 0.}, path, eye, 8725u};
    double closest = 1.e8, low = 1.e8;
    for (int k = 0; k < 160; ++k) {
        fleet.neighbourhood(.1, g.earth + k * .1, eye.pos, k < 91 ? walker : far, far, {}, 0., {});
        check(car.token == 8725u, "lost nearby vehicle");
        if (k < 91) {
            closest = std::min(closest, flat(walker, car.station.pos));
            low = std::min(low, car.motion.speed);
        }
    }
    std::cout << "Walker separation " << closest << " m stopped at " << low << " m/s, resumed "
              << car.motion.speed << " m/s\n";
    check(closest > 2.95 && closest < 8. && low < .12 && car.motion.speed > 5., "brake and resume");
    auto p = car.station;
    V front = p.pos + forward(p.yaw) * 2.54, stationary{};
    V above = front + V(0., 6., 0.);
    check(fleet.contact(above, p.yaw, .4, .5, 1.7, 75., stationary) == 0., "vertical separation");
    check(fleet.contact(front, p.yaw, .4, .5, 1.7, 75., stationary) > 3. && length(stationary) > 1.,
          "missing impact response");
    // A local refresh and value-copy must retain the car and its state.
    auto copy = fleet;
    auto id = car.token;
    auto old = car.motion.arcLength;
    fleet.neighbourhood(0., g.earth + 16., p.pos + V(200., 0., 0.), far, far, {}, 0., {});
    check(fleet.motors[0].token == id && fleet.motors[0].motion.arcLength == old, "reset on page change");
    fleet.neighbourhood(.1, g.earth + 16.1, V(1.e7, 1.e5, 1.e7), far, far, {}, 0., {});
    check(!fleet.cruising && !fleet.services[0] && copy.motors[0].token == id && copy.motors[0].path == path,
          "traffic outside horizon or invalid copy");
    auto idTime = std::chrono::steady_clock::now().time_since_epoch().count();
    auto save =
        std::filesystem::temp_directory_path() / ("far_tide_intercity_" + std::to_string(idTime) + ".save");
    Game restored;
    check(g.save(save) && restored.load(save) && restored.traffic.cruising == g.traffic.cruising &&
              restored.traffic.cruising > 0,
          "restore near moving road");
    std::filesystem::remove(save);
}
} // namespace
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    bool full = argc > 2 && std::string(argv[2]) == "--all";
    controls();
    layers();
    queues(full);
    network(full);
}
