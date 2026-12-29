#include "World.h"
#include "RangeDeck.h"
#include <iostream>
#include <stdexcept>
#include <chrono>
#include <sstream>
using namespace tide;
void need(bool c, const char* why) {
    if (!c)
        throw std::runtime_error(why);
}
using Clock = std::chrono::steady_clock;
Game orbit(int n) {
    Game g;
    g.stage = 5;
    g.boost = n % 2;
    if (n == 3 || n == 4) {
        g.work.store = components(3500., 870.);
        g.body = {pads[0] + V(0., 0., 6.)};
        Order a;
        a.product = Plate;
        a.feed = Feed::Steel;
        a.socket = Hull;
        need(g.print(a) && g.flight.cargo > 100., "load steel");
    }
    if (n < 2 || n == 5) {
        g.board();
        g.phase = Phase::Space;
        g.ship.pos = landing;
        g.setParking();
    } else {
        g.startLaunch(true);
        g.fireStage();
        g.launch.warp = 3;
        while (g.powered())
            g.step({});
    }
    if (n == 4 || n == 5)
        g.flight.plan.insert(n == 4 ? 1450. : 15., {n == 4 ? -180. : -430., 0., 0.});
    else
        g.planReturn();
    return g;
}
static Game restored(const Game& g) {
    Game b;
    const auto path = std::filesystem::path("recovery-reentry.sav");
    need(g.save(path), "save");
    need(b.load(path), "load");
    std::filesystem::remove(path);
    return b;
}
int main(int argc, char** argv) {
    if (argc > 1)
        loadRelief(argv[1]);
    for (int i = 1; i <= spaceports; ++i) {
        const auto& port = spaceport(i);
        Game g;
        g.stage = 5;
        auto point = port.place;
        need(g.expedition(point) && g.outpost() && g.launch.rangeId == i, "transfer to port");
        need(g.interact().type == Target::Ship, "in reach of airlock");
        need(fabs(g.floorAt(g.body.pos) - RangeDeck::top) < .001, "deck support");
        need(restored(g).pad() == g.pad(), "restore pontoon berth");
        Game pilot = g;
        double now = pilot.earth;
        pilot.command(Command::Alternate);
        need(pilot.powered() && !pilot.launch.guided && fabs(pilot.earth - now - 42.) < 1.e-6,
             "local manual launch");
        g.body.pos = V(port.deck.x + 36., RangeDeck::top, port.deck.z + 8.5);
        g.body.yaw = -pi * .5;
        Control walk;
        walk.move = 1.;
        for (int j = 0; j < 2400 && g.body.pos.x > port.deck.x + 10.; ++j) {
            g.step(walk);
            need(std::abs(g.body.pos.y - RangeDeck::top) < .052 && g.swim.wet < .05, "walk service gangway");
        }
        need(g.body.pos.x < port.deck.x + 11., "reached launch tower");
        need(!g.clearSurface(port.deck, g.body.pos, Mode::Foot), "solid clamp");
        g.body = {{port.deck.x + 41., RangeDeck::top, port.deck.z + 22.}, pi};
        for (int k = 0; k < 1440 && g.body.pos.z < port.deck.z + 40.; ++k)
            g.step(walk);
        need(g.swim.wet > .62 && g.body.pos.z > port.deck.z + 39., "swim off the sea ramp");
        walk.move = -1.;
        for (int k = 0; k < 1620 && g.body.pos.z > port.deck.z + 22.; ++k)
            g.step(walk);
        need(g.swim.wet < .04 && g.body.pos.z < port.deck.z + 22.1, "reboard the pontoon");
        for (int n = 0; n <= 20; ++n) {
            V q = port.deck + V(41., -3., 24. + .7 * n);
            need(std::abs(g.floorAt(q) - (RangeDeck::top - .22 * n)) < .002, "boarding ramp");
        }
    }
    double worst = 0., duration = 0., peak = 0., chute = 0.;
    int sea = 0, land = 0;
    for (int n = 0; n < 6; ++n) {
        Game g = orbit(n);
        need(g.armPlan(), "arm");
        auto program = g.flight.project(g.orbitState(), 0, g.boost);
        auto leg = program.after[0];
        auto apsis = elements(leg, gravityKm(0));
        double arc = 0.;
        need(n >= 4 || fabs(apsis.low - bodies[3].radiusKm - 48.) < .5, "return preset");
        need(interceptHeight(leg, gravityKm(0), bodies[3].radiusKm + 100., 7200., arc), "intercept");
        double onset = g.earth + program.program[0].wait + program.program[0].duration + arc;
        auto before = Clock::now();
        auto forecasted = forecast({kepler(leg, arc, gravityKm(0)), g.flight.epoch, onset,
                                    g.flight.propellant - g.flight.flow(g.boost) * program.program[0].duration,
                                    g.flight.cargo, g.boost});
        double latency = std::chrono::duration<double>(Clock::now() - before).count();
        need(forecasted.result == Entry::Contact && forecasted.locations.size() >= 3, "landing prediction");
        for (int i = 0; i < 12000 && g.phase == Phase::Space; ++i) {
            if (!g.flight.plan.armed)
                g.flight.warp = 5;
            g.step({});
        }
        auto& a = g.descent;
        need(g.entering() && fabs(a.altitude - 100000.) < .02 && fabs(onset - g.earth) < .01,
             "warp crossed interface");
        a.warp = 3;
        bool saved = false;
        for (int i = 0; i < 12500 && g.entering(); ++i) {
            g.step({});
            if (g.entering() && a.speed > 200. && a.canopy == 0.) {
                V wind = a.p.v - groundSpin().Cross(a.p.r);
                auto frame = earthFrame(g.earth, g.location(), gridNorth(g.ship.pos));
                wind = unit(frame.local(earthFrame(g.flight.epoch).global(wind)));
                auto axes = g.airAxes();
                need(length(axes.up - V(0., 1., 0.)) < 1.e-5 && length(unit(axes.wind) - wind) < 1.e-5 &&
                         fabs(axes.wind.y * 1000. + a.down) < .01,
                     "entry artificial horizon and vertical airspeed");
                auto local = g.flight.attitude.local(wind);
                need(fabs(local.x) < 1.e-4 && fabs(local.y + sin(a.attack * pi / 180.)) < 1.e-4,
                     "wind frame follows bank and attack");
            }
            if (!saved && a.age > (n % 2 == 0 ? 165. : 540.)) {
                double clock = g.earth, pressure = a.pressure;
                g = restored(g);
                need(g.entering() && clock == g.earth && a.pressure == pressure, "resume heating");
                saved = true;
            }
            if (a.canopy > .001)
                chute = std::max(chute, a.load);
        }
        need(g.phase == Phase::Ground && g.outpost() && g.mode == Mode::Foot, "touchdown");
        auto model = forecasted.locations.back();
        double miss = flightDistance(geography(g.pad()), {atan2(model.z, model.x), asin(model.y)});
        double timing = fabs(g.earth - onset - forecasted.duration);
        worst = std::max(worst, miss);
        duration = std::max(duration, timing);
        std::cout << "flight " << n << " landing " << geography(g.pad()).lon * 180 / pi << " / "
                  << geography(g.pad()).lat * 180 / pi << ", ground " << g.pad().y << "m, after " << a.age
                  << "s " << a.speed << " m/s, max " << a.peakLoad << "g " << a.peakHeat / 1.e6 << " MW/m2, "
                  << a.heatLoad / 1.e6 << "MJ/m2, preview " << latency * 1000. << "ms, miss " << miss << "m "
                  << timing << "s" << std::endl;
        if (n < 4)
            peak = std::max(peak, a.peakLoad);
        if (g.pad().y < -2.)
            sea++;
        else
            land++;
        need(saved && a.canopy > .999 && a.speed < 1.1 && a.load < 1.5 && a.peakHeat > 7.e5, "guided entry");
        need(miss < 80. && timing < 1.1, "prediction drift");
        if (n == 3 || n == 4)
            need(g.flight.cargo > 100. && flat(g.work.find(1)->p, g.pad()) < 2., "cargo followed");
        auto landing = geography(g.pad());
        g = restored(g);
        need(g.outpost() && flightDistance(landing, geography(g.pad())) < .1 &&
                 g.interact().type == Target::Ship,
             "landed save");
        auto arrival = g.earth;
        double delay = g.rangeTime(g.selectedRange());
        Game recovered = g;
        recovered.command(Command::Recall);
        need(!recovered.outpost() && recovered.mode == Mode::Foot && flat(recovered.body.pos, initial) < .1,
             "rescue");
        g.command(Command::Use);
        need(g.powered() && !g.launch.running && g.launch.guided && g.flight.valid && !g.outpost(),
             "return to pad");
        need(std::abs(g.earth - arrival - delay) < 1.e-4, "transport time");
        V now = earthFrame(g.earth).geographic(g.flightFrame().global(unit(g.orbitState().r)));
        need(length(now - g.launch.port().place.normal()) < 1.e-5 &&
                 length(g.ship.pos - g.launch.port().deck) < .01,
             "launch position");
    }
    std::cout << "sea " << sea << " land " << land << "; largest miss " << worst << "m and " << duration
              << "s; nominal peak " << peak << "g, chute " << chute << "g" << std::endl;
    need(land && sea && peak < 6. && chute < 3.4, "entry coverage");
    Game bad;
    bad.stage = 5;
    bad.startEntry({{0., 6471., 0.}, {0., -2.1, -6.9}});
    bad.descent.warp = 3;
    for (int i = 0; i < 9000 && bad.entering(); ++i)
        bad.step({});
    need(!bad.outpost() && bad.phase == Phase::Ground, "emergency escape");
    Game skip;
    skip.stage = 5;
    skip.startEntry({{0., 6471., 0.}, {0., .3, 7.9}});
    skip.step({}, .1);
    need(skip.phase == Phase::Space && length(skip.flight.velocity) > .5, "skip");
    Game control;
    control.stage = 5;
    control.startEntry({{0., 6471., 0.}, {0., -.32, 7.45}});
    control.command(Command::Pilot);
    Control c;
    c.turn = -1.;
    c.tilt = 1.;
    control.step(c, .5);
    need(control.descent.bank < -20. && control.descent.attack > 39., "bank and lift");
    control.command(Command::Recall);
    need(control.phase == Phase::Ground, "cancel");
    std::istringstream invalid("ENTRY 0 0 0 0 0 0 -1 0 0 5 2 0 0 0 0 0 0 0 -3 1 0");
    Entry a;
    need(!a.loadFrom(invalid), "invalid load");
}