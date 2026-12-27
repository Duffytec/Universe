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
    for (int i = 0; i < 3000 && flat(g.body.pos, target) > 2.45; i++) {
        g.body.yaw = azimuth(target - g.body.pos);
        Control c;
        c.move = 1;
        g.step(c);
    }
    if (flat(g.body.pos, target) >= 2.5)
        std::cerr << "target " << target.x << " " << target.z << " got " << g.body.pos.x << " " << g.body.pos.z
                  << "\n";
    CHECK(flat(g.body.pos, target) < 2.5);
    g.command(Command::Use);
}
int main(int argc, char** argv) {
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
    CHECK(g.metal == 4 && g.cell == 3);
    g.command(Command::Use);
    CHECK(g.metal == 4 && g.cell == 3);
    visit(g, fabricator);
    CHECK(g.factory);
    g.command(Command::Build);
    g.command(Command::Build);
    CHECK(g.stage == 2 && !g.factory);
    g.command(Command::Car);
    CHECK(g.mode == Mode::Car);
    Control c;
    c.move = 1;
    run(g, 2, c);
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
    CHECK(g.phase == Phase::Climbing);
    for (int k = 0; k < 2; k++) {
        run(g, 6.2);
        CHECK(g.orbit() && g.toGate);
        g.command(Command::Pilot);
        run(g, 8);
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
            visit(g, pads[1] + V(0, 0, 2));
            CHECK(g.phase == Phase::Climbing);
        }
    }
    visit(g, fabricator);
    CHECK(g.returned);
    CHECK(g.selectRoute(2) && g.route == 2);
    visit(g, pads[0] + V(0, 0, 2));
    run(g, 6.1);
    g.command(Command::Pilot);
    run(g, 7);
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
    run(g, 7);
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
    std::filesystem::remove(file);
    if (argc > 1) {
        Catalog cat;
        cat.read(argv[1]);
        CHECK(cat.stars.size() == 43943 && cat.names.size() == 461);
    }
    std::cout << "Flight and return OK, delta " << g.earth - g.proper << " s\n";
}
