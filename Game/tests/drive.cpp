#include "World.h"
#include "Gravity.h"
#include <iostream>
#include <chrono>
#include <cstdlib>
#include <stdexcept>
using namespace tide;
static void need(bool v, int i) {
    if (!v)
        throw std::runtime_error("drive failure line " + std::to_string(i));
}
#define CHECK(t) need(t, __LINE__)
int main(int argc, char** argv) {
    loadLunarStates(argv[1]);
    for (int i = 0; i < 4; ++i) {
        double f = Drive::force[i], speed = Drive::limit[i];
        auto d = Drive::advance({}, {0., f, 0.}, .8, speed, false);
        double rabbit = .8 * f / lightSpeed;
        CHECK(fabs(d.v.y - lightSpeed * tanh(rabbit)) < 1.e-7);
        CHECK(fabs(d.seconds - lightSpeed * sinh(rabbit) / f) < 1.e-10);
        CHECK(fabs(d.km.y - 2. * pow(lightSpeed * sinh(.5 * rabbit), 2.) / f) < 1.e-8);
        auto end = Drive::advance(d.v, {0., f, 0.}, 60., speed, false);
        CHECK(fabs(length(end.v) - speed) < 1.e-6);
        auto rest = Drive::advance(end.v, {0., f, 0.}, 60., speed, true);
        CHECK(length(rest.v) < 1.e-6);
        std::cout << Drive::names[i] << " " << end.v.y << " km/s, ship 60 s, solar reference " << end.seconds
                  << " s" << std::endl;
    }
    V v(13334., 150110., -2333.), a(4923., 1677., 225.);
    auto whole = Drive::advance(v, a, 11., .95 * lightSpeed, false);
    V total;
    double age = 0.;
    for (int j = 0; j < 1320; j++) {
        auto l = Drive::advance(v, a, tick, .95 * lightSpeed, false);
        v = l.v;
        total += l.km;
        age += l.seconds;
    }
    CHECK(length(v - whole.v) < 1.e-5 && length(total - whole.km) < .00005 &&
          fabs(age - whole.seconds) < 1.e-6);
    for (int i = 0; i < 4; i++) {
        Game g;
        g.stage = 5;
        g.board();
        g.phase = Phase::Space;
        g.ship.pos = landing;
        g.setParking();
        g.startCruise();
        g.cruisePos = V(0., au * .024, au);
        g.cruiseVector = {};
        g.velocity = 0.;
        g.drive.shift(i);
        Control x;
        x.move = 1.;
        for (int j = 0; j < 3880; ++j)
            g.step(x);
        CHECK(fabs(g.velocity - Drive::limit[i]) < 1.e-6);
        g.drive.shift(0);
        auto old = g.cruiseVector;
        Game free = g;
        auto acc = GravityField(0, g.earth).force(g.cruisePos);
        Control turn;
        turn.turn = 1.;
        for (int j = 0; j < 83; ++j) {
            g.step(turn);
            free.step({});
        }
        // Steering changes the fuselage attitude, never the velocity of
        // the coasting vehicle. Both should feel the Sun and planets.
        CHECK(length(g.cruiseVector - free.cruiseVector) < 1.e-8);
        CHECK(length(g.cruisePos - free.cruisePos) < 1.e-6);
        CHECK(length(g.cruiseVector - old) <= length(acc) * tick * 83 * 1.003);
        if (i < 3)
            CHECK((g.cruiseVector - old).Dot(unit(acc)) > length(acc) * tick * 83 * .92);
        if (i == 3) {
            auto file = std::filesystem::path("drive-sample.sav");
            g.drive.warp = 2;
            CHECK(g.save(file));
            Game h;
            CHECK(h.load(file) && h.drive.gear == 0 && h.drive.warp == 2);
            std::filesystem::remove(file);
            h.step({});
            g.step({});
            CHECK(fabs(h.drive.active - 72.) < 1.e-6 && fabs(h.velocity - g.velocity) < 1.e-7 &&
                  length(h.cruisePos - g.cruisePos) < 1.e-6);
        }
    }
    for (int sys : {0, 1, 2}) {
        Game g;
        g.stage = 5;
        g.system = sys;
        g.route = sys ? sys : 1;
        g.board();
        g.phase = Phase::Space;
        g.earth = 41567.;
        g.ship.pos = core + V(0., radius + 49., 0.);
        g.setParking();
        g.flight.attitude = Quaternion::view(2.3, .21) * Quaternion::axis({0., 0., 1.13});
        g.flight.omega = {.1, .05, .14};
        g.syncAttitude();
        g.startCruise();
        V v = g.cruiseVector, p = g.cruisePos;
        auto q = g.flight.attitude;
        for (int n = 0; n < 5; n++) {
            CHECK(g.resumeOrbit());
            CHECK(g.phase == Phase::Space && g.flight.epoch == g.earth);
            g.startCruise();
        }
        CHECK(length(g.cruisePos - p) < 2.e-6 && length(g.cruiseVector - v) < 1.e-7);
        CHECK(length(g.flight.attitude.turn({1., 0., 0.}) - q.turn({1., 0., 0.})) < 1.e-8);
        CHECK(length(g.flight.omega - V(.1, .05, .14)) < 1.e-8);
        g.cruiseVector.x += 300.;
        CHECK(g.localOrbit().status == Game::LocalOrbit::AboveLimit && !g.resumeOrbit() && g.deep());
        g.cruisePos += V(3.e6, 0., 0.);
        CHECK(g.localOrbit().status == Game::LocalOrbit::Far && !g.resumeOrbit() && g.deep());
    }
    // A sudden change of destination can only bend the flight path with
    // bounded momentum change. A moving ship cannot turn in one tick.
    {
        V a(0., .81 * lightSpeed, 0.), b(.38 * lightSpeed, -.52 * lightSpeed, .18 * lightSpeed);
        auto k = Drive::approach(a, b, 470., tick);
        auto momentum = [](V v) { return v * gammaOf(length(v) / lightSpeed); };
        CHECK(fabs(length(momentum(k.v) - momentum(a)) - 470. * k.seconds) < 1.e-6);
        CHECK(length(k.v - a) < 4.);
        auto longRun = Drive::approach(a, b, 30999., 36.);
        V v = a, travel{};
        double t = 0.;
        for (int i = 0; i < 4320; i++) {
            auto s = Drive::approach(v, b, 30999., tick);
            v = s.v;
            travel += s.km;
            t += s.seconds;
        }
        CHECK(length(v - b) < 1.e-6 && length(travel - longRun.km) < .0002 &&
              fabs(t - longRun.seconds) < 1.e-7);
    }
    for (double date : {0., 8399103.}) {
        Game g;
        g.earth = g.proper = date;
        g.stage = 5;
        g.board();
        g.phase = Phase::Space;
        g.ship.pos = core + V(0., 6671. / orbitalScale(0), 0.);
        g.setParking();
        auto p = g.orbitState();
        auto conic = elements(p, gravityKm(0));
        g.startCruise();
        g.drive.warp = 4;
        Game slow = g;
        slow.drive.warp = 2;
        auto begin = std::chrono::steady_clock::now();
        double worst = 0., end = date + conic.period;
        int steps = 0;
        while (g.earth < end && steps++ < 2400) {
            g.cruise({}, std::min(tick, (end - g.earth) / 3600.));
            V r = g.cruisePos - positionOf(3, g.earth);
            worst = std::max(worst, fabs(length(r) - 6671.));
            if (g.earth > end - 1.e-6)
                break;
        }
        auto error = length(g.cruisePos - positionOf(3, g.earth) - earthFrame(date).global(p.r));
        std::cout << "Free heliocentric coast, one Earth orbit at 300 km  steps " << steps << " radial error "
                  << worst << " km positional error " << error << " km" << std::endl;
        auto timing =
            std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - begin).count();
        int low = 0;
        while (slow.earth < end - 1.e-6 && low++ < 9400)
            slow.cruise({}, std::min(tick, (end - slow.earth) / 72.));
        double mismatch = length(g.cruisePos - slow.cruisePos);
        std::cout << "3600x vs 72x at the same epoch: " << mismatch * 1000. << " m, average " << timing / steps
                  << " us per high-warp physics tick" << std::endl;
        CHECK(worst < .025 && error < .090 && steps < 190);
        CHECK(mismatch < .012 && low < 9400);
    }
    {
        Game g;
        g.stage = 5;
        g.board();
        g.phase = Phase::Space;
        g.ship.pos = core + V(0., 2000012. / orbitalScale(0), 0.);
        g.setParking();
        V relative = g.flight.velocity;
        g.earth = g.proper = tick;
        g.coast({}, tick);
        V frame = positionOf(3, g.earth + .5) - positionOf(3, g.earth - .5);
        CHECK(g.deep() && length(g.cruiseVector - earthFrame(0.).global(relative) - frame) < .000001);
    }
    for (double date : {0., 68531., 96531., 1234891., 3456791., 8673957., 30025769., 864000000.}) {
        Game g;
        g.earth = g.proper = date;
        g.stage = 5;
        g.board();
        g.phase = Phase::Space;
        g.ship.pos = landing;
        g.setParking();
        CHECK(fabs(length(saturnMouth(date) - positionOf(6, date)) - 463000.) < .0001);
        double range = length(saturnMouth(date) - g.positionKm());
        CHECK(range > 7. * au && range < 12. * au);
        if (!date) {
            auto course = unit(positionOf(6, date) - g.positionKm());
            std::cout << "Inertial axis " << course.x << " " << course.y << " " << course.z << std::endl;
        }
        g.command(Command::Pilot);
        CHECK(g.deep() && g.autoNav && g.drive.gateTarget);
        g.drive.warp = 4;
        int ticks = 0;
        while (!g.transit() && g.autoNav && ticks++ < 13000)
            g.step({});
        if (!date) {
            auto host = unit(positionOf(6, g.earth) - saturnMouth(g.earth));
            auto look = forward(g.ship.yaw, g.ship.pitch);
            std::cout << "Host direction " << host.x << " " << host.y << " " << host.z << " angle "
                      << acos(host.Dot(look)) * 180. / pi << " deg" << std::endl;
        }
        std::cout << "Epoch " << date << " " << range / au << " AU t " << g.earth - date << " proper "
                  << g.proper - date << " ticks " << ticks << " gap "
                  << length(saturnMouth(g.earth) - g.cruisePos) - mouthKm << " v " << g.velocity << " auto "
                  << g.autoNav << std::endl;
        CHECK(g.transit() && fabs(length(g.cruisePos - saturnMouth(g.earth)) - mouthKm) < .01);
    }
    if (argc > 2) {
        int count = std::clamp(std::atoi(argv[2]), 1, 4096), failures = 0;
        Random rng{4711};
        for (int i = 0; i < count; ++i) {
            Game g;
            g.stage = 5;
            g.board();
            g.phase = Phase::Space;
            g.earth = g.proper = rng.range(0., 3.e8);
            g.ship.pos = core + unit(V(rng.next() - .5, rng.next() - .5, rng.next() - .5)) *
                                    ((6371. + rng.range(140., 520.)) / orbitalScale(0));
            g.setParking(i % 2);
            g.flight.kit.pick = {i % 3, i / 3 % 3, i / 9 % 3, i / 27 % 3, i / 81 % 3};
            g.flight.propellant = g.flight.kit.capacity();
            g.flight.cargo = 6200. * rng.next();
            g.boost = (i % 7 < 2);
            g.drive.gear = (i / 13 % 4 == 0) ? 2 : 3;
            auto start = g.earth;
            constexpr int targets[] = {0, 1, 2, 4, 5, 6, 7, 8, 13};
            bool portal = i % 2;
            int focus = portal ? 6 : targets[(i / 2) % 9];
            if (portal)
                g.pursueGate(true);
            else {
                g.targetBody(focus);
                g.startCruise();
                g.command(Command::Pilot);
            }
            g.drive.warp = 4;
            int ticks = 0;
            while (g.deep() && g.autoNav && ticks++ < 12000)
                g.step({});
            double gap = length(g.cruisePos - (portal ? saturnMouth(g.earth) : positionOf(focus, g.earth)));
            bool ok = portal ? g.transit() : g.deep() && !g.autoNav && gap / bodies[focus].radiusKm < 5.;
            if (!ok) {
                ++failures;
                if (failures <= 12)
                    std::cout << "stress fail " << i << " epoch " << start << " target " << focus << " range "
                              << gap << " v " << g.velocity << " ticks " << ticks << " state " << g.message
                              << std::endl;
            }
        }
        std::cout << "stress: " << (count - failures) << "/" << count << " approaches" << std::endl;
        CHECK(!failures);
    }
}
