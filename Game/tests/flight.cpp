#include "World.h"
#include <iostream>
#include <fstream>
#include <cstdlib>
using namespace tide;
#define CHECK(x)                                                                                               \
    do {                                                                                                       \
        if (!(x)) {                                                                                            \
            std::cerr << __LINE__ << " failed: " << #x << "\n";                                                \
            std::exit(1);                                                                                      \
        }                                                                                                      \
    } while (0)
static void run(Game& g, double seconds, Control c = {}) {
    for (int i = 0; i < int(seconds / tick); ++i)
        g.step(c);
}
static void visit(Game& g, V target) {
    int donor = -1;
    for (int j = 0; j < int(nodes.size()); ++j)
        if (!g.site() && length(target - nodes[j].pos) < .01)
            donor = j;
    auto separation = [&]() {
        if (donor < 0)
            return flat(g.body.pos, target);
        return nodes[donor].distance(g.body.pos + V(0., .8, 0.));
    };
    const double stop = donor < 0 ? 2.45 : 1.31;
    for (int i = 0; i < 3000 && separation() > stop; i++) {
        g.body.yaw = azimuth(target - g.body.pos);
        Control c;
        c.move = 1;
        g.step(c);
    }
    if (separation() >= stop + .05)
        std::cerr << "target " << target.x << " " << target.z << " got " << g.body.pos.x << " " << g.body.pos.z
                  << "\n";
    CHECK(separation() < stop + .05);
    if (donor >= 0) {
        CHECK(g.interact().type == Target::Node && g.interact().id == donor);
        CHECK(!nodes[donor].blocks(g.body.pos, .28, 1.73));
    }
    g.command(Command::Use);
    if (donor >= 0)
        CHECK((g.taken >> donor) & 1u);
}
static void inject(Game& g) {
    CHECK(g.powered() && g.launch.guided && !g.launch.running);
    g.fireStage();
    g.launch.warp = 3;
    for (int i = 0; i < 18000 && g.powered(); ++i)
        g.step({});
    CHECK(g.phase == Phase::Space && g.launch.level == 1 && g.flight.valid && g.toGate);
}
static void approach(Game& g) {
    if (g.deep())
        g.drive.warp = 4;
    for (int i = 0; i < 9000 && !g.transit(); i++)
        g.step({});
    CHECK(g.transit());
    g.step({});
}
static void emerge(Game& g) {
    for (int i = 0; i < 6000 && g.transit(); i++)
        g.step({});
    CHECK(!g.transit());
    if (g.deep()) {
        CHECK(!g.system && g.focus == 3);
        g.command(Command::Pilot);
        g.drive.warp = 4;
        for (int i = 0; i < 12000 && g.deep(); ++i)
            g.step({});
        CHECK(g.phase == Phase::Space);
    }
}
int main(int argc, char** argv) {
    loadLunarStates(argv[1]);
    // The prior public pilot build pre-dates the lunar landing fields.
    // Keep an actual unedited game state from that build in source control.
    {
        auto sample = std::filesystem::path(argv[1]).parent_path() / "tests" / "starting-v19.txt";
        if (!std::filesystem::exists(sample))
            sample = std::filesystem::path(__FILE__).parent_path() / "starting-v19.txt";
        Game old;
        CHECK(old.load(sample) && old.stage == 0 && !old.onMoon() && old.earth == 840. && old.lunarSurvey < 0.);
        visit(old, nodes[1].pos);
        visit(old, fabricator);
        CHECK(old.factory && old.canBuild());
        old.command(Command::Build);
        CHECK(old.stage == 1);
        auto copy = std::filesystem::path("flight-v19-migrated.sav");
        CHECK(old.save(copy));
        Game newer;
        CHECK(newer.load(copy) && newer.stage == 1 && newer.work.store.kg == old.work.store.kg);
        std::filesystem::remove(copy);
    }
    double u = 0;
    CHECK(hitSphere({-200, 0, 0}, {200, 0, 0}, {}, 44, u) && std::abs(u - .39) < 1e-9);
    CHECK(!hitSphere({-200, 44.1, 0}, {200, 44.1, 0}, {}, 44, u));
    CHECK(hitSphere({-200, 44, 0}, {200, 44, 0}, {}, 44, u));
    CHECK(!hitSphere({200, 0, 0}, {500, 0, 0}, {}, 44, u));
    CHECK(!hitSphere({80, 0, 0}, {80, 0, 0}, {}, 44, u));
    Game g;
    CHECK(!g.selectRoute(2));
    g.command(Command::Drone);
    CHECK(g.mode == Mode::Foot);
    g.command(Command::Car);
    CHECK(g.mode == Mode::Foot);
    for (int i = 0; i < 3; i++)
        visit(g, nodes[i].pos);
    Matter total = nodes[0].yield();
    total.add(nodes[1].yield()).add(nodes[2].yield());
    CHECK(g.work.store.kg == total.kg);
    g.command(Command::Use);
    CHECK(g.work.store.kg == total.kg);
    visit(g, fabricator);
    CHECK(g.factory);
    g.command(Command::Build);
    g.command(Command::Build);
    CHECK(g.stage == 2 && !g.factory);
    g.command(Command::Car);
    CHECK(g.mode == Mode::Car);
    Control c;
    c.move = 1;
    run(g, 3, c);
    CHECK(g.car.pos.z < 0);
    g.command(Command::Car);
    g.command(Command::Drone);
    CHECK(g.mode == Mode::Drone);
    run(g, 1, c);
    CHECK(!g.selectRoute(2));
    g.command(Command::Drone);
    CHECK(g.mode == Mode::Foot);
    visit(g, nodes[3].pos);
    visit(g, nodes[4].pos);
    visit(g, fabricator);
    CHECK(g.factory);
    g.command(Command::Build);
    g.command(Command::Build);
    g.command(Command::BoostBuild);
    CHECK(g.stage == 5 && g.boost);
    visit(g, pads[0] + V(0, 0, 2));
    inject(g);
    for (int k = 0; k < 2; k++) {
        run(g, 6.2);
        CHECK(g.orbit() && g.toGate);
        g.command(Command::Pilot);
        approach(g);
        CHECK(g.transit() && g.trips == k);
        emerge(g);
        CHECK(g.system == 1 - k && g.trips == 1 + k && !g.toGate);
        g.command(Command::Pilot);
        run(g, 16);
        CHECK(g.phase == Phase::Ground && g.mode == Mode::Foot);
        if (k == 0) {
            auto before = g.earth - g.proper;
            Control rest;
            rest.wait = true;
            run(g, 1, rest);
            CHECK(std::abs((g.earth - g.proper) - before - 3600 * (1. / sqrt(.75) - 1.)) < 1e-6);
            visit(g, beacon);
            CHECK(g.sampled && g.scanned == g.earth - g.proper && g.scanned > 556.9);
            // The hour crossed several crests. Navigate to the actual landing
            // gear, or right a capsized ship before boarding.
            std::cout << "After wait, drift " << flat(g.pad(), pads[1]) << " m, up " << g.wash.up().y
                      << std::endl;
            if (g.wash.tipped() || g.wash.wet > .1 || length(g.wash.velocity) > 1.) {
                if (g.waterAt(pads[1]) > -.55)
                    g.command(Command::TideWait);
                g.command(Command::Recall);
                CHECK(!g.wash.free && flat(g.pad(), pads[1]) < .001);
            }
            visit(g, g.pad() + V(0, 0, 2.));
            CHECK(g.phase == Phase::Climbing);
        }
    }
    visit(g, fabricator);
    CHECK(g.returned);
    CHECK(g.selectRoute(2) && g.route == 2);
    visit(g, pads[0] + V(0, 0, 2));
    inject(g);
    run(g, 6.1);
    g.command(Command::Pilot);
    approach(g);
    CHECK(g.transit());
    emerge(g);
    CHECK(g.system == 2 && g.trips == 3 && !g.selectRoute(1));
    g.command(Command::Pilot);
    run(g, 16);
    CHECK(g.phase == Phase::Ground);
    for (int i = 0; i < 3; i++) {
        visit(g, surveySite(i));
        CHECK(g.survey == i + 1);
    }
    CHECK(g.boost);
    visit(g, pads[2] + V(0, 0, 2));
    run(g, 6.1);
    g.command(Command::Pilot);
    approach(g);
    CHECK(g.transit());
    emerge(g);
    CHECK(g.system == 0 && g.trips == 4);
    g.command(Command::Pilot);
    run(g, 16);
    CHECK(g.phase == Phase::Ground);
    auto file = std::filesystem::path("flight-test.sav");
    CHECK(g.save(file));
    Game copy;
    CHECK(copy.load(file));
    CHECK(copy.returned && copy.trips == 4 && copy.survey == 3 && copy.earth == g.earth);
    CHECK(copy.scanned == g.scanned && copy.scanned < copy.earth - copy.proper);
    std::ofstream(file) << "FARTIDE 1\n3";
    CHECK(!copy.load(file) && copy.returned);
    // V1 had a built-up landing pad. The same coordinates can be underwater
    // now. Recover the traveller on basalt without granting satellite coverage.
    std::ofstream(file) << "FARTIDE 3\n1 5 4 6 255 1 1 0 1 0 1 0 0\n"
                        << "621.25 585.5 87.1 74.4 31.9\n0 0 0 0 0\n"
                        << "0 0 16 0 0\n13 0 -82 0 0\n5 7 2 0 .5\n0 0 -12 0 0\nEND\n";
    CHECK(copy.load(file));
    CHECK(copy.system == 1 && copy.stage == 5 && copy.sampled && !copy.returned);
    CHECK(copy.work.store.can(components(4 * 700., 6 * 90.)) && copy.earth == 621.25 && copy.proper == 585.5);
    CHECK(!copy.mapped() && copy.focus == central(1));
    CHECK(copy.body.pos.y == copy.floorAt(copy.body.pos) && copy.body.pos.y > copy.ocean().height);
    auto upgraded = std::filesystem::path("flight-upgraded.sav");
    CHECK(copy.save(upgraded) && copy.load(upgraded) && !copy.mapped());
    std::string header;
    std::ifstream legacy(file);
    std::getline(legacy, header);
    legacy.close();
    CHECK(header == "FARTIDE 3");
    std::filesystem::remove(upgraded);
    std::filesystem::remove(file);
    if (argc > 1) {
        Catalog cat;
        cat.read(argv[1]);
        CHECK(cat.stars.size() == 43943 && cat.names.size() == 461);
    }
    std::cout << "Flight and return OK, delta " << g.earth - g.proper << " s\n";
}
