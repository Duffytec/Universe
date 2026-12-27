#include "World.h"
#include <iostream>
#include <stdexcept>
using namespace tide;
static void need(bool v, int i) {
    if (!v)
        throw std::runtime_error("throat failure line " + std::to_string(i));
}
#define CHECK(t) need(t, __LINE__)
Game enter(double speed, int system = 0) {
    Game g;
    g.stage = 5;
    g.system = system;
    g.route = system ? system : 1;
    g.board();
    g.phase = Phase::Space;
    V n = unit(landing - gate);
    g.ship = {gate + n * throat, azimuth(-n), asin(-n.y)};
    g.velocity = speed;
    g.cross(g.ship.pos, -n);
    return g;
}
int main(int argc, char** argv) {
    loadLunarStates(argv[1]);
    std::array<double, 7> times{};
    for (int mode = 0; mode < 7; mode++) {
        Game g = enter(mode == 3 ? 1. : mode == 4 ? 900. : 86.);
        Control c;
        if (mode == 1)
            c.move = 1.;
        if (mode == 2)
            c.move = -1.;
        if (mode == 5) {
            c.strafe = 1.;
            c.turn = .13;
            c.roll = .51;
        }
        if (mode == 6)
            g.command(Command::Pilot);
        double start = g.proper;
        double max = 0.;
        for (int i = 0; i < 120 * 90 && g.transit(); i++) {
            if (mode == 5 && i > 167)
                c = {};
            g.step(c);
            max = std::max(max, length(g.passage.offset) / g.passage.scale());
            if (i == 362) {
                auto file = std::filesystem::path("controlled-passage.sav");
                CHECK(g.save(file));
                Game copy;
                CHECK(copy.load(file));
                std::filesystem::remove(file);
                CHECK(copy.passage.speed == g.passage.speed && copy.passage.trim == g.passage.trim);
                for (int j = 0; j < 20; j++) {
                    copy.step(c);
                    g.step(c);
                }
                CHECK(length(copy.passage.offset - g.passage.offset) < 1.e-8 &&
                      fabs(copy.pathPhase() - g.pathPhase()) < 1.e-9);
            }
        }
        times[mode] = g.proper - start;
        std::cout << "mode " << mode << " t " << times[mode] << " max/r " << max << " trips " << g.trips
                  << " system " << g.system << std::endl;
        if (mode != 2)
            CHECK(!g.transit() && g.trips == 1 && g.system == 1 && g.phase == Phase::Space && times[mode] > 2.);
        else
            CHECK(g.system == 0 && g.trips == 0 && g.deep());
    }
    CHECK(times[1] + 1. < times[0] && times[4] < times[0] && times[3] > times[0]);
    for (int from : {1, 2}) {
        auto g = enter(8., from);
        for (int i = 0; i < 3600 && g.transit(); ++i)
            g.step({});
        CHECK(g.deep() && !g.system && g.trips == 1 && g.focus == 3);
        double dist = length(g.cruisePos - saturnMouth(g.earth));
        CHECK(fabs(dist - mouthKm - 2.) < .01);
        g.command(Command::Pilot);
        g.drive.warp = 4;
        for (int i = 0; i < 12000 && g.deep() && g.autoNav; ++i)
            g.step({});
        std::cout << "return from " << from << " to " << g.system << " phase " << int(g.phase) << " trips "
                  << g.trips << std::endl;
        CHECK(g.phase == Phase::Space && !g.system && g.trips == 1);
    }
}
