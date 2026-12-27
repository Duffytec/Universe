#include "World.h"
#include <iostream>
#include <chrono>
using namespace tide;
#define NEED(c)                                                                                                \
    do {                                                                                                       \
        if (!(c)) {                                                                                            \
            std::cerr << __LINE__ << " failed " << #c << "\n";                                                 \
            std::exit(1);                                                                                      \
        }                                                                                                      \
    } while (0)
int main() {
    auto start = std::chrono::steady_clock::now();
    for (double target : {180., 220., 260., 300., 360., 400., 440., 500.}) {
        Ascent sim;
        sim.setup(22200., target);
        sim.tune(22200.);
        auto& e = sim.forecast;
        std::cout << "TGT " << target << " cutoff " << e.elapsed << " Apo " << e.high << " Peri " << e.low
                  << " vr " << e.vr << " fuel " << e.fuel << std::endl;
        if (target <= 400.)
            NEED(e.closed && fabs(e.high - target) < 2. && fabs(e.low - target) < 2.);
        else
            NEED(!e.closed);
    }
    std::cout << "8 on-pad solves: "
              << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count()
              << " ms\n";
    Game p;
    p.stage = 5;
    p.startLaunch();
    NEED(!p.launch.guided && !p.launch.running && p.launch.throttle == 0.);
    p.fireStage();
    NEED(p.launch.armed);
    Control c;
    c.move = 1.;
    for (int j = 0; j < 119; j++)
        p.step(c);
    NEED(p.launch.armed && p.launch.age == 0. && p.launch.fuel == 334000. && p.launch.throttle > .45 &&
         !p.launch.running);
    for (int j = 0; j < 270; j++)
        p.step(c);
    NEED(!p.launch.armed && p.launch.running && p.launch.altitude() > .001 && p.launch.pitch == 90.);
    c = {};
    c.wait = true;
    for (int j = 0; j < 60; j++)
        p.step(c);
    NEED(p.launch.activeWarp == 18. && p.launch.age > 9.);
    c.tilt = -1.;
    c.turn = -1.;
    for (int j = 0; j < 120; j++)
        p.step(c);
    NEED(p.launch.activeWarp == 1. && p.launch.pitch < 86. && p.launch.heading < 86.);
    p.launch.manual(true);
    c.wait = false;
    c.turn = 0.;
    p.step(c);
    NEED(!p.launch.program);
    auto path = std::filesystem::path("pilot.tmp");
    p.launch.turn.adjust(3, 3.5, -5.);
    p.launch.customTurn = true;
    Game q;
    NEED(p.save(path) && q.load(path));
    NEED(q.launch.customTurn && q.launch.turn.points[3].km == 25.5);
    std::filesystem::remove(path);
    for (int j = 0; j < 180; j++) {
        p.step({});
        q.step({});
    }
    NEED(length(p.launch.p.r - q.launch.p.r) < 1e-9);
    {
        // Reproducible keyboard flight: these are timed holds on Shift+Down,
        // no reads from the guidance or pitch table. Stage by eye on empty.
        Game g;
        g.stage = 5;
        g.startLaunch();
        auto& l = g.launch;
        l.setPower(1.);
        g.fireStage();
        constexpr double taps[][2] = {{18., 1.25},  {30., 8.5},   {50., 5.6},   {70., 7.},    {90., 7.1},
                                      {110., 5.6},  {130., 7.43}, {150., 6.02}, {170., 2.24}, {190., 1.85},
                                      {210., 1.57}, {230., 1.42}, {250., 1.30}, {270., 1.12}, {290., .94},
                                      {310., .76},  {330., .6},   {350., .15}};
        for (int i = 0; g.powered() && i < 120 * 432; ++i) {
            if (!l.level && l.age >= 125.55) {
                g.fireStage();
                l.setPower(1.);
            }
            Control keys;
            keys.sprint = true;
            for (auto& event : taps)
                if (l.age >= event[0] - event[1] * .5 && l.age < event[0] + event[1] * .5)
                    keys.tilt = -1.;
            g.step(keys);
            if (l.age >= 428.83)
                break;
        }
        NEED(g.powered() && !l.guided && !l.program && l.level);
        l.setPower(0.);
        g.fireStage();
        auto el = elements(l.p, gravityKm(0));
        std::cout << "Keyboard with no turn program: " << el.low - 6371. << " x " << el.high - 6371.
                  << " km, cutoff " << l.age << " s\n";
        NEED(g.phase == Phase::Space && el.closed && el.low > 6521.);
    }
    // Pilot uses only a height-to-pitch table, manual throttle, stage and
    // cut-off. No velocity or apoapsis feedback is allowed to steer it.
    for (int mode = 0; mode < 3; mode++) {
        Game g;
        g.stage = 5;
        g.startLaunch();
        auto& l = g.launch;
        l.manual(true);
        l.setPower(1.);
        g.fireStage();
        c = {};
        c.wait = true;
        int ticks = 0;
        while (g.powered() && l.fuel > 1.e-7 && ticks++ < 7000)
            g.step(c);
        NEED(!l.level && l.fuel < 1.e-6 && l.running);
        if (mode > 0) {
            c.wait = false;
            for (int i = 0; i < (mode == 1 ? 82 : 198); i++)
                g.step(c);
        }
        g.fireStage();
        NEED(l.level == 1);
        l.setPower(1.);
        c.wait = true;
        double cutoffAge = -1.;
        while (g.powered() && l.cutoff() > 0. && ticks++ < 22000) {
            double left = l.cutoffSeconds(g.flight.mass());
            if (left >= 0. && left < 2. && cutoffAge < 0.)
                cutoffAge = l.age + left;
            g.step(c);
        }
        NEED(cutoffAge > 0. && fabs(cutoffAge - l.age) < .05);
        NEED(g.powered() && !l.guided && l.program && l.fuel > 3000.);
        l.setPower(0.);
        auto el = elements(l.p, gravityKm(0));
        std::cout << "manual staging lag " << mode << " time=" << l.age << " Ap " << el.high - 6371. << " Pe "
                  << el.low - 6371. << " km fuel " << l.fuel << std::endl;
        g.fireStage();
        NEED(g.phase == Phase::Space && el.closed && el.low - 6371. > 185.);
        NEED(g.save(path) && q.load(path) && q.phase == Phase::Space);
        std::filesystem::remove(path);
    }
}
