#include "World.h"
#include <chrono>
#include <iostream>
#include <set>
#include <fstream>
using namespace tide;
#define TEST(q)                                                                                                \
    do {                                                                                                       \
        if (!(q)) {                                                                                            \
            std::cerr << __LINE__ << " failed: " << #q << "\n";                                                \
            return 1;                                                                                          \
        }                                                                                                      \
    } while (0)
void run(Game& g, double time, Control c = {}) {
    for (int i = 0; i < int(time / tick); ++i)
        g.step(c);
}
int main(int argc, char** argv) {
    TEST(argc > 1);
    loadLunarStates(argv[1]);
    Game road;
    auto bill = road.inspect(scanEV);
    TEST(std::abs(bill.bill.mass() - roadMass) < 1.e-8 && bill.litres == 370.);
    road.body.pos = road.car.pos + V(1.7, 0., 0.);
    TEST(road.reclaim(scanEV) && !road.reclaim(scanEV));
    TEST(road.work.store.kg == bill.bill.kg && road.work.stripped);
    std::cout << "EV " << bill.litres << " L / " << bill.bill.mass() << " kg: ";
    for (int k = 0; k < Elements; k++)
        std::cout << symbol[k] << " " << bill.bill.kg[k] << " ";
    std::cout << "\n";
    for (int i = 0; i < int(nodes.size()); i++) {
        Game sample;
        auto& n = nodes[i];
        if (!(n.size.x > 0. && n.size.y > 0. && n.size.z > 0.)) {
            std::cerr << "Empty donor " << i << " at " << n.pos.x << ", " << n.pos.z << "\n";
            return 1;
        }
        if (i == 2)
            TEST(length(n.size - roadSize()) < 1.e-12);
        V edge = n.centre() + right(n.yaw) * (.5 * n.size.x + .42);
        TEST(std::abs(n.distance(edge) - .42) < 1.e-7);
        TEST(!n.blocks(edge, .34, .3) && n.blocks(edge, .45, .3));
        TEST(!n.blocks(n.centre() + V(0., n.size.y * .5 + .05, 0.), .3, .5));
        sample.body.pos = {edge.x, n.pos.y, edge.z};
        auto scan = sample.inspect(scanDonor - i);
        TEST(donorMask(n.centre(), 0) & (1u << i));
        TEST(!(donorMask(n.centre(), 1u << i) & (1u << i)));
        TEST(blockedByDonor(n.centre(), .32, .24, 0));
        TEST(!blockedByDonor(n.centre(), .32, .24, 1u << i));
        if (n.roadRatio > 0.) {
            TEST(std::abs(n.litres() - 370. * n.roadRatio) < 1.e-8);
            TEST(std::abs(n.yield().mass() - roadMass * n.roadRatio) < 1.e-7);
        }
        if (n.pos.y > 10.) {
            Game drone;
            drone.stage = 2;
            drone.command(Command::Drone);
            drone.drone.pos = n.centre() + V(0., 1.64, 0.);
            drone.quad.start(drone.drone);
            TEST(drone.interact().type == Target::Node && drone.interact().id == i);
            TEST(std::abs(drone.floorAt(drone.drone.pos) - n.pos.y - n.base - n.size.y) < 1.e-6);
            drone.command(Command::Use);
            TEST(drone.work.store.kg == n.yield().kg);
            TEST(drone.floorAt(drone.drone.pos) < n.pos.y + .15);
        }
        TEST(scan.bill.kg == n.yield().kg && scan.litres == n.litres() && length(scan.size - n.size) < 1.e-8);
        TEST(sample.reclaim(scanDonor - i) && !sample.reclaim(scanDonor - i));
        TEST(sample.work.store.kg == scan.bill.kg);
    }
    Random probe{1175};
    for (int j = 0; j < 52000; ++j) {
        int donor = j % donorCount;
        V check = nodes[donor].centre() + V(probe.range(-5., 5.), probe.range(-3., 3.), probe.range(-5., 5.));
        double radius = probe.range(.02, 1.2);
        uint32_t taken = uint32_t(probe.next() * (allDonors + 1u));
        bool hit = false;
        for (int k = 0; k < donorCount; ++k)
            if (!(taken & (1u << k)) && nodes[k].blocks(check, radius, .87))
                hit = true;
        TEST(blockedByDonor(check, radius, .87, taken) == hit);
    }
    Workshop w;
    for (int f = 0; f < int(Feed::End); ++f)
        TEST(std::abs(material(Feed(f), 2.3).mass() - 2.3 * feeds[f].density) < 1.e-8);
    for (bool heavy : {false, true})
        TEST(std::abs(plans[2].bill().mass() + plans[3].bill().mass() + plans[4].bill(heavy).mass() - 12600.) <
             1.e-8);
    for (auto& n : nodes)
        w.store.add(n.yield());
    Matter total = w.store;
    for (int n = 0; n < 5000; n++) {
        Order a;
        a.product = n % 3;
        a.feed = Feed(n % printable);
        a.scale = .25 + .05 * (n % 7);
        auto bill = w.recipe(a).bill;
        TEST(bill.mass() > 0.);
        if (w.store.take(bill))
            w.store.add(bill);
    }
    for (int k = 0; k < Elements; ++k)
        TEST(std::abs(w.store.kg[k] - total.kg[k]) < 1.e-7);
    Game g;
    Order a;
    TEST(!g.print(a) && g.work.pieces.empty() && g.work.store.mass() == 0.);
    g.work.store = components(3500., 870.);
    g.stage = 5;
    g.body = {{0., 0., 12.}, 0., -.14};
    total = g.work.store;
    a.product = Rover;
    TEST(g.print(a));
    a.product = Collector;
    a.socket = Roof;
    a.parent = 1;
    TEST(g.print(a));
    TEST(!g.print(a));
    TEST(!g.dismantle(1));
    double sum = g.work.store.mass() + g.work.pieces[0].mass();
    TEST(std::abs(sum - total.mass()) < 1.e-7);
    std::cout << "Sun altitude at port " << asin(g.localLight().y) * 180. / pi << " deg, panel flux "
              << g.panelFlux(*g.work.find(2), g.localLight()) << "\n";
    g.charge = 40;
    run(g, 1.);
    TEST(g.charge > 41. && g.work.find(1)->load > 0.);
    g.command(Command::Car);
    TEST(g.work.pilot == 1 && g.mode == Mode::Car);
    Control drive;
    drive.move = 1;
    run(g, 1.20, drive);
    TEST(g.car.pos.z < 7.);
    TEST(flat(g.work.find(1)->p, g.work.find(2)->p) < .001);
    auto temp = std::filesystem::path("workshop.test");
    g.taken = allDonors;
    TEST(g.save(temp));
    Game copy;
    TEST(copy.load(temp) && copy.taken == allDonors && copy.work.pilot == 1 &&
         copy.work.find(1)->load == g.work.find(1)->load);
    std::filesystem::remove(temp);
    g.body.pos = g.car.pos + V(3., 0., 0.);
    g.command(Command::Car);
    TEST(g.dismantle(2) && g.dismantle(1) && !g.dismantle(1));
    for (int k = 0; k < Elements; ++k)
        TEST(std::abs(g.work.store.kg[k] - total.kg[k]) < 1.e-7);
    g.body = {pads[0] + V(0., 0., 6.)};
    a = {};
    a.product = Plate;
    a.feed = Feed::Steel;
    a.socket = Hull;
    double dryDv = g.flight.budget(false);
    TEST(g.print(a) && g.flight.cargo > 100. && g.flight.budget(false) < dryDv);
    g.board();
    run(g, 6.2);
    TEST(g.orbit() && g.flight.cargo > 100.);
    g.system = 2;
    g.dock();
    TEST(g.work.find(3)->site == 2 && g.dismantle(3) && g.flight.cargo == 0.);
    a = {};
    a.product = Rover;
    TEST(g.print(a));
    g.command(Command::Car);
    run(g, 2., drive);
    TEST(g.work.pilot != 0 && g.car.pos.z > 1.);
    auto swimmer = [&](double time) {
        Game wave;
        wave.stage = 5;
        wave.system = 1;
        wave.dock();
        wave.earth = time * wave.ratio();
        wave.proper = time;
        wave.work.store = components(5000., 1666.);
        wave.body = {{0., 0., 102.}, pi};
        wave.body.pos.y = wave.waterAt(wave.body.pos) - 1.3;
        return wave;
    };
    Game sea = swimmer(4.);
    a = {};
    a.feed = Feed::Foam;
    TEST(sea.print(a));
    sea.body.pos.x = 5.;
    a.feed = Feed::Steel;
    TEST(sea.print(a));
    sea.body.pos.x = 15.;
    run(sea, 9.);
    auto& buoy = *sea.work.find(1);
    auto& iron = *sea.work.find(2);
    double aDepth = sea.waterAt(buoy.p) - buoy.p.y, bDepth = sea.waterAt(iron.p) - iron.p.y;
    std::cout << "Identical 263.34 L floats: foam " << buoy.kg << " kg, centre depth " << aDepth << " m, steel "
              << iron.kg << " kg, depth " << bDepth << " m after 9 s\n";
    TEST(aDepth < .45 && bDepth > 10. && bDepth > aDepth + 9. && buoy.wet < .6);
    TEST(sea.swim.wet > .1 && sea.swim.air > 22.);
    Game surf = swimmer(46.);
    surf.body = {{1., 0., 31.}, pi};
    surf.body.pos.y = surf.floorAt(surf.body.pos);
    a.feed = Feed::Foam;
    TEST(surf.print(a));
    auto& obj = *surf.work.find(1);
    double z = obj.p.z, before = surf.body.pos.z;
    double surge = 0., spray = 0., maxWet = 0.;
    for (int i = 0; i < 1050; i++) {
        surf.step({});
        surge = std::max(surge, length(surf.swim.v));
        maxWet = std::max(maxWet, surf.swim.wet);
        spray = std::max(spray, surf.swim.splash);
    }
    std::cout << "Breaker moved player " << before - surf.body.pos.z << " m and float " << z - obj.p.z
              << " m, peak swimmer speed " << surge << " m/s\n";
    TEST(surge > 1. && maxWet > .4 && spray > 0. && before - surf.body.pos.z > 1. && z - obj.p.z > 1.);
    g = Game{};
    g.body.pos = {-92., -2., 109.};
    g.collect();
    double gained = g.work.store.mass();
    g.collect();
    TEST(gained > 0. && g.work.store.mass() == gained);
    g.body.pos.x -= 3.1;
    g.collect();
    TEST(g.work.store.mass() > gained);
    Neighbours hash;
    Random random{582203};
    for (int i = 0; i < 2400; i++) {
        V p(random.range(-125, 125), random.range(-2, 5), random.range(-125, 125));
        V e(random.range(.05, 3.), random.range(.12, 3.), random.range(.1, 3.));
        hash.add(i, p, p + V(.05, .04, -.23), e);
    }
    auto start = std::chrono::high_resolution_clock::now();
    hash.resolve();
    auto mid = std::chrono::high_resolution_clock::now();
    std::set<std::pair<int, int>> pairs;
    for (auto p : hash.pairs)
        TEST(pairs.emplace(p.a, p.b).second);
    int checks = hash.candidates;
    hash.pairs.clear();
    auto slow = std::chrono::high_resolution_clock::now();
    for (size_t i = 1; i < hash.proxies.size(); ++i)
        for (size_t j = 0; j < i; ++j)
            hash.test(hash.proxies[j], hash.proxies[i]);
    auto stop = std::chrono::high_resolution_clock::now();
    TEST(hash.pairs.size() == pairs.size());
    for (auto p : hash.pairs)
        TEST(pairs.erase({p.a, p.b}) == 1);
    TEST(pairs.empty() && checks < 20000);
    std::cout << "Swept AABB 2400, " << checks << " / " << hash.candidates - checks << " tests, "
              << hash.pairs.size() << " pairs, no misses, hash "
              << std::chrono::duration<double, std::milli>(mid - start).count() << " ms, brute "
              << std::chrono::duration<double, std::milli>(stop - slow).count() << " ms\n";
    return 0;
}
