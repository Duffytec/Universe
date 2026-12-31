#include "World.h"
#include <iostream>
#include <chrono>
#include <cstdlib>
#include <stdexcept>
using namespace tide;
namespace {
void need(bool v, int i) {
    if (!v)
        throw std::runtime_error("Mars flight line " + std::to_string(i));
}
#define CHECK(t) need(t, __LINE__)
void reload(Game& g) {
    auto path = std::filesystem::temp_directory_path() /
                ("universe-mars-orbit-" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".sav");
    CHECK(g.save(path, true));
    Game a;
    CHECK(a.load(path));
    std::filesystem::remove(path);
    CHECK(a.flight.martian == g.flight.martian && a.attractor() == g.attractor() && a.phase == g.phase &&
          a.marsSurvey == g.marsSurvey && a.drop.primary == g.drop.primary);
    CHECK(a.flight.propellant == g.flight.propellant && length(a.ship.pos - g.ship.pos) < 1.e-9 &&
          length(a.flight.velocity - g.flight.velocity) < 1.e-9);
    g = std::move(a);
}
} // namespace
int main(int argc, char** argv) {
    loadLunarStates(argv[1]);
    int count = argc > 2 ? std::clamp(atoi(argv[2]), 1, 1024) : 6;
    Random rng{85231};
    double low = 1.e6, high = 0., ecc = 0., worst = 0.;
    for (int i = 0; i < count; i++) {
        Game g;
        g.stage = 5;
        g.board();
        g.phase = Phase::Space;
        g.earth = g.proper = rng.range(0., 2.9e8);
        g.ship.pos = core + unit(V(rng.next() - .5, rng.next() - .5, rng.next() - .5)) *
                                ((6371. + rng.range(140., 520.)) / orbitalScale(0));
        g.setParking();
        g.boost = true;
        g.flight.kit.pick = {1, 1, 2, 0, 0};
        g.flight.propellant = g.flight.kit.capacity();
        CHECK(g.targetBody(4));
        g.startCruise();
        g.drive.gear = i < 4 ? i : (i % 2) + 2;
        g.drive.warp = 4;
        g.command(Command::Pilot);
        int ticks = 0;
        while (g.deep() && g.autoNav && ++ticks < 220000)
            g.step({});
        auto link = g.localOrbit();
        auto a = elements(link.p, marsMu);
        if (i < 3 || link.status != Game::LocalOrbit::Ready || !a.closed || a.eccentricity > .01)
            std::cout << i << " ticks " << ticks << " range " << length(g.cruisePos - positionOf(4, g.earth))
                      << " height " << link.altitude << " v " << length(link.p.v) << " ecc " << a.eccentricity
                      << " target " << g.message << std::endl;
        CHECK(g.deep() && !g.autoNav && link.primary == marsGravity && link.status == Game::LocalOrbit::Ready);
        low = std::min(low, a.low - bodies[4].radiusKm);
        high = std::max(high, a.high - bodies[4].radiusKm);
        ecc = std::max(ecc, a.eccentricity);
        CHECK(a.closed && a.low > bodies[4].radiusKm + 220. && a.high < bodies[4].radiusKm + 480.);
        auto r = g.cruisePos, v = g.cruiseVector;
        auto now = g.earth, tank = g.flight.propellant;
        V axis = g.vessel().turn({0., 0., -1.});
        CHECK(g.resumeOrbit() && g.flight.martian && g.attractor() == marsGravity);
        CHECK(length(g.orbitState().r - link.p.r) < 1.e-6 && length(g.orbitState().v - link.p.v) < 1.e-8);
        g.startCruise();
        worst = std::max(worst, length(v - g.cruiseVector));
        CHECK(length(g.cruisePos - r) < 2.e-6 && length(g.cruiseVector - v) < 1.e-8 &&
              length(g.vessel().turn({0., 0., -1.}) - axis) < 1.e-7 && g.earth == now &&
              g.flight.propellant == tank);
        CHECK(g.resumeOrbit());
        if (i < 4) {
            reload(g);
            g.command(Command::Satellite);
            CHECK(g.drop.primary == marsGravity && g.marsSurvey == 0.);
            g.step({});
            reload(g);
            g.flight.warp = 5;
            for (int k = 0; k < 14; k++)
                g.step({});
            CHECK(g.attractor() == marsGravity && g.mapped() && g.marsSurvey == scanTime &&
                  g.lunarSurvey == -1. && g.satellites[1] == -1.);
            CHECK(g.flight.plan.transfer(g.orbitState(), marsMu, bodies[4].radiusKm + 630.));
            CHECK(g.armPlan(i % 2 != 0));
            for (int k = 0; g.flight.plan.armed && k < 30000; k++)
                g.step({});
            auto post = elements(g.orbitState(), marsMu);
            CHECK(!g.flight.plan.armed && g.attractor() == marsGravity &&
                  post.low > bodies[4].radiusKm + 590. && post.high < bodies[4].radiusKm + 670. &&
                  g.flight.propellant < tank);
            reload(g);
            if (i < 2) {
                g.command(Command::Recall);
                CHECK(g.deep() && g.autoNav && g.focus == 3);
                g.drive.warp = 4;
                for (int k = 0; g.deep() && g.autoNav && k < 220000; ++k)
                    g.step({});
                CHECK(!g.flight.martian && g.phase == Phase::Space && g.marsSurvey == scanTime);
            }
        }
    }
    std::cout << count << " arrivals, low/high " << low << " " << high << " km, peak eccentricity " << ecc
              << " mismatch " << worst << " km/s\n";
}
