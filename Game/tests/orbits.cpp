#include "World.h"
#include <iostream>
#include <cstdlib>
using namespace tide;
#define EXPECT(t)                                                                                              \
    do {                                                                                                       \
        if (!(t)) {                                                                                            \
            std::cerr << "line " << __LINE__ << " failed: " << #t << "\n";                                     \
            return 1;                                                                                          \
        }                                                                                                      \
    } while (0)
int main(int argc, char** argv) {
    EXPECT(argc > 1);
    loadLunarStates(argv[1]);
    std::cout << std::unitbuf;
    double mu = gravityKm(0), r = 7000., v = sqrt(mu / r), period = 2 * pi * r / v;
    KeplerState start{{0, r, 0}, {0, 0, -v}};
    auto value = elements(start, mu);
    EXPECT(value.closed && std::abs(value.eccentricity) < 1.e-12 && std::abs(period - value.period) < 1.e-8);
    EXPECT(std::abs(period - 5828.5167) < .002);
    auto quarter = kepler(start, period * .25, mu);
    EXPECT(length(quarter.r - V(0, 0, -r)) < 1.e-7);
    V aim;
    EXPECT(lambert(start.r, quarter.r, period * .25, mu, aim));
    EXPECT(length(aim - start.v) < 1.e-8);
    auto p = start;
    for (int j = 0; j < 60000; j++)
        p = kepler(p, period / 600., mu);
    std::cout << "100 revolutions, drift (m) " << length(p.r - start.r) * 1000. << "\n";
    EXPECT(length(p.r - start.r) < .0001);
    Random rnd{889006};
    double miss = 0.;
    for (int i = 0; i < 6000; i++) {
        double s = i % 7 == 0 ? sqrt(2.) : rnd.range(.75, 2.4);
        double time = rnd.range(-120000., 120000.);
        KeplerState now{start.r, start.v * s};
        auto result = kepler(now, time, mu);
        EXPECT(std::abs(elements(result, mu).energy - elements(now, mu).energy) < 1.e-7);
        EXPECT(length(result.r.Cross(result.v) - now.r.Cross(now.v)) < 1.e-4);
        auto back = kepler(result, -time, mu);
        miss = std::max(miss, length(back.r - now.r));
        EXPECT(length(back.r - now.r) < .001);
    }
    std::cout << "6000 elliptic/parabolic/hyperbolic reversals (m) " << miss * 1000. << "\n";
    Route route;
    std::array<KeplerState, 3> at{}, after{};
    EXPECT(route.transfer(start, mu, 42164.));
    EXPECT(route.evaluate(start, mu, 6471., at, after));
    EXPECT(std::abs(route.cost() - 3770.7) < 1.);
    EXPECT(std::abs(elements(after[0], mu).high - 42164.) < 1.e-6);
    EXPECT(elements(after[1], mu).eccentricity < 1.e-9);
    EXPECT(route.circular(after[0], mu));
    EXPECT(route.evaluate(after[0], mu, 6471., at, after) && elements(after[0], mu).eccentricity < 1.e-8);
    Game g;
    g.stage = 5;
    g.board();
    for (int j = 0; j < 725; j++)
        g.step({});
    EXPECT(g.phase == Phase::Space && g.flight.valid);
    double budget = g.flight.budget(false);
    g.flight.cargo = 1200.;
    EXPECT(g.flight.budget(false) < budget);
    double target = 10021.;
    EXPECT(g.flight.plan.transfer(g.orbitState(), mu, target) && g.armPlan(false));
    double cost = g.flight.plan.cost(), initial = g.flight.mass(), startClock = g.proper;
    double planned = g.flight.plan.burns[1].time;
    for (int i = 0; i < 18000 && g.flight.plan.armed; i++) {
        g.step({});
        if (i == 97) {
            const std::filesystem::path path = "trajectory.sav";
            EXPECT(g.save(path));
            Game restored;
            EXPECT(restored.load(path));
            std::filesystem::remove(path);
            EXPECT(restored.flight.plan.armed && restored.flight.plan.count == g.flight.plan.count);
            EXPECT(length(g.flight.velocity - restored.flight.velocity) < 1.e-12);
            g = std::move(restored);
        }
    }
    auto end = elements(g.orbitState(), mu);
    std::cout << "Hohmann injection+capture dv " << cost << ", final R " << end.high << ", e "
              << end.eccentricity << ", mission dt " << g.proper - startClock << ", predicted " << planned
              << "\n";
    EXPECT(!g.flight.plan.armed && !g.flight.plan.count);
    EXPECT(std::abs(g.proper - startClock - planned) < 1.e-7);
    EXPECT(std::abs(end.high - target) < .0001 && end.eccentricity < 1.e-8);
    EXPECT(std::abs(8120. * std::log(initial / g.flight.mass()) - cost) < 1.e-7);
    {
        // Eccentric ascending leg: the nose must follow the actual flight-path
        // angle. Applying the editor's purely transverse axis here would miss.
        auto test = g;
        auto axes = rtn(test.orbitState());
        test.flight.velocity += axes.out * 1.2;
        V along = unit(test.flight.velocity);
        EXPECT(axes.along.Dot(along) < .99);
        for (int mode : {2, 3, 4, 5, 7, 8, 6, 9}) {
            test.flight.hold = mode;
            V desired = mode == 2   ? along
                        : mode == 3 ? -along
                        : mode == 4 ? axes.out
                        : mode == 7 ? -axes.out
                        : mode == 5 ? axes.normal
                        : mode == 8
                            ? -axes.normal
                            : unit((test.toGate ? gate : landing) - test.ship.pos) * (mode == 9 ? -1. : 1.);
            for (int it = 0; it < 600; ++it)
                test.manualAttitude({}, tick);
            EXPECT(test.flight.attitude.turn({0., 0., -1.}).Dot(desired) > .999999);
        }
    }
    {
        Game test = g;
        test.flight.throttle = Orbit::jetThrust / test.flight.thrust(test.boost);
        test.flight.hold = 1;
        test.flight.omega = {};
        test.flight.mouse = {};
        Control oppose;
        oppose.rcs = true;
        oppose.move = -1.;
        double fuel = test.flight.propellant;
        auto ball = kepler(test.orbitState(), 1., mu);
        for (int i = 0; i < 120; ++i)
            test.step(oppose);
        EXPECT(length(test.flight.velocity - ball.v) < 1.e-8);
        EXPECT(std::abs(fuel - test.flight.propellant -
                        Orbit::jetThrust * (1. / Orbit::jetSpeed + 1. / test.flight.exhaust(test.boost))) <
               1.e-8);
        test.flight.throttle = 0.;
        oppose.lift = 1.;
        oppose.strafe = -1.;
        oppose.sprint = true;
        test.step(oppose);
        EXPECT(fabs(test.flight.jets - 12. * Orbit::jetThrust / Orbit::jetSpeed) < 1.e-9);
    }
    auto pre = g.flight.velocity;
    double fuel = g.flight.propellant;
    Control turn;
    turn.turn = .66;
    turn.roll = .17;
    for (int i = 0; i < 200; i++)
        g.step(turn);
    EXPECT(length(g.flight.velocity - pre) < .02 && g.flight.propellant == fuel);
    EXPECT(std::abs(g.flight.attitude.w * g.flight.attitude.w + g.flight.attitude.v.Dot(g.flight.attitude.v) -
                    1.) < 1.e-10);
    turn = {};
    turn.move = 1.;
    for (int i = 0; i < 180; i++)
        g.step(turn);
    EXPECT(g.flight.propellant < fuel && g.flight.throttle > .7);
    turn = {};
    turn.jump = true;
    g.step(turn);
    EXPECT(g.flight.throttle == 0.);
    turn.rcs = true;
    turn.strafe = -1;
    fuel = g.flight.propellant;
    g.step(turn);
    EXPECT(g.flight.propellant < fuel);
    g.flight.plan.reset();
    g.flight.plan.insert(2., {7500, 0, 0});
    EXPECT(!g.armPlan());
    g.flight.plan.reset();
    g.flight.plan.insert(2., {0, -4, 100});
    EXPECT(g.armPlan(false));
    g.step(turn);
    EXPECT(!g.flight.plan.armed);
    Game a;
    a.stage = 5;
    a.board();
    for (int i = 0; i < 745; i++)
        a.step({});
    a.command(Command::Pilot);
    EXPECT(a.flight.approach && a.autoNav);
    auto x0 = a.orbitState();
    auto q0 = elements(x0, mu);
    for (int i = 0; i < 180; i++)
        a.step({});
    EXPECT(a.autoNav && std::abs(elements(a.orbitState(), mu).energy - q0.energy) < 1.e-8);
    a.command(Command::Pilot);
    EXPECT(!a.autoNav);
    a.command(Command::Drive);
    turn = {};
    turn.move = 1;
    for (int i = 0; i < 60; i++)
        a.step(turn);
    auto direction = a.course();
    turn = {};
    turn.turn = 1.;
    for (int i = 0; i < 24; i++)
        a.step(turn);
    EXPECT(length(direction - a.course()) < 1.e-7);
    std::cout
        << "Attitude, impulse budget, payload, warp event, docking transfer, save and inertial cruise OK\n";
}
