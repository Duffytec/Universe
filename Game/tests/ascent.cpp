#include "World.h"
#include <cstdio>
#include <stdexcept>
#include <iostream>
using namespace tide;
void check(bool c, const char* name) {
    if (!c)
        throw std::runtime_error(name);
}
int main() {
    double q = 0, peak = 0, simErr = 0, miss = 0;
    int failures = 0, approved = 0;
    double del[2] = {};
    for (double load : {0., 3000., 6000., 10000., 18000.})
        for (double angle : {0., 30., 90., 135., 180., 225., 270., 330.})
            for (double h : {180., 220., 300., 350., 400., 450., 500.}) {
                Ascent s;
                double mass = 22200. + load;
                s.setup(mass, h, angle);
                bool ok = s.reachable;
                s.running = true;
                auto result = Ascent::Flying;
                while (result == Ascent::Flying) {
                    result = s.integrate({}, .05, mass);
                    peak = std::max(peak, s.acceleration);
                    q = std::max(q, s.maxQ);
                }
                auto e = elements(s.p, gravityKm(0));
                double err = std::max(fabs(e.low - 6371. - h), fabs(e.high - 6371. - h));
                bool achieved = result == Ascent::Release && err < 3.;
                if ((ok != achieved) || (!load && angle == 90 && h <= 400 && !achieved)) {
                    if (failures++ < 15)
                        std::cout << "mismatch " << load << " " << angle << " " << h << " predicted " << ok
                                  << " actual " << achieved << " error " << err << " km Q " << s.maxQ
                                  << " fuel " << s.fuel << '\n';
                }
                if (ok) {
                    ++approved;
                    simErr = std::max(simErr, fabs(s.fuel - s.predicted));
                    miss = std::max(miss, err);
                }
                if ((angle == 90. || angle == 270.) && !load)
                    std::cout << (angle == 90 ? "E " : "W ") << h << "km in " << s.age << "s " << s.fuel
                              << "kg left. error " << err << ", reachable " << ok << "\n";
                if (h == 220 && !load && (angle == 90. || angle == 270.))
                    del[angle == 90 ? 0 : 1] = s.fuel;
            }
    std::cout << "predicted viable " << approved << "/280, worst apsis offset " << miss
              << " km, preview mass error " << simErr << "kg; max Q " << q << "Pa max g " << peak
              << " mismatches " << failures << std::endl;
    check(approved > 40 && !failures && del[0] > del[1] + 4000 && q < 39000., "preview");
    Game g;
    g.stage = 5;
    g.body.pos = pads[0] + V(0, 0, 3.);
    g.command(Command::Alternate);
    check(g.powered() && !g.launch.running && g.launch.reachable, "on pad");
    check(!g.launch.guided && g.launch.throttle == 0., "pilot at launch");
    g.command(Command::Pilot);
    g.fireStage();
    g.launch.warp = 3;
    while (g.powered() && g.launch.age < 172.)
        g.step({});
    check(g.launch.level == 1 && g.launch.age > 171, "stage 2");
    auto path = std::filesystem::temp_directory_path() / "far_tide_stage_test.sav";
    check(g.save(path), "saving");
    Game b;
    check(b.load(path) && b.powered(), "load");
    std::filesystem::remove(path);
    while (g.powered()) {
        g.step({});
        b.step({});
    }
    check(g.phase == Phase::Space && b.phase == g.phase && length(g.ship.pos - b.ship.pos) < 1.e-8, "replay");
    auto final = g.orbitState();
    check(length(final.v - g.launch.p.v) < 1.e-11 && length(final.r - g.launch.p.r) < 1.e-9 &&
              g.flight.propellant == 9600.,
          "release");
    auto e = elements(final, gravityKm(0));
    double dv = g.flight.budget(false);
    g.step({}, 5.);
    check(fabs(g.flight.budget(false) - dv) < 1.e-6 && length(final.r - g.orbitState().r) > 30., "inertial");
    std::cout << "handoff " << e.low - 6371. << " x " << e.high - 6371. << " km, inertial speed "
              << length(final.v) << " km/s, no impulse" << std::endl;
    Game c;
    c.stage = 5;
    c.startLaunch(true);
    c.fireStage();
    c.command(Command::Pilot);
    for (int i = 0; i < 100; i++)
        c.step({});
    Control controls;
    controls.tilt = -1;
    controls.move = -1;
    for (int i = 0; i < 60; i++)
        c.step(controls);
    check(!c.launch.guided && c.launch.throttle < .85 && c.launch.pitch < 89., "manual");
    c.fireStage();
    check(c.launch.level == 1 && c.powered(), "separation");
    c.command(Command::Recall);
    check(c.mode == Mode::Foot && !c.powered(), "abort");
    check(fabs(atmosphere(0.).density - 1.225) < .001 && fabs(atmosphere(11000.).pressure - 22700) < 100 &&
              atmosphere(130000.).density == 0.,
          "atmosphere");
}
