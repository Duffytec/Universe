#include "World.h"
#include <iostream>
#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <stdexcept>
#define CHECK(x)                                                                                               \
    do {                                                                                                       \
        if (!(x))                                                                                              \
            throw std::runtime_error("Mars approach line " + std::to_string(__LINE__));                        \
    } while (false)
using namespace tide;
bool go(Game& g, bool trace, int n) {
    bool rise = g.luna.leg == Lander::Rise;
    g.command(Command::Pilot);
    Control c;
    c.wait = true;
    double later = -1., pmax = 0., gmax = 0.;
    int last = -1;
    for (int i = 0; i < 32000 && g.landingRock(); i++) {
        g.step(c);
        if (!g.landingRock())
            break;
        auto& l = g.luna;
        auto& r = l.radar;
        gmax = std::max(gmax, l.decel / 9.80665);
        pmax = std::max(pmax, r.q);
        if (trace && (later < l.time || last != int(l.leg))) {
            std::cout << std::fixed << std::setprecision(2) << l.time << " t " << i << " L" << int(l.leg)
                      << " h " << r.height << " AGL " << r.clearance << " v " << r.speed.y << " u " << r.lateral
                      << " q " << r.q << " drag " << l.decel << " p " << l.pitch << " b " << l.bank << " s "
                      << l.skirt << " T " << l.nozzle << " dv " << g.flight.budget(g.boost) << std::endl;
            later = l.time + (r.height > 110000.    ? 260.
                              : r.height > 41000.   ? 25.
                              : r.clearance > 8000. ? 12.
                              : r.clearance > 200.  ? 5.
                                                    : 2.5);
            last = int(l.leg);
        }
        if (l.crash)
            break;
    }
    bool ok = rise ? g.flight.martian && g.phase == Phase::Space : g.luna.landed;
    if (!ok || trace) {
        auto& l = g.luna;
        auto& r = l.radar;
        std::cout << n << (ok ? " SUCCESS " : " FAILED ") << (rise ? "rise" : "land") << " h " << r.height
                  << " AGL " << r.clearance << " v " << r.speed.y << " u " << r.lateral << " slope " << r.grade
                  << " L" << int(l.leg) << " pitch " << l.pitch << " bank " << l.bank << " qmax " << pmax
                  << " g " << gmax << " dv " << g.flight.budget(g.boost) << std::endl;
    }
    return ok;
}
void restore(Game& g) {
    auto path = std::filesystem::temp_directory_path() /
                ("universe-mars-ground-" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".sav");
    CHECK(g.save(path, true));
    Game other;
    CHECK(other.load(path));
    std::filesystem::remove(path);
    CHECK(other.nearMars() && !other.onMoon() && other.mode == g.mode && other.phase == g.phase);
    CHECK(other.luna.inflate == g.luna.inflate && other.luna.skirt == g.luna.skirt &&
          other.luna.mars == g.luna.mars && other.flight.cargo == g.flight.cargo);
    CHECK(length(other.luna.p.v - g.luna.p.v) < 1.e-10 && other.earth == g.earth &&
          other.flight.propellant == g.flight.propellant);
    CHECK(other.work.mined == g.work.mined && other.marsSurvey == g.marsSurvey);
    g = std::move(other);
}
void pilot() {
    Game g;
    g.marsPractice(0);
    auto state = g.orbitState();
    CHECK(g.descendRock() && g.onMars() && !g.onMoon());
    CHECK(g.exitLander() && length(g.orbitState().r - state.r) < 1.e-7);
    CHECK(length(g.orbitState().v - state.v) < 1.e-9);
    g.command(Command::Pilot);
    CHECK(g.landingRock() && g.luna.program == Lander::Guide);
    Control u;
    u.move = .35;
    u.turn = .3;
    u.tilt = -.3;
    for (int i = 0; i < 160; i++)
        g.step(u);
    CHECK(g.luna.program == Lander::Hand && g.luna.throttle > .18 && g.luna.pitch < -.24);
    g.marsPractice(1);
    restore(g);
    Game folded = g;
    folded.command(Command::Battery);
    for (int i = 0; i < 400; i++) {
        g.step({});
        folded.step({});
    }
    CHECK(g.luna.skirt == 1. && folded.luna.skirt == 0.);
    std::cout << "deceleration open/folded " << g.luna.decel << " " << folded.luna.decel << " m/s2\n";
    CHECK(g.luna.decel > 4. * folded.luna.decel && length(g.luna.p.v) < length(folded.luna.p.v));
    CHECK(go(g, false, 0));
    restore(g);
    g.marsPractice(2);
    Game fall = g;
    fall.luna.throttle = 0.;
    for (int i = 0; i < 3600 && !fall.luna.crash; i++)
        fall.step({});
    CHECK(fall.luna.crash);
    fall.command(Command::Recall);
    CHECK(!fall.luna.crash && fall.landingRock() && fabs(fall.luna.radar.clearance - 365.) < .01);
    CHECK(go(g, false, 1) && g.luna.lastImpact < 1.);
    restore(g);
    auto cargo = g.flight.cargo;
    auto mass = g.work.store.mass();
    g.command(Command::Collect);
    g.command(Command::Collect);
    CHECK(std::abs(g.flight.cargo - cargo - 3.) < 1.e-8 && fabs(g.work.store.mass() - mass - 3.) < 1.e-6 &&
          g.work.mined.size() == 1);
    g.command(Command::Satellite);
    g.step({});
    restore(g);
    g.command(Command::Car);
    CHECK(g.mode == Mode::Car);
    Control c;
    c.move = 1.;
    for (int j = 0; j < 480; j++)
        g.step(c);
    CHECK(g.velocity > 2. && g.marsSurvey > 0. && g.lunarSurvey == -1.);
    restore(g);
    g.command(Command::Recall);
    g.command(Command::Use);
    CHECK(g.luna.seated);
    restore(g);
    CHECK(go(g, false, 1) && g.flight.martian && g.mapped());
    auto q = elements(g.orbitState(), marsMu);
    CHECK(q.closed && q.low > marsM * .001 + 204. && q.high < marsM * .001 + 216.);
    for (bool finite : {false, true}) {
        g.marsPractice(0);
        g.planReturn();
        CHECK(g.flight.plan.count == 1 && g.flight.plan.cost() > 72. && g.flight.plan.cost() < 117.);
        CHECK(g.armPlan(finite));
        for (int j = 0; j < 1900 && g.flight.plan.armed && !g.onMars(); ++j)
            g.step({});
        auto entry = elements(g.orbitState(), marsMu);
        CHECK(g.flight.martian && !g.flight.plan.armed && fabs(entry.low - bodies[4].radiusKm + 43.5) < 2.);
        g.flight.warp = 5;
        for (int j = 0; j < 2000 && !g.landingRock(); ++j)
            g.step({});
        CHECK(g.onMars() && fabs(g.luna.radar.height - marsFloor * 1000.) < .4 && g.luna.radar.speed.y < 0.);
    }
    // Cross the swept interface from a coast with the lowest approach
    // between ticks. Keep the original tank and velocity vector.
    g.marsPractice(0);
    g.flight.velocity *= .89;
    g.flight.warp = 5;
    for (int i = 0; i < 600 && !g.landingRock(); i++)
        g.step({});
    CHECK(g.onMars() && fabs(g.luna.radar.height - marsFloor * 1000.) < .4 && g.luna.radar.speed.y < 0.);
}
int main(int argc, char** argv) {
    loadLunarStates(argv[1]);
    pilot();
    int rep = argc > 2 ? std::clamp(atoi(argv[2]), 1, 4096) : 18;
    int start = argc > 3 ? atoi(argv[3]) : 0;
    int success = 0, returns = 0;
    double minDv = 1.e6, maxDv = 0., minFinal = 1.e6;
    for (int i = start; i < start + rep; i++) {
        Game g;
        g.stage = 5;
        g.boost = g.work.turbo = true;
        g.board();
        g.phase = Phase::Space;
        g.earth = g.proper = 74146. * i;
        g.flight.reset();
        g.flight.kit.pick = {1, 1, 2, 0, 0};
        g.flight.propellant = g.flight.kit.capacity();
        g.flight.martian = g.flight.valid = true;
        g.flight.epoch = g.earth;
        auto a = marsFrame(g.earth);
        V n = a.global(moonNormal({wrap(2.399963 * i), asin(sin(.377 * i) * .975)}));
        V u = unit(a.y.Cross(n));
        if (i % 6 == 4)
            u = -u;
        if (i % 6 == 5)
            u = n.Cross(u);
        double r = marsM * .001 + 230. + (113 * i) % 492;
        g.ship.pos = core + n * (r / g.orbitScale());
        g.flight.velocity = u * sqrt(marsMu / r);
        g.focus = 4;
        if (!g.descendRock() || !go(g, rep == 1, i))
            continue;
        success++;
        minDv = std::min(minDv, g.flight.budget(g.boost));
        maxDv = std::max(maxDv, g.flight.budget(g.boost));
        g.command(Command::Collect);
        g.command(Command::Use);
        if (!g.luna.seated || !go(g, rep == 1, i))
            continue;
        returns++;
        minFinal = std::min(minFinal, g.flight.budget(g.boost));
    }
    CHECK(success == rep && returns == rep);
    std::cout << "land " << success << "/" << rep << ", dv " << minDv << ".." << maxDv << " orbit " << returns
              << " min remaining " << minFinal << "\n";
}