#include "Landscape.h"
#include "Roads.h"
#include "Practice.h"
#include "World.h"
#include <iostream>
#include <map>
#include <set>
#include <future>
#include <chrono>

using namespace tide;
#define CHECK(t)                                                                                               \
    do {                                                                                                       \
        if (!(t)) {                                                                                            \
            std::cerr << __LINE__ << " failed " << #t << "\n";                                                 \
            return 1;                                                                                          \
        }                                                                                                      \
    } while (false)
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    if (argc > 2 && std::string(argv[2]) == "--profile-map") {
        for (V centre : {V{}, townSites().at(0).pos, townSites().at(13).pos, townSites().at(57).pos,
                         townSites().at(755).pos}) {
            for (double r : {3900., 11200., 21900., 21900.}) {
                auto t0 = std::chrono::steady_clock::now();
                auto net = roadNetwork(centre, r);
                auto links = mapLines(net, centre, r, r / 3000.);
                double ms =
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                std::cout << int(centre.x) << " m " << r << " m: " << net.towns.size() << " towns / "
                          << links.size() << " segments in " << ms << " ms\n";
            }
        }
        return 0;
    }
    const auto& towns = townSites();
    CHECK(towns.size() == 7342);
    int measured = 0;
    std::array<int, int(Exterior::Count)> shells{};
    std::array<int, 9> items{};
    std::map<std::string, double> tops;
    for (auto& place : towns) {
        measured += place.city.valid();
        if (place.rank < 12)
            continue;
        auto town = district(int(floor(place.pos.x / townPitch + .5)),
                             int(floor((place.pos.z - townOffset) / townPitch + .5)));
        if (!town.exists() || flat(town.p, place.pos) > 1.)
            continue;
        double highest = 0., total = 0.;
        int sites = 0;
        for (int i = -town.nx; i < town.nx; ++i)
            for (int j = -town.nz; j < town.nz; ++j) {
                auto b = blockPlan(town, i, j);
                auto fs = furnish(town, i, j, b);
                CHECK(fs.count < int(fs.item.size()));
                for (int k = 0; k < fs.count; ++k) {
                    auto& f = fs.item[k];
                    ++items[int(f.kind)];
                    if (f.kind != FixtureKind::Pole)
                        CHECK(f.pos.y >= town.p.y);
                }
                for (int k = 0; k < b.count; ++k) {
                    const auto& lot = b.lots[k];
                    if (!lot.floors)
                        continue;
                    ++shells[int(lot.shell)];
                    auto h = lot.size.y;
                    total += h;
                    ++sites;
                    highest = std::max(highest, h);
                    if (lot.shell != Exterior::Ordinary) {
                        auto top = roofHeight(lot, 0., 0.);
                        CHECK(top > 0. && top <= h + .0001);
                        CHECK(roofHeight(lot, 0., 0., 2.) >= top);
                    }
                }
            }
        tops[place.name] = highest;
        if (place.name == "Shanghai" || place.name == "Paris" || place.name == "New York" ||
            place.name == "Rome")
            std::cout << place.name << "  " << sites << " buildings mean " << total / sites << " m, skyline "
                      << highest << " m\n";
    }
    std::cout << measured << " regional profiles, buildings ";
    for (int n : shells) {
        std::cout << n << " ";
        CHECK(n > 0);
    }
    std::cout << "\n";
    CHECK(measured == 6892 && tops.at("Shanghai") > tops.at("Paris") && tops.at("New York") > tops.at("Rome"));

    auto start = std::chrono::steady_clock::now();
    int setbacks = 0, stairs = 0;
    int verified = 0;
    int viewPoints = 0;
    for (const auto& q : towns) {
        CHECK(flightDistance(q.location, geography(q.pos)) < .01);
        if (q.rank < 12)
            continue;
        int i = int(floor(q.pos.x / townPitch + .5)), j = int(floor((q.pos.z - townOffset) / townPitch + .5));
        auto town = district(i, j);
        ++viewPoints;
        if (town.exists() && town.place >= 0 && flat(town.p, q.pos) < .1) {
            ++verified;
            auto block = blockPlan(town, 0, 0);
            for (int n = 0; n < block.count; ++n) {
                const auto& lot = block.lots[n];
                auto shape = structure(lot);
                for (int k = 1; k < shape.count(); ++k) {
                    auto& a = shape.masses[k - 1];
                    auto& b = shape.masses[k];
                    CHECK(std::abs(a.roof() - b.base.y) < .00001);
                    CHECK(std::abs(a.base.x - b.base.x) + b.size.x * .5 <= a.size.x * .5 + .0001);
                    CHECK(std::abs(a.base.z - b.base.z) + b.size.z * .5 <= a.size.z * .5 + .0001);
                    bool last = k == shape.walls;
                    if (last)
                        ++stairs;
                    else
                        ++setbacks;
                    // A drone should rest directly on a real terrace next to the upper storey.
                    const double dx = b.base.x >= a.base.x ? -.497 : .497;
                    const double dz = b.base.z >= a.base.z ? -.497 : .497;
                    V rim = lot.base + town.u * (a.base.x + a.size.x * dx) +
                            town.v * (a.base.z + a.size.z * dz) + V(0., a.roof(), 0.);
                    CHECK(std::abs(districtSupport(rim) - rim.y) < .001);
                    CHECK(!districtObstacle(rim + V(0., .04, 0.), .0));
                    CHECK(districtObstacle(rim - V(0., .04, 0.), .0));
                    V shaft = lot.base + town.u * b.base.x + town.v * b.base.z + V(0., b.base.y + .06, 0.);
                    CHECK(districtObstacle(shaft, .03));
                    if (last) {
                        shaft.y = lot.base.y + b.roof();
                        CHECK(std::abs(districtSupport(shaft) - shaft.y) < .001);
                    }
                }
            }
        }
    }
    std::cout << setbacks << " setbacks and " << stairs << " service cores probed\n";
    CHECK(setbacks > 210 && stairs > 70);
    CHECK(verified > 50 && verified > viewPoints * .91);
    CHECK(nearbyTowns(groundPoint({-142. * pi / 180., -10. * pi / 180.}), 6000).empty());
    auto set = nearbyTowns({0., 0., 0.}, 8100.);
    std::cout << verified << " out of " << viewPoints << " large city centres. Port region " << set.size()
              << " towns\n";
    CHECK(set.size() >= 9);
    std::array<int, 6> uses{};
    int solids = 0, grades = 0;
    for (auto& t : set) {
        CHECK(roadSample(t.p.x, t.p.z).paved());
        CHECK(std::abs(surfaceHeight(0, t.p.x, t.p.z) - t.p.y) < .01);
        for (int j = -t.nz; j < t.nz; ++j)
            for (int i = -t.nx; i < t.nx; ++i) {
                if (!t.occupied(i, j))
                    continue;
                auto plan = blockPlan(t, i, j);
                CHECK(plan.count <= 8 && plan.count > 0);
                auto fs = furnish(t, i, j, plan);
                for (int k = 0; k < fs.count; ++k) {
                    auto& f = fs.item[k];
                    ++items[int(f.kind)];
                    CHECK(!roadSample(f.pos.x, f.pos.z).paved(-.05));
                    V wall = f.pos + V(0., .64, 0.);
                    if (f.kind == FixtureKind::Stop)
                        wall += t.v * (f.quarter ? -.59 : .59);
                    CHECK(districtObstacle(wall, .07));
                }
                for (int k = 0; k < plan.count; ++k) {
                    auto& lot = plan.lots[k];
                    ++uses[int(lot.use)];
                    if (lot.use == Use::Park)
                        continue;
                    ++solids;
                    CHECK(districtObstacle(lot.base, .1));
                    CHECK(!roadSample(lot.base.x, lot.base.z).paved(1.));
                    V roof = lot.base + V(0., roofHeight(lot, 0., 0.), 0.);
                    CHECK(!districtObstacle(roof + V(0., .2, 0.), lot.shell == Exterior::Ordinary ? .2 : .0));
                    CHECK(std::abs(districtSupport(roof) - roof.y) < .01);
                    for (int side : {-1, 1}) {
                        V corner = lot.base + t.u * (lot.size.x * .5 * side) + t.v * (lot.size.z * .5);
                        CHECK(!roadSample(corner.x, corner.z).paved(1.15));
                        CHECK(std::abs(corner.y - surfaceHeight(0, corner.x, corner.z)) < .25);
                    }
                }
                V p = t.point(t.xStreet(i), t.zStreet(j));
                CHECK(roadSample(p.x, p.z).paved());
                CHECK(!districtObstacle(p, 1.6));
            }
    }
    for (int n : items)
        CHECK(n > 0);
    std::cout << solids << " physical lots, land uses ";
    for (auto n : uses)
        std::cout << n << " ";
    std::cout << "\n";
    auto network = roadNetwork({}, 14150.);
    int routes = 0, turns = 0, steps = 0, misses = 0, blocks = 0;
    double miles = 0.;
    V car{highway(0.), 0., 0.};
    for (auto& t : network.towns) {
        if (flat(t.p, car) > 11700.)
            continue;
        auto guide = planRoad(car, forward(0.), t.p, false);
        if (!guide.active())
            continue;
        ++routes;
        turns += int(guide.turns.size());
        miles += guide.lengths.back();
        CHECK(flat(guide.line.back(), t.p) < .05);
        CHECK(guide.cue(t.p, t.u).arrived);
        CHECK(guide.cue(car, t.u).off < .1);
        for (double s = 0.; s < guide.lengths.back(); s += 6.) {
            ++steps;
            auto q = guide.sample(s);
            auto hint = guide.cue(q, unit(guide.sample(s + 3.) - q));
            if (std::abs(hint.progress - s) > .1) {
                std::cout << "loop " << t.i << "," << t.j << " " << s << " got " << hint.progress << "\n";
            }
            CHECK(std::abs(hint.progress - s) < .1);
            if (!roadSample(q.x, q.z).paved()) {
                if (++misses < 5)
                    std::cout << "gap " << q.x << "," << q.z << "\n";
            }
            if (districtObstacle(q, 1.3)) {
                if (++blocks < 5)
                    std::cout << "blocked " << q.x << "," << q.z << "\n";
            }
        }
    }
    std::cout << routes << " endpoints " << int(miles * .001) << " km " << turns << " turns " << steps
              << " probes " << misses << " gaps " << blocks << " blocks\n";
    CHECK(routes >= 12 && turns >= 20 && !misses && !blocks);
    auto def = planRoad(car, forward(0.), {}, true);
    CHECK(def.active() && def.cue(car, forward(0.)).direction.z < -.5);
    CHECK(def.cue(car, forward(pi)).reverse);
    CHECK(!planRoad(car, forward(0.), V{7.e6, 0., 0.}, false).active());
    for (auto exercise :
         {Exercise::Boulevard, Exercise::Bends, Exercise::FirstLight, Exercise::Causeway, Exercise::EastBank}) {
        // Closed-loop fixture, not a gameplay assist. Motion goes exclusively
        // through the same steering, pedals, tyres, terrain and contacts as play.
        Game vehicle;
        startExercise(vehicle, exercise);
        bool bridge = exercise == Exercise::Causeway || exercise == Exercise::EastBank;
        bool local = !bridge && exercise != Exercise::Boulevard;
        V goal = district(1, -1).p;
        if (local || bridge) {
            std::string name = exercise == Exercise::Bends      ? "Shanghai"
                               : exercise == Exercise::Causeway ? "Hong Kong"
                                                                : "New York";
            for (auto& s : townSites())
                if (s.name == name && s.rank >= 11)
                    goal = s.pos;
            CHECK(flat(goal, vehicle.car.pos) < (bridge ? 3300. : 2400.));
            std::cout << name << "\n";
        }
        auto guide = planRoad(vehicle.car.pos, forward(vehicle.car.yaw), goal, false);
        CHECK(guide.active() && (bridge || guide.turns.size() > 0));
        Control hand;
        double peak = 0., speed = 0., length = 0.;
        int impacts = 0, unpaved = 0;
        bool arrived = false;
        for (int n = 0; n < 120 * 600; ++n) {
            if (n % 6 == 0) {
                auto& car = vehicle.car;
                auto cue = guide.cue(car.pos, forward(car.yaw));
                if (cue.arrived) {
                    std::cout << "Road trip " << length << " m in " << n / 120. << " s, worst lateral " << peak
                              << " m, peak " << speed * 3.6 << " km/h, bends " << guide.turns.size() << "\n";
                    arrived = true;
                    break;
                }
                double v = std::abs(vehicle.velocity);
                double along = cue.progress;
                double look = local ? 3.44 + .369 * v : 5.9 + .54 * v;
                double s = along + look;
                double window = local ? 5.74 : 10.;
                auto before = guide.sample(s - window), after = guide.sample(s + window);
                V target = (before + guide.sample(s) * 2. + after) * .25;
                double aim = azimuth(after - before);
                target += right(aim) * (local ? 1.31 : 2.08);
                double err = wrap(azimuth(target - car.pos) - car.yaw);
                hand.strafe = std::clamp(err * (2.1 + .13 * v), -1., 1.);
                double cap = local ? 10.1 : 18.;
                for (int k = 0; k < 10; ++k) {
                    double s = along + 10. * k;
                    auto p = guide.sample(s);
                    auto a = p - guide.sample(s - 11.), b = guide.sample(s + 11.) - p;
                    double theta = std::abs(wrap(azimuth(b) - azimuth(a)));
                    if (theta > .06)
                        cap = std::min(
                            cap, sqrt((local ? 12.4 : 2.25 * 11.) / theta + 3.2 * std::max(0., 10. * k - 18.)));
                }
                cap = std::min(cap, sqrt(3. * cue.remaining));
                // Respect the queue ahead, including stopped cars at lights.
                for (int m = Traffic::count; m < vehicle.traffic.total(); ++m) {
                    auto other = vehicle.traffic.pose(m);
                    auto rel = other.pos - car.pos;
                    double d = rel.Dot(forward(car.yaw));
                    if (d <= 0. || d >= 75. || std::abs(rel.Dot(right(car.yaw))) > 2.6)
                        continue;
                    double leader = vehicle.traffic.speed(m) * std::max(0., cos(other.yaw - car.yaw));
                    cap = std::min(cap, std::sqrt(leader * leader + 6. * std::max(0., d - 10.)));
                    // Matching speed alone cannot restore a short gap as a
                    // queue decelerates. Only this pedal fixture regulates
                    // headway. Players keep direct control of both pedals.
                    if (d < 14. && leader > .01)
                        cap = std::min(cap, std::max(0., leader + .77 * (d - 10.7)));
                }
                hand.move = cap < .2 ? 0. : std::clamp(.11 + (cap - v) * .5, 0., 1.);
                hand.brake = cap < .2 ? .65 : std::clamp((v - cap - .38) * .26, 0., .68);
                speed = std::max(speed, v);
                peak = std::max(peak, cue.off);
                if (cue.off > 5.) {
                    std::cerr << "off at " << car.pos.x << "," << car.pos.z << " by " << cue.off << " m, " << v
                              << " m/s at " << cue.progress << " m\n";
                    break;
                }
            }
            V p = vehicle.car.pos;
            vehicle.step(hand);
            length += flat(p, vehicle.car.pos);
            impacts += vehicle.water.contacts;
            if (n % 12 == 0 && !roadSample(vehicle.car.pos.x, vehicle.car.pos.z).paved()) {
                if (unpaved < 5)
                    std::cout << "off road " << n << " time " << n * tick << " pos " << vehicle.car.pos.x << " "
                              << vehicle.car.pos.z << " speed " << vehicle.velocity << " along "
                              << guide.cue(vehicle.car.pos, forward(vehicle.car.yaw)).progress << "\n";
                ++unpaved;
            }
        }
        std::cout << "Dynamic contacts " << impacts << " off pavement " << unpaved << "\n";
        CHECK(arrived && length > (local ? 350. : bridge ? 1400. : 4900.) && peak < 5. && !impacts && !unpaved);
    }
    auto links = regionalRoads({}, 8050.);
    int lateral = 0, miss = 0, blocked = 0;
    double path = 0., grade = 0., rough = 0., gap = 0.;
    V worst{};
    for (auto& l : links) {
        double len = flat(l.a, l.b);
        if (l.width >= 5.4)
            continue;
        path += len;
        if (std::abs(l.b.x - l.a.x) > std::abs(l.b.z - l.a.z))
            ++lateral;
        double last = surfaceHeight(0, l.a.x, l.a.z);
        grade = std::max(grade, std::abs(l.b.y - l.a.y) / len);
        for (int k = 1; k <= 5; k++) {
            V p = mix(l.a, l.b, k / 5.);
            double h = surfaceHeight(0, p.x, p.z);
            gap = std::max(gap, std::abs(h - p.y));
            if (double r = std::abs(h - last) * 5. / len; r > rough) {
                rough = r;
                worst = p;
            }
            last = h;
            if (!roadSample(p.x, p.z).paved())
                ++miss;
            if (districtObstacle(p, 1.3))
                ++blocked;
            ++grades;
        }
    }
    std::cout << links.size() << " link segments, " << int(path) << " m off main road, centre probes " << grades
              << ", gap " << gap << " m, miss " << miss << ", blocked " << blocked << ", plan grade " << grade
              << ", actual " << rough << " at " << worst.x << ", " << worst.z << "\n";
    CHECK(path > 11000 && lateral > 120 && !miss && !blocked);
    CHECK(grade < .145 && rough < .175);
    {
        Traffic::Lane testLane;
        testLane.x = 200.;
        testLane.z = 96.;
        testLane.stops[0] = {30., false};
        testLane.stops[1] = {130., true};
        testLane.intersections = 2;
        for (double epoch : {0., 48., 85920.}) {
            testLane.clock = epoch + 4.;
            CHECK(testLane.signalGap(10., 9.) == 120.); // through green, wait across it
            testLane.clock = epoch + 21.;
            CHECK(testLane.signalGap(10., 9.) == 20.);  // amber, can stop
            CHECK(testLane.signalGap(25., 9.) == 105.); // too close, clear junction
            testLane.clock = epoch + 23.;
            CHECK(testLane.signalGap(25., 9.) == 5.); // all-red interval
            testLane.clock = epoch + 24.;
            CHECK(testLane.signalGap(125., 9.) == testLane.lap() - 95.);
        }
        Traffic flow;
        auto t = district(0, 0);
        V remote = t.p + V(0., 0., 140.);
        V stop = t.point(2.824, 27.);
        flow.neighbourhood(0., 0., t.p, stop, remote, {}, 0., {});
        CHECK(flow.localEnd() == Traffic::count + 12);
        double closest = 1.e8, velocity = 0., gap = 1.e8;
        for (int j = 0; j < 1800; ++j) {
            flow.neighbourhood(.1, j * .1, t.p, stop, remote, {}, 0., {});
            for (int i = Traffic::count; i < flow.localEnd(); ++i) {
                auto car = flow.pose(i);
                auto r = roadSample(car.pos.x, car.pos.z);
                CHECK(r.paved() && !districtObstacle(car.pos, 1.18));
                closest = std::min(closest, flat(car.pos, stop));
                velocity = std::max(velocity, flow.speed(i));
                for (int k = i + 1; k < flow.localEnd(); ++k)
                    gap = std::min(gap, flat(car.pos, flow.pose(k).pos));
            }
        }
        std::cout << "City crews, 180 s, top speed " << velocity << " m/s, pedestrian " << closest
                  << " m, centres " << gap << " m\n";
        CHECK(closest > 2.65 && closest < 8. && gap > 2.56 && velocity > 5.);
        auto q = flow.pose(Traffic::count);
        V p = q.pos + right(q.yaw) * 1.3, v = -right(q.yaw) * 6.7;
        double contact = flow.contact(p, q.yaw, .95, 2.1, 1.64, 1680., v);
        CHECK(contact > 6. && flat(p, q.pos) > 1.93);
        flow.neighbourhood(.1, 181., initial, initial, remote, {}, 0., {});
        CHECK(flow.total() == Traffic::count);
    }
    auto inspect = [](int begin, int end, int sign) {
        double sum = 0.;
        for (int n = begin; n != end; n += sign) {
            double x = townPitch * (n % 17 - .5) + .42, z = townOffset + townPitch * (n / 17 - .5);
            sum += surfaceHeight(0, x, z) + roadSample(x, z).width;
        }
        return sum;
    };
    auto a = std::async(std::launch::async, inspect, 0, 272, 1);
    auto b = std::async(std::launch::async, inspect, 271, -1, -1);
    CHECK(std::abs(a.get() - b.get()) < .00001);
    std::cout << "Thread order reproducible in "
              << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count()
              << " ms\n";
}
