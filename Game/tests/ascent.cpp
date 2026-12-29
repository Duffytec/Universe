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
    // Compare independent, world-space states before and after injection.
    // A copied launch velocity in a different tangent plane is not a valid
    // transfer even when the new orbit happens to be circular.
    double lowest = 1000., highest = 0.;
    for (int id = 1; id <= spaceports; ++id) {
        Game first;
        first.stage = 5;
        first.body.pos = pads[0] + V(0., 0., 2.7);
        first.chooseRange(id);
        double transit = first.rangeTime(id);
        auto now = first.earth;
        first.command(Command::Use);
        auto& l = first.launch;
        auto& port = l.port();
        check(first.powered() && l.guided && !l.running && l.rangeId == id &&
                  length(first.ship.pos - port.deck) < 1.e-6 && fabs(first.earth - now - transit) < 1.e-6,
              "range transport");
        auto padFrame = first.flightFrame(), fixed = earthFrame(first.parkingEpoch());
        auto normal = earthFrame(first.earth).geographic(padFrame.global(unit(l.p.r)));
        check(length(normal - port.place.normal()) < 1.e-9 && l.reachable && length(l.indicator()) < 1.e-9,
              "pad site");
        for (V axis : {V(1, 0, 0), V(0, 1, 0), V(0, 0, 1)})
            check(length(padFrame.global(axis) - fixed.global(port.toOrbit.turn(axis))) < 1.e-9,
                  "geographic rotation");
        V camera = first.eye();
        double eyeHeight = (length(l.cameraKm(camera - first.ship.pos)) - bodies[3].radiusKm) * 1000.;
        check(std::abs(eyeHeight - camera.y) < .01, "deck camera height");
        double padSpeed = length(l.p.v) * 1000.;
        lowest = std::min(lowest, padSpeed);
        highest = std::max(highest, padSpeed);
        check(std::abs(padSpeed - 7.292115e-2 * bodies[3].radiusKm * std::cos(port.place.lat)) < 1.e-6, "spin");
        first.fireStage();
        check(!first.chooseRange(id % spaceports + 1), "in flight transfer");
        l.warp = 3;
        for (int j = 0; j < 18000 && first.powered(); ++j) {
            first.step({});
            if (first.powered() && j % 41 == 0) {
                V offset = first.eye() - first.ship.pos;
                double rise = 1000. * (length(l.cameraKm(offset)) - length(l.p.r));
                check(fabs(rise) <= length(offset) + port.deck.y + .00001, "orbital eye parallax");
            }
        }
        auto state = first.orbitState();
        auto local = elements(state, gravityKm(0));
        double inc = first.tiltToPrimary(unit(state.r.Cross(state.v)));
        check(first.phase == Phase::Space && local.closed && std::abs(inc - std::abs(port.place.lat)) < .00002,
              "prograde inclination");
        check(std::abs(local.low - bodies[3].radiusKm - l.target) < 3. &&
                  std::abs(local.high - bodies[3].radiusKm - l.target) < 3.,
              "prograde orbit");
        check(length(fixed.global(state.v) - padFrame.global(l.p.v)) < 1.e-10 &&
                  length(fixed.global(state.r) - padFrame.global(l.p.r)) < 1.e-8 &&
                  length(fixed.global(first.flight.attitude.turn({0, 0, -1})) -
                         padFrame.global(l.direction())) < 1.e-7,
              "continuous separation");
        std::cout << port.code << " " << padSpeed << "m/s pad spin, " << inc * 180 / pi << " deg, "
                  << local.low - bodies[3].radiusKm << " / " << local.high - bodies[3].radiusKm << " km, "
                  << l.fuel << " kg\n";
    }
    check(highest - lowest > 90., "launch site impact");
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
    check(length(final.v - g.launch.port().toOrbit.turn(g.launch.p.v)) < 1.e-11 &&
              length(final.r - g.launch.port().toOrbit.turn(g.launch.p.r)) < 1.e-9 &&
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
