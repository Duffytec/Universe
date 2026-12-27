#include "World.h"
#include <iostream>
#include <stdexcept>
using namespace tide;
void check(bool ok, const char* msg) {
    if (!ok)
        throw std::runtime_error(msg);
}
Game parked(int s) {
    Game g;
    g.stage = 5;
    g.system = g.route = s;
    g.phase = Phase::Space;
    g.mode = Mode::Ship;
    g.focus = central(s);
    g.ship.pos = gate + unit(landing - gate) * (throat + .24);
    g.toGate = false;
    g.setParking(true);
    return g;
}
void restore(Game& g) {
    auto path = std::filesystem::path("vertical.tmp.test");
    check(g.save(path), "save");
    Game a;
    check(a.load(path), "restore");
    std::filesystem::remove(path);
    check(length(a.ship.pos - g.ship.pos) < 1.e-7 && length(a.pad() - g.pad()) < 1.e-7 &&
              length(a.luna.radar.speed - g.luna.radar.speed) < 1.e-7 && a.luna.program == g.luna.program &&
              fabs(a.flight.propellant - g.flight.propellant) < .0001,
          "restore position/fuel");
    g = std::move(a);
}
int main(int argc, char** argv) {
    check(argc >= 2, "assets");
    loadLunarStates(argv[1]);
    Control fast;
    fast.wait = true;
    for (int s : {1, 2}) {
        auto g = parked(s);
        g.requestApproach();
        check(g.approach.requested && g.autoNav && !g.toGate, "routing");
        restore(g);
        for (int k = 0; k < 3600 && g.phase == Phase::Space; k++)
            g.step({});
        check(g.lowFlight() && g.luna.program == Lander::Hand, "entry was not manual");
        double start = g.flight.propellant;
        restore(g);
        double before = g.luna.radar.speed.y;
        for (int k = 0; k < 42; k++) {
            Control c;
            c.move = 1.;
            c.strafe = 1.;
            c.tilt = -1.;
            g.step(c);
        }
        check(g.luna.radar.speed.y > before + .12 && g.luna.bank > .2 && g.luna.pitch < -.19 &&
                  g.flight.propellant < start,
              "stick and fuel");
        g.luna.throttle = 0.;
        for (int k = 0; k < 2000 && !g.luna.crash; k++)
            g.step(fast);
        check(g.luna.crash, "hard impact");
        restore(g);
        g.command(Command::Recall);
        check(!g.luna.crash && g.luna.radar.height > 950. && fabs(start - g.flight.propellant) < .01,
              "restart");
        g.command(Command::Pilot);
        for (int k = 0; k < 2600 && g.lowFlight() && !g.luna.crash; k++) {
            g.step(fast);
            if (k == 304)
                restore(g);
        }
        auto r = g.luna.radar;
        std::cout << "Guided " << s << " elapsed " << g.proper << " s. Position " << g.ship.pos.x << " "
                  << g.ship.pos.y << " " << g.ship.pos.z << " h " << r.clearance << " v " << r.speed.y
                  << " drift " << r.lateral << " fuel " << g.flight.propellant << std::endl;
        check(g.phase == Phase::Ground && flat(g.pad(), pads[s]) < .8, "touchdown");
        check(g.flight.propellant < start - 200., "consumption");
        restore(g);
        g.body.pos = g.pad() + V(0., 0., 4.47);
        g.command(Command::Alternate);
        check(g.luna.seated && g.lowFlight() && g.luna.program == Lander::Hand, "pilot board");
        restore(g);
        g.command(Command::Recall);
        check(g.phase == Phase::Ground, "leave");
        g.body.pos = g.pad() + V(0., 0., 4.47);
        g.command(Command::Alternate);
        for (int j = 0; j < 360; j++) {
            Control c;
            c.move = 1.;
            g.step(c);
            if (j == 257)
                std::cout << "At t=2.15 height " << g.ship.pos.y << " v " << g.luna.radar.speed.y << std::endl;
        }
        std::cout << "By hand altitude " << g.ship.pos.y << " rate " << g.luna.radar.speed.y << " phase "
                  << int(g.phase) << " throttle " << g.luna.throttle << std::endl;
        check(!g.luna.seated && g.ship.pos.y > 3.5 && g.luna.radar.speed.y > 3., "manual takeoff");
        restore(g);
        g.command(Command::Pilot);
        int t = 0;
        for (; t < 2700 && g.lowFlight() && !g.luna.crash; t++)
            g.step(fast);
        check(g.phase == Phase::Space && g.flight.valid && !g.approach.requested &&
                  length(g.ship.pos - landing) < .0001,
              "climb");
        std::cout << "Climb " << s << " fuel " << g.flight.propellant << " frames " << t << std::endl;
        restore(g);
        // Local hand-flown touchdown, offset from the corridor. No assist.
        g.startVertical(false);
        g.ship.pos = pads[s] + V(2., 3., 1.5);
        g.luna.radar.speed = {0., -1.12, 0.};
        g.syncVertical();
        g.luna.nozzle = g.luna.throttle = g.luna.radar.gravity * g.flight.mass() / g.flight.thrust(false);
        Control trim;
        trim.jump = true;
        for (int j = 0; j < 520 && g.lowFlight() && !g.luna.crash; j++)
            g.step(trim);
        check(g.phase == Phase::Ground && flat(g.pad(), pads[s]) > 2.48 && flat(g.pad(), pads[s]) < 2.53,
              "manual landing");
        restore(g);
        g.body.pos = g.pad() + V(0., 0., 4.08);
        check(g.interact().type == Target::Ship, "offset interaction");
        g.command(Command::Use);
        for (int j = 0; j < 750; j++)
            g.step({});
        check(g.phase == Phase::Space, "original lift service");
    }
    int count = 0, refused = 0;
    int rounds = argc > 2 ? atoi(argv[2]) : 1;
    Random rng{1234u};
    for (int j = 0; j < rounds; j++)
        for (int s : {1, 2})
            for (int kit = 0; kit < 27; kit++) {
                auto g = parked(s);
                g.earth = g.proper = rng.range(0., 150000.);
                g.flight.kit.pick = {kit / 9, kit / 3 % 3, kit % 3, 0, 0};
                g.boost = j % 2;
                g.flight.propellant = g.flight.kit.capacity();
                g.flight.cargo = rng.range(0., j ? 4800. : 800.);
                g.requestApproach();
                if (!g.approach.requested) {
                    ++refused;
                    continue;
                }
                g.startVertical(false);
                g.command(Command::Pilot);
                for (int k = 0; k < 3400 && g.lowFlight() && !g.luna.crash; k++)
                    g.step(fast);
                if (g.phase != Phase::Ground) {
                    auto& r = g.luna.radar;
                    std::cout << "failed s " << s << " kit " << kit << " t " << g.luna.time << " y "
                              << g.ship.pos.y << " xz " << g.ship.pos.x << " " << g.ship.pos.z << " v "
                              << r.speed.y << " horizontal " << r.lateral << " kg " << g.flight.mass()
                              << " thrust " << g.flight.thrust(g.boost) << std::endl;
                }
                check(g.phase == Phase::Ground, "module test");
                ++count;
            }
    std::cout << "Module landings " << count << " below thrust or fuel margin " << refused << std::endl;
}
