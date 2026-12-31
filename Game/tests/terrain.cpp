#include "Landscape.h"
#include "World.h"
#include <iostream>
#include <unordered_set>
#include <chrono>
using namespace tide;
#define TEST(q)                                                                                                \
    do {                                                                                                       \
        if (!(q)) {                                                                                            \
            std::cerr << __LINE__ << " failed: " << #q << "\n";                                                \
            return 1;                                                                                          \
        }                                                                                                      \
    } while (0)
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::path("Game/data"));
    int rw = 0, rh = 0;
    auto values = elevationData(rw, rh);
    TEST(values && rw == 4320 && rh == 2160);
    uint64_t total = 0, moment = 0;
    for (int i = 0; i < rw * rh; ++i) {
        total += values[i];
        moment += uint64_t(i + 1) * values[i];
    }
    TEST(total == 906345088 && moment == 4236233303209137ull);
    // Check orientation and indexing, including variable-length runs on both
    // sides of the 180-degree line and the first / last row.
    uint64_t sum = 0, weighted = 0;
    for (int j = 0; j < 2560; ++j)
        for (int i = 0; i < 5120; ++i) {
            int c = landClass({((i + .5) / 5120. - .5) * 2. * pi, (.5 - (j + .5) / 2560.) * pi});
            sum += c;
            weighted += uint64_t(1 + i + j * 5120) * c;
        }
    TEST(sum == 47553389 && weighted == 345690474429400ull);
    sum = weighted = 0;
    for (int j = 0; j < 1800; ++j)
        for (int i = 0; i < 3600; ++i) {
            int c = climateClass({((i + .5) / 3600. - .5) * 2. * pi, (.5 - (j + .5) / 1800.) * pi});
            sum += c;
            weighted += uint64_t(1 + i + j * 3600) * c;
        }
    TEST(sum == 43227163 && weighted == 148575620847407ull);
    TEST(climateClass({pi, .275}) == climateClass({-pi, .275}));
    auto zone = [](double lon, double lat) { return climateClass({lon * pi / 180., lat * pi / 180.}); };
    TEST(zone(31.25, 30.15) == 4 && zone(-60.05, -4.05) == 1 && zone(121.45, 31.25) == 14);
    TEST(zone(2.35, 48.85) == 15 && zone(37.65, 55.75) == 26 && zone(86.95, 27.95) == 30);
    std::cout << "Climate classes 6,480,000 probes, desert to ice cap\n";
    auto bioregion = [](double lon, double lat) {
        auto p = groundPoint({lon * pi / 180., lat * pi / 180.});
        return regionAt(p.x, p.z);
    };
    auto dry = bioregion(14., 24.), rainy = bioregion(-60., -4.), plains = bioregion(-98., 41.);
    std::cout << "MODIS 13,107,200 probes, Sahara aridity " << dry.dryness << ", Amazon canopy " << rainy.forest
              << ", Nebraska farms " << plains.crops << "\n";
    TEST(dry.dryness > .68 && rainy.forest > .85 && rainy.dryness < .13 && plains.crops > .74);
    TEST(bioregion(121.5, 31.23).urban > .5);
    TEST(bioregion(31.25, 30.15).surfaceDryness() > .53);
    TEST(rainy.surfaceDryness() < .13);
    TEST(landClass({pi, .275}) == landClass({-pi, .275}));
    Random rng{9328501};
    double err = 0.;
    for (int j = 0; j < 12000; ++j) {
        Geo start{rng.range(-pi, pi), rng.range(-1.57, 1.57)};
        auto dest = groundPoint(start);
        double back = flightDistance(start, geography(dest));
        err = std::max(err, back);
        TEST(back < .001 && std::isfinite(gridNorth(dest)));
    }
    TEST(relief({-pi, .25}) == relief({pi, .25}));
    Geo himalaya{86.925 * pi / 180., 27.988 * pi / 180.}, pacific{-142. * pi / 180., -10. * pi / 180.};
    TEST(relief(himalaya) > 5000. && relief(pacific) < -2500.);
    std::cout << "Geo roundtrip maximum " << err << " m, Himalaya " << relief(himalaya) << " m, Pacific "
              << relief(pacific) << " m\n";
    size_t peak = 0, checks = 0;
    for (int test = 0; test < 340; ++test) {
        V player(round(rng.range(-420000., 420000.) / 8) * 8, 0., round(rng.range(-420000., 420000.) / 8) * 8.);
        auto tiles = Landscape::cover(player);
        TEST(Landscape::cover(player, false).size() < tiles.size());
        for (int step = 2; step <= 512; step *= 2)
            TEST(std::any_of(tiles.begin(), tiles.end(), [&](auto k) { return k.step == step; }));
        TEST(tiles.size() < Landscape::capacity);
        peak = std::max(peak, tiles.size());
        std::unordered_set<uint64_t> set;
        for (auto k : tiles)
            TEST(set.insert(k.tag()).second);
        for (int j = 0; j < 70; ++j) {
            double range = j < 35 ? 2140. : 21000.;
            V p = player + V(rng.range(-range, range), 0., rng.range(-range, range));
            int overlap = 0;
            for (auto k : tiles) {
                int width = k.step * Landscape::edge;
                if (p.x >= k.x && p.z >= k.z && p.x < k.x + width && p.z < k.z + width)
                    ++overlap;
            }
            TEST(overlap == 1);
            ++checks;
        }
    }
    Landscape f;
    int generated = 0;
    auto upload = [&](int slot, const Landscape::Pixels& image) { ++generated; };
    auto start = std::chrono::steady_clock::now();
    f.update(initial, upload);
    auto initialTime =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    int warm = generated;
    for (int i = 0; i < 1200; ++i)
        f.update(initial, upload);
    TEST(generated == warm);
    for (int i = 0; i < 42; ++i) {
        V o{-971. + i * 120., 0., -1402. + i * 86.};
        f.update(o, upload);
        TEST(f.active.size() <= Landscape::capacity && f.cache.size() == Landscape::capacity);
    }
    std::cout << checks << " world probes, peak " << peak << "/" << Landscape::capacity << " patches, " << warm
              << " warmup in " << initialTime << " ms, zero uploads on 1200 stationary updates\n";
    Game g;
    g.stage = 5;
    g.command(Command::Car);
    Control c;
    c.move = 1.;
    c.sprint = true;
    double peakY = 0., startZ = g.car.pos.z;
    for (int i = 0; i < 120 * 440; ++i) {
        double z = g.car.pos.z;
        // Run the same continuous road at 120 km/h. The test driver must
        // now modulate the pedal since the old motor speed limiter is gone.
        c.move = saturate((34. - g.velocity) * .38);
        c.brake = saturate((g.velocity - 34.5) * .22);
        double target = azimuth(V(highway(z - 12.) - g.car.pos.x, 0., -12.));
        c.strafe = std::clamp(wrap(target - g.car.yaw) * 9., -1., 1.);
        g.step(c);
        if (i > 120 && i % 240 == 0) {
            if (flat(g.car.pos, {highway(z), 0, z}) > 3. || startZ - z < (i == 240 ? 9. : 14.)) {
                std::cerr << "Blocked at " << g.car.pos.x << ", " << z << " y " << g.car.pos.y << " desired x "
                          << highway(z) << "\n";
                return 1;
            }
            startZ = z;
        }
        TEST(std::isfinite(g.car.pos.y) && g.car.pos.y >= g.floorAt(g.car.pos) - .00001);
        peakY = std::max(peakY, g.car.pos.y);
    }
    std::cout << "Driven " << -g.car.pos.z << " m from port, road elevation up to " << peakY << " m\n";
    TEST(g.car.pos.z < -11000. && peakY > 17.);
    auto file = std::filesystem::path("open-terrain.sav");
    Game back;
    TEST(g.save(file) && back.load(file));
    std::filesystem::remove(file);
    TEST(length(back.car.pos - g.car.pos) < 1.e-7);
    g.command(Command::Car);
    g.command(Command::Drone);
    Control rise;
    rise.lift = 1.;
    for (int i = 0; i < 120 * 17; ++i)
        g.step(rise);
    c.strafe = c.brake = 0.;
    c.move = 1.;
    auto launchZ = g.drone.pos.z;
    for (int i = 0; i < 120 * 84; ++i)
        g.step(c);
    double range = launchZ - g.drone.pos.z;
    std::cout << "X2 ground range in 84 s " << range << " m, terminal " << -g.quad.velocity.z << " m/s\n";
    TEST(range > 830. && range < 984. && g.drone.pos.y > g.floorAt(g.drone.pos));
    TEST(-g.quad.velocity.z > 10.3 && -g.quad.velocity.z < 11.9);
    Game foot;
    foot.body = {{14., 0., -82.}, 0.};
    c.strafe = 0.;
    for (int i = 0; i < 120 * 77; ++i)
        foot.step(c);
    TEST(foot.body.pos.z < -400.);
    Geo interior[] = {{-105.27, 39.8}, {20.3, 24.1}, {86.925, 27.989}, {-61., -6.}, {123., -24.}, {24., -80.}};
    Game explorer;
    TEST(!explorer.expedition(himalaya));
    explorer.stage = 5;
    TEST(!explorer.expedition(pacific));
    int reached = 0;
    for (auto deg : interior) {
        Geo loc{deg.lon * pi / 180., deg.lat * pi / 180.};
        TEST(explorer.expedition(loc));
        double d = flightDistance(loc, explorer.location());
        TEST(d < 122.);
        std::cout << "Arrival " << deg.lon << "," << deg.lat << " ground " << explorer.body.pos.y
                  << " m, adjustment " << d << " m\n";
        auto pos = explorer.body.pos;
        TEST(length(pos) > 1.e6 && pos.y == explorer.floorAt(pos));
        f.update(pos, upload);
        for (int i = 0; i < 120; ++i)
            explorer.step({});
        TEST(explorer.save(file) && back.load(file));
        std::filesystem::remove(file);
        TEST(length(explorer.body.pos - back.body.pos) < .000001);
        TEST(std::isfinite(explorer.body.pos.y) && std::abs(pos.y - explorer.body.pos.y) < .1);
        explorer.command(Command::Drone);
        TEST(explorer.mode == Mode::Drone);
        for (int i = 0; i < 240; ++i)
            explorer.step(rise);
        TEST(explorer.drone.pos.y > pos.y + 16.);
        explorer.command(Command::Drone);
        TEST(explorer.mode == Mode::Foot);
        ++reached;
    }
    explorer.command(Command::Recall);
    TEST(explorer.body.pos == initial && reached == 6);
    return 0;
}
