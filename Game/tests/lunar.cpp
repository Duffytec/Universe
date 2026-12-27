#include "World.h"
#include "Preview.h"
#include <iostream>
#include <chrono>
using namespace tide;
#define REQUIRE(condition)                                                                                     \
    do {                                                                                                       \
        if (!(condition)) {                                                                                    \
            std::cerr << "Line " << __LINE__ << " failed: " #condition "\n";                                   \
            return 1;                                                                                          \
        }                                                                                                      \
    } while (0)
int main(int argc, char** argv) {
    REQUIRE(argc > 1);
    loadLunarStates(argv[1]);
    loadRelief(argv[1]);
    std::cout << std::unitbuf;
    double maxDelay = 0., maxCost = 0., maxError = 0., maxMS = 0.;
    int cases = 0;
    double actualError = 0., residual = 0., plotMiss = 0., geoMiss = 0., edgeMiss = 0.;
    Preview view;
    for (int j = 0; j < 30; ++j) {
        Game g;
        g.stage = 5;
        g.boost = true;
        g.earth = g.proper = (j % 2 ? .025 : 0.) + (j / 2) * 19.539 * 86400.;
        if (j % 2 == 0) {
            g.board();
            g.phase = Phase::Space;
            g.ship = {landing, 0, asin(unit(gate - landing).y)};
            g.setParking();
        } else {
            g.startLaunch(true);
            g.fireStage();
            g.launch.warp = 3;
            while (g.powered())
                g.step({});
        }
        auto before = std::chrono::steady_clock::now();
        MoonPass prediction;
        auto f = g.flight;
        double target = 140. + 50 * (j % 5);
        bool finite = (j % 6 != 5);
        if (!targetMoon(g, f, finite, target, prediction)) {
            std::cerr << "No transfer for test " << j << " ecc "
                      << elements(g.orbitState(), gravityKm(0)).eccentricity << "\n";
            return 1;
        }
        auto duration =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before).count();
        maxMS = std::max(duration, maxMS);
        ++cases;
        double cost = prediction.cost + prediction.capture;
        maxError = std::max(maxError, fabs(target - prediction.floor));
        maxDelay = std::max(maxDelay, prediction.event());
        maxCost = std::max(maxCost, cost);
        auto hit = prediction.patch;
        REQUIRE(hit.found && std::abs(length(hit.relative.r) - lunarBoundary) < .0001);
        REQUIRE(length(hit.earth.v - (hit.moon.v + hit.relative.v)) < 1.e-8);
        REQUIRE(fabs(prediction.floor - target) < .21);
        std::cout << j << " in " << duration << " ms hits day " << prediction.event() / 86400. << " alt "
                  << prediction.floor << " km, " << prediction.cost << " + " << prediction.capture << " = "
                  << cost << " m/s, MCC " << prediction.correction << "\n";
        REQUIRE(cost < f.budget(g.boost));
        g.flight.plan = f.plan;
        REQUIRE(view.refresh(g, finite, true));
        REQUIRE(view.valid && view.finite == finite && view.moon.patch.found);
        REQUIRE(!view.refresh(g, finite, true));
        auto station = view.sample(view.moon.event());
        REQUIRE(station.primary == moonGravity);
        auto pre = view.sample(view.moon.event() - 1.e-5);
        REQUIRE(pre.primary == 0);
        edgeMiss = std::max(edgeMiss, length(pre.plot - station.plot));
        REQUIRE(edgeMiss < .0001);
        auto low = view.sample(view.arrival);
        REQUIRE(fabs(length(low.state.r) - bodies[moonId].radiusKm - target) < .22);
        if (finite) {
            auto halfway = view.sample(g.flight.plan.burns[0].time);
            REQUIRE(halfway.firing);
            REQUIRE(length(halfway.state.r - view.at[0].r) < .00001);
            REQUIRE(fabs(g.flight.propellant - halfway.fuel -
                         g.flight.flow(g.boost) * (f.plan.burns[0].time - view.model.program[0].wait)) <
                    .00001);
        }
        auto startPos = view.sample(0.).plot;
        auto mass = g.flight.cargo;
        g.flight.cargo += 2.;
        REQUIRE(view.refresh(g, finite, true));
        REQUIRE(length(view.sample(0.).plot - startPos) < .000001);
        g.flight.cargo = mass;
        REQUIRE(view.refresh(g, finite, true));
        REQUIRE(g.armPlan(finite));
        REQUIRE(g.flight.transferWarp > 0.);
        int steps = 0;
        auto start = g.earth;
        while (!g.flight.lunar && g.phase == Phase::Space && ++steps < 40000)
            g.step({});
        if (!g.flight.lunar) {
            std::cerr << "miss after " << steps << " frames phase=" << int(g.phase) << " at "
                      << (g.earth - start) / 86400. << " days r=" << length(g.orbitState().r) << " "
                      << g.message << "\n";
            return 1;
        }
        plotMiss = std::max(plotMiss, length(g.orbitState().r - station.state.r));
        REQUIRE(plotMiss < .25);
        REQUIRE(fabs(g.flight.propellant - station.fuel) < .003);
        auto inbound = elements(g.orbitState(), lunarMu);
        double miss = std::abs(inbound.low - bodies[moonId].radiusKm - prediction.floor);
        std::cout << "actual +" << g.earth - start << " s, " << miss * 1000. << " m difference, approach "
                  << inbound.toLow << " s\n";
        REQUIRE(miss < .25);
        actualError = std::max(miss, actualError);
        REQUIRE(fabs(length(g.orbitState().r) - lunarBoundary) < .002);
        REQUIRE(!g.flight.transferWarp && !g.flight.plan.count);
        REQUIRE(brakeMoon(g, g.flight, finite));
        REQUIRE(g.armPlan(finite));
        while (g.flight.plan.armed && ++steps < 90000)
            g.step({});
        REQUIRE(g.flight.lunar && !g.flight.plan.count);
        if (!j) {
            auto branch = g;
            V earthV = positionOf(3, g.earth + .5) - positionOf(3, g.earth - .5);
            V v = earthFrame(g.flight.epoch).global(lunarState(g.earth, g.flight.epoch).v + g.flight.velocity) +
                  earthV;
            branch.startCruise();
            REQUIRE(branch.deep() && length(branch.cruiseVector - v) < 1.e-8);
            auto current = branch.cruisePos;
            REQUIRE(branch.resumeOrbit() && branch.flight.lunar);
            REQUIRE(fabs(length(branch.orbitState().v) - length(g.orbitState().v)) < .000001);
            branch.startCruise();
            REQUIRE(length(branch.cruisePos - current) < .000002 && length(branch.cruiseVector - v) < 1.e-8);
        }
        auto capture = elements(g.orbitState(), lunarMu);
        std::cout << "parking " << capture.low - 1737.4 << " x " << capture.high - 1737.4 << " km, "
                  << g.flight.budget(g.boost) << " m/s left\n";
        residual = std::max(residual, capture.eccentricity);
        REQUIRE(capture.eccentricity < .00005 && capture.closed && fabs(capture.low - 1737.4 - target) < 2.);
        MoonPass exit;
        auto path = g.flight;
        const double entryHeight = 62.;
        if (!departMoon(g, path, finite, entryHeight, exit)) {
            std::cerr << "no return case " << j << "\n";
            return 1;
        }
        std::cout << "TEI " << exit.cost << " m/s, perigee " << exit.floor << " km\n";
        auto arrival = elements(exit.patch.earth, gravityKm(0));
        double intercept = 0.;
        REQUIRE(interceptHeight(exit.patch.earth, gravityKm(0), 6471., arrival.toLow, intercept));
        EntryCourse request;
        request.atAir = kepler(exit.patch.earth, intercept, gravityKm(0));
        request.epoch = g.flight.epoch;
        request.now = g.earth + exit.event() + intercept;
        request.boost = g.boost;
        request.fuel = g.flight.mass() * std::exp(-exit.cost / g.flight.exhaust(g.boost)) - 12600.;
        auto landingForecast = forecast(request);
        std::cout << "perigee " << entryHeight << " retro report " << int(landingForecast.result) << " heat "
                  << landingForecast.heat << " peak " << landingForecast.peak << " g fuel "
                  << landingForecast.fuel << "\n";
        if (!j) {
            auto filename = std::filesystem::path("test-lunar-save.sav");
            REQUIRE(g.save(filename));
            Game next;
            REQUIRE(next.load(filename));
            std::filesystem::remove(filename);
            REQUIRE(next.flight.lunar && length(next.orbitState().r - g.orbitState().r) < .000001);
        }
        REQUIRE(landingForecast.result == Entry::Contact);
        g.flight.plan = path.plan;
        REQUIRE(view.refresh(g, finite, false) && view.returning());
        REQUIRE(!view.refresh(g, finite, false));
        auto exitPoint = view.sample(view.moon.event());
        pre = view.sample(view.moon.event() - 1.e-5);
        REQUIRE(pre.primary == moonGravity && exitPoint.primary == 0);
        REQUIRE(length(exitPoint.plot - view.moon.patch.earth.r) < .00001);
        edgeMiss = std::max(edgeMiss, length(pre.plot - exitPoint.plot));
        REQUIRE(edgeMiss < .0001);
        REQUIRE(view.arrival > view.moon.event() && view.span >= view.arrival);
        auto endPos = view.sample(view.arrival);
        geoMiss = std::max(geoMiss, fabs(length(endPos.plot) - bodies[3].radiusKm - entryHeight));
        REQUIRE(geoMiss < .2);
        auto preEntry = view.sample(view.moon.event() + intercept);
        REQUIRE(length(preEntry.state.r - request.atAir.r) < .00001);
        REQUIRE(fabs(preEntry.fuel - request.fuel) < .0001);
        REQUIRE(g.armPlan(finite));
        REQUIRE(g.toEarth());
        while (g.phase == Phase::Space && ++steps < 135000)
            g.step({});
        REQUIRE(g.entering());
        g.descent.warp = 3;
        while (g.entering() && ++steps < 150000)
            g.step({});
        std::cout << "landed " << g.outpost() << " peak " << g.descent.peakLoad << " g, " << g.descent.peakHeat
                  << " heat, " << g.flight.propellant << " kg\n";
        REQUIRE(g.phase == Phase::Ground && g.outpost() && g.flight.propellant > 0.);
        REQUIRE(fabs(g.descent.peakLoad - landingForecast.peak) < .02);
        REQUIRE(g.descent.peakLoad < 7.5);
    }
    std::cout << "Maximum preview error, m: lunar entry " << plotMiss * 1000. << ", closest approach to Earth "
              << geoMiss * 1000. << ", across 10us at transition " << edgeMiss * 1000. << "\n";
    std::cout << "live error km " << actualError << " post-capture eccentricity " << residual << "\n";
    std::cout << cases << " transfers max error " << maxError << " km, total " << maxCost << " m/s, "
              << maxDelay / 86400. << " d, " << maxMS << " ms\n";
}
