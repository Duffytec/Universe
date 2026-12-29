#include "World.h"
#include "Practice.h"
#include "Landscape.h"
#include <iostream>
#include <chrono>
#include <vector>

using namespace tide;
#define CHECK(q)                                                                                               \
    do {                                                                                                       \
        if (!(q)) {                                                                                            \
            std::cerr << "line " << __LINE__ << " failed: " << #q << "\n";                                     \
            return 1;                                                                                          \
        }                                                                                                      \
    } while (0)
void run(Game& g, Control c, double t) {
    for (int i = 0; i < int(std::round(t / tick)); ++i)
        g.step(c);
}
int main(int argc, char** argv) {
    CHECK(argc > 1);
    loadRelief(argv[1]);
    loadLunarStates(argv[1]);
    for (int i = 0; i < Quad::Count; ++i) {
        Game machine;
        startExercise(machine, Exercise::Quad);
        for (int k = 0; k < i; ++k)
            machine.changeQuad(1);
        auto& d = machine.quad;
        CHECK(int(d.type) == i && d.stopped && d.rpm() < 1.);
        const auto& p = d.spec();
        CHECK(std::abs(machine.drone.pos.y - machine.floorAt(machine.drone.pos) - p.skids) < .0001);
        CHECK(std::abs(p.thrust(p.maxSpeed) - p.peak) < .00000001);
        for (int k = 0; k < 101; ++k) {
            const double r = p.maxSpeed * k * .01;
            CHECK(std::abs(p.motor(p.thrust(r)) - r) < .00001);
        }
        const V roof = machine.drone.pos;
        run(machine, {}, .5);
        CHECK(std::abs(machine.drone.pos.y - roof.y) < .004);
        machine.switchMotors();
        Control jump{};
        jump.lift = .81;
        run(machine, jump, .8);
        double gain = machine.drone.pos.y - roof.y;
        CHECK(gain > .61 && d.velocity.y > 1.1);
        machine.changeQuad(1);
        CHECK(int(d.type) == i);
        // Start all three in identical air over the same surveyed lane.
        machine.drone = {{14., 65., -4.}, 0., -.14};
        d.start(machine.drone);
        const auto rpm = d.rpm();
        d.plant(d.speed, 1. / 240., 0.);
        CHECK(length(d.acceleration) < 1.e-6 && length(d.omega) < 1.e-7);
        if (d.type == Quad::Micro)
            CHECK(rpm > 16680. && rpm < 16710.);
        const V start = machine.drone.pos;
        run(machine, {}, 5.);
        double drift = length(start - machine.drone.pos);
        CHECK(drift < 1.14 && std::abs(machine.drone.pos.y - start.y) < .103);
        Control c{};
        c.move = 1.;
        run(machine, c, 2.5);
        const double speed = -d.velocity.z;
        std::cout << p.name << " trim " << rpm << " rpm, liftoff " << gain << " m, hover drift " << drift
                  << " m, 2.5s forward " << speed << " m/s" << std::endl;
        CHECK(speed > 3.4 && speed < p.cruise * 1.21);
        const auto path = std::filesystem::path("multirotor-roundtrip.sav");
        CHECK(machine.save(path));
        Game restore;
        CHECK(restore.load(path));
        std::filesystem::remove(path);
        CHECK(restore.quad.type == d.type);
        run(restore, {}, 6.);
        run(machine, {}, 6.);
        CHECK(length(machine.drone.pos - restore.drone.pos) < 1.e-6);
        CHECK(length(d.velocity) < .46 && d.top().y > .987);
    }
    Quad test;
    Pilot origin{{0, 10, 0}, 0., 0.};
    test.start(origin);
    const auto trim = test.speed;
    test.plant(trim, 1. / 240., 0.);
    CHECK(length(test.acceleration) < 1.e-7 && length(test.omega) < 1.e-7);
    double rpm = test.rpm();
    auto off = trim;
    off.fill(0.);
    test.plant(off, .01, 0.);
    CHECK(test.rpm() < rpm && test.rpm() > rpm * .76 && test.acceleration.y < 0.);
    for (int i = 0; i < 90; ++i)
        test.plant(off, 1. / 240., 0.);
    CHECK(test.acceleration.y < -8.83 && test.velocity.y < -3.2);
    Quad cushion;
    cushion.start(origin);
    cushion.ground({.25, .25, .25, .25});
    cushion.plant(trim, 1. / 240., 0.);
    CHECK(std::abs(cushion.acceleration.y -
                   9.80665 * 1.14 * Quad::standard().radius * Quad::standard().radius) < 1.e-6 &&
          length(cushion.omega) < 1.e-8);
    std::cout << "Level ground effect, rotor height 25 cm: " << cushion.acceleration.y << " m/s^2\n";
    cushion.ground({.25, .25, 1.6, 1.6});
    cushion.plant(trim, 1. / 240., 0.);
    CHECK(cushion.omega.z < 0. && cushion.boost[0] > 0. && cushion.boost[3] == 0.);
    cushion.start(origin);
    cushion.velocity = {2., -3., 0.};
    cushion.touch(Quad::standard().leg(2), {0, 1, 0}, 0.);
    CHECK(cushion.impact > .1 && cushion.velocity.y > -3. && cushion.velocity.x < 2. && cushion.omega.z < 0.);
    // On this narrow skid the friction impulse above rolls the craft in
    // the opposite direction to a purely vertical touchdown.
    cushion.start(origin);
    cushion.velocity = {0., -3., 0.};
    cushion.touch(Quad::standard().leg(2), {0., 1., 0.}, 0.);
    CHECK(cushion.omega.z > 0. && cushion.omega.x > 0. && cushion.velocity.y > -3.);
    Quad dropped;
    dropped.plant(off, 1. / 240., 0.);
    CHECK(std::abs(dropped.acceleration.y + 9.80665) < 1.e-6);
    std::cout << "Trim " << rpm << " RPM, unpowered descent after 385 ms " << test.velocity.y << " m/s\n";
    test.start(origin);
    auto one = trim;
    one[3] *= 1.26;
    for (int i = 0; i < 15; i++)
        test.plant(one, 1. / 240., 0.);
    CHECK(test.omega.x < 0 && test.omega.y > 0 && test.omega.z > 0);
    Game g;
    g.stage = 5;
    g.body = {{14, 0, -4.}, 0., -.23};
    g.command(Command::Drone);
    CHECK(g.mode == Mode::Drone && g.quad.live);
    g.drone.pos.y = 65.;
    g.quad.start(g.drone);
    V hover = g.drone.pos;
    run(g, {}, 6.);
    double drift = length(g.drone.pos - hover);
    CHECK(g.droneCharge > 99.63 && g.droneCharge < 99.70);
    CHECK(drift < .85 && std::abs(g.drone.pos.y - 65.) < .055);
    Control c;
    c.move = 1.;
    run(g, c, .05);
    CHECK(flat(g.drone.pos, hover) < 1. && -g.quad.velocity.z < .15 && g.quad.nose().y < 0.);
    run(g, c, 2.45);
    V v = g.quad.velocity;
    CHECK(-v.z > 6. && g.quad.top().z < -.27);
    auto file =
        std::filesystem::temp_directory_path() /
        ("quad-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".sav");
    Game copy;
    g.quad.fpv = true;
    g.quad.tilt(5);
    CHECK(g.save(file) && copy.load(file));
    std::filesystem::remove(file);
    CHECK(copy.quad.fpv && copy.quad.uptilt == 25);
    run(copy, {}, .75);
    run(g, {}, .75);
    CHECK(length(g.drone.pos - copy.drone.pos) < 1.e-7 && length(g.quad.omega - copy.quad.omega) < 1.e-8);
    CHECK(-g.quad.velocity.z > 2. && g.quad.top().z > 0.);
    run(g, {}, 6.);
    CHECK(length(g.quad.velocity) < .38 && g.drone.pos.y > 64.85);
    g.look(1.28, 0.);
    double before = g.drone.yaw;
    run(g, {}, .01);
    CHECK(std::abs(wrap(g.drone.yaw - before)) < .004);
    run(g, {}, 2.);
    std::cout << "Yaw target " << g.quad.heading << " actual " << g.drone.yaw << " rate " << g.quad.omega.y
              << " altitude " << g.drone.pos.y << "\n";
    CHECK(std::abs(wrap(g.drone.yaw - 1.28)) < .16);
    std::cout << "6 s hover drift " << drift << " m, acceleration to " << -v.z << " m/s, servo heading "
              << g.drone.yaw << " rad. Restore and coast match.\n";
    g.quadMode(false);
    CHECK(g.quad.mode == Quad::Angle);
    Control down;
    down.lift = -1;
    run(g, down, .37);
    CHECK(g.quad.velocity.y < -.35);
    g.quadMode(false);
    CHECK(g.quad.mode == Quad::Rates);
    c = {};
    c.strafe = 1.;
    run(g, c, .34);
    c = {};
    run(g, c, .47);
    double bank = g.quad.bank();
    std::cout << "Stick release retains " << bank * 180 / pi << " deg bank. Body rates " << length(g.quad.omega)
              << " rad/s\n";
    CHECK(std::abs(bank) > .61 && length(g.quad.omega) < .65);
    g.quadMode(true);
    run(g, {}, 4.5);
    CHECK(g.quad.mode == Quad::Height && g.quad.top().y > .98 && g.drone.pos.y > 40.);
    std::cout << "Recovery altitude " << g.drone.pos.y << " m, speed " << length(g.quad.velocity) << " m/s\n";
    for (int i = 0; i < 5500; ++i) {
        c.strafe = std::sin(.018 * i);
        c.move = std::cos(.024 * i);
        c.turn = std::cos(i * .019);
        c.lift = std::sin(.021 * i);
        c.sprint = i % 40 >= 20;
        if (i % 430 == 0)
            g.quadMode(false);
        if (i % 997 == 0)
            g.quadMode(true);
        g.step(c);
        CHECK(g.mode == Mode::Drone && length(g.quad.velocity) <= 64.001);
        for (double a : g.quad.speed)
            CHECK(a >= 0 && a <= Quad::standard().maxSpeed);
        CHECK(std::abs(length(g.quad.top()) - 1.) < 1.e-8);
        CHECK(std::isfinite(g.quad.bank()) && g.drone.pos.y >= g.floorAt(g.drone.pos));
    }
    std::cout << "5500 mixed commands and alternating controllers OK\n";
    g = Game();
    g.stage = 5;
    g.command(Command::Drone);
    g.drone.pos = {-26., -.985, 16.};
    g.drone.pos.y = g.waterAt(g.drone.pos) + .43;
    g.quad.start(g.drone);
    CHECK(g.waterAt(g.drone.pos) > g.floorAt(g.drone.pos));
    run(g, {}, 1.);
    CHECK(g.ripples.active() && g.water.count >= 4);
    double depression = 0.;
    for (auto cell : g.ripples.cells)
        depression = std::min(depression, double(cell.height));
    std::cout << "Quad rotor downwash, depression " << depression << " m, " << g.water.count << " wakes, "
              << g.ripples.sequence << " updates\n";
    CHECK(depression < -.001 && depression > -.09);
    g.drone.pos.y = 6.;
    g.quad.start(g.drone);
    run(g, {}, 4.6);
    // The approaching ferry can now keep this exact stretch of water awake.
    // No rotor impulse should remain after a climb to six metres.
    CHECK(g.ripples.active() && g.water.count > 0);
    for (int j = 0; j < g.water.count; ++j)
        CHECK(g.water.wakes[j].source != WaterFrame::Downwash);
    run(g, {}, 6.7);
    CHECK(!g.ripples.active() && !g.water.count);
    // Independent rotor-only case, away from the service channel.
    g.drone.pos = {-76., -1.531, 6.};
    g.quad.start(g.drone);
    run(g, {}, 1.);
    CHECK(g.ripples.active() && g.water.count == 4);
    for (int j = 0; j < g.water.count; ++j)
        CHECK(g.water.wakes[j].source == WaterFrame::Downwash);
    g.drone.pos.y = 6.;
    g.quad.start(g.drone);
    run(g, {}, 4.6);
    CHECK(!g.ripples.active());
    // At 70 degrees of bank the lower propeller reaches the pad before
    // the skids. Its disc, not the centre, sets the clearance.
    g.drone.pos = {14., .413, -4.};
    g.quad.start(g.drone);
    g.quad.select(Quad::Rates, g.drone);
    g.quad.q = Quaternion::axis({0., 0., 1.22});
    g.quad.velocity.y = -3.1;
    c = {};
    c.collective = .15;
    double minGap = 1.e6, impact = 0.;
    for (int i = 0; i < 240; i++) {
        g.step(c);
        const auto& d = g.quad;
        impact = std::max(impact, d.impact);
        V normal = d.q.local({0., 1., 0.});
        for (int j = 0; j < 4; ++j) {
            V p = g.drone.pos + d.q.turn(Quad::standard().hub(j));
            minGap = std::min(minGap, p.y - g.floorAt(p) - Quad::standard().radius * hypot(normal.x, normal.z));
        }
    }
    std::cout << "Banked contact, minimum clearance " << minGap << " m, impulse " << impact << "\n";
    CHECK(impact > .15 && minGap > .007 && length(g.quad.omega) < 14.01);
    // The same building coordinates drive rendering, obstruction, rotor
    // downwash and landing. Clear the short roofs, not a fixed 90 m ceiling.
    for (int i = 0; i < 12; i++) {
        auto lot = harbourLot(i);
        double h = lot.size.y + ((i == 5 || i == 8) ? 0. : 1.8);
        V probe = lot.centre + V(0., h + .22, 0.);
        CHECK(std::abs(g.floorAt(probe) - h) < .0001);
        CHECK(!cityObstacle(probe, .32));
        CHECK(cityObstacle(probe - V(0., .43, 0.), .32));
    }
    // Service pads and imported shells aren't the only valid landing
    // targets. Every setback and rooftop fixture must have support in
    // the same place on the solid grid as on the drawn profile.
    std::vector<CityLot> port;
    for (int j = 0; j < 4; ++j)
        for (int i = -12; i <= 10; ++i)
            if (auto lot = backLot(i, j); lot.size.x)
                port.push_back(lot);
    for (int i = 0; i < 44; ++i)
        for (int side : {-1, 1})
            if (auto lot = bankLot(i, side); lot.size.x)
                port.push_back(lot);
    for (int i = 0; i < 12; ++i)
        port.push_back(harbourLot(i));
    auto rests = [](const Mass& upper, const Mass& lower) {
        return std::abs(upper.base.y - lower.roof()) < 1.e-6 &&
               std::abs(upper.base.x - lower.base.x) + upper.size.x * .5 <= lower.size.x * .5 + 1.e-6 &&
               std::abs(upper.base.z - lower.base.z) + upper.size.z * .5 <= lower.size.z * .5 + 1.e-6;
    };
    auto separate = [](const Mass& a, const Mass& b) {
        return std::abs(a.base.x - b.base.x) >= (a.size.x + b.size.x) * .5 ||
               std::abs(a.base.z - b.base.z) >= (a.size.z + b.size.z) * .5 || a.base.y >= b.roof() - 1.e-6 ||
               b.base.y >= a.roof() - 1.e-6;
    };
    int forms = 0, roofs = 0;
    for (const auto& lot : port) {
        Waterfront line(lot);
        forms |= 1 << line.form;
        CHECK(line.count > 0 && line.count <= int(line.parts.size()));
        auto& last = line.parts[line.count - 1];
        CHECK(std::abs(last.roof() - lot.size.y) < 1.e-6);
        auto c = lot.centre;
        for (int dx : {-1, 0, 1})
            for (int dz : {-1, 0, 1}) {
                double y = earthFloor(c.x + dx * lot.size.x * .5, c.z + dz * lot.size.z * .5);
                CHECK(y > -.6 && y < .41 && y >= c.y - .001);
            }
        for (auto& other : port)
            if (&other != &lot)
                CHECK(separate({c, lot.size}, {other.centre, other.size}));
        for (int i = 0; i < line.count; ++i) {
            const auto& part = line.parts[i];
            CHECK(std::min({part.size.x, part.size.y, part.size.z}) > 0.);
            bool sits = i == 0;
            for (int j = 0; j < i; ++j) {
                sits |= rests(part, line.parts[j]);
                CHECK(separate(part, line.parts[j]));
            }
            CHECK(sits);
            auto q = c + part.base + V(0., part.size.y - .19, 0.);
            CHECK(cityObstacle(q, .01));
            bool imported = lot.side == CityLot::Workshop || lot.side == CityLot::Highrise;
            q.y += .19 + (imported ? 0. : Waterfront::coping);
            CHECK(std::abs(citySupport(q + V(0., .12, 0.)) - q.y) < .0001);
            ++roofs;
        }
        for (auto& mount : {line.lift, line.plant}) {
            if (!mount.size.y)
                continue;
            CHECK(rests(mount, last));
            V q = c + mount.base + V(0., mount.size.y, 0.);
            CHECK(cityObstacle(q - V(0., .1, 0.), .01));
            CHECK(std::abs(citySupport(q + V(0., .12, 0.)) - q.y) < .0001);
        }
        if (line.lift.size.x && line.plant.size.x)
            CHECK(separate(line.lift, line.plant));
        if (line.antenna > 0.) {
            V q = c + V(0., last.roof() + line.antenna, 0.);
            CHECK(!cityObstacle(q + V(0., .18, 0.), .05));
            CHECK(cityObstacle(q - V(0., .11, 0.), .05));
            CHECK(std::abs(citySupport(q + V(0., .12, 0.)) - q.y) < .0001);
        }
        if (line.landing) {
            CHECK(rests({{0., last.roof(), 0.}, {lot.size.x * .536 + 1.13, 1., lot.size.z * .62 + .69}}, last));
        }
    }
    CHECK(forms == 127);
    std::cout << "Harbour buildings " << port.size() << " on seven profiles, " << roofs << " roof surfaces\n";
    auto t = harbourLot(0);
    double h = t.size.y + 1.8;
    g.drone.pos = t.centre + V(0., h + 1.46, 0.);
    g.quad.start(g.drone);
    g.quad.select(Quad::Rates, g.drone);
    c = {};
    c.collective = .11;
    run(g, c, 2.2);
    double rested = g.drone.pos.y - h;
    CHECK(std::abs(rested - Quad::standard().skids) < .003 && length(g.quad.velocity) < .2);
    g.droneCharge = 28.;
    g.switchMotors();
    CHECK(g.quad.stopped);
    run(g, c, .5);
    CHECK(g.chargingQuad() && g.quad.rpm() < 1.);
    auto path = std::filesystem::path("dock.tmp");
    Game loaded;
    CHECK(g.save(path) && loaded.load(path) && loaded.chargingQuad());
    std::filesystem::remove(path);
    run(g, {}, 3.);
    run(loaded, {}, 3.);
    CHECK(g.droneCharge > 51. && std::abs(g.droneCharge - loaded.droneCharge) < 1.e-8);
    std::cout << "Roof recharge 28 to " << g.droneCharge << "%, off alignment ";
    g.drone.pos.x += 1.22;
    CHECK(!g.chargingQuad());
    double charge = g.droneCharge;
    run(g, {}, 1.);
    CHECK(g.droneCharge < charge);
    std::cout << g.droneCharge - charge << "%\n";
    g.drone.pos.x -= 1.22;
    g.switchMotors();
    CHECK(!g.quad.stopped);
    g.quad.select(Quad::Rates, g.drone);
    c.collective = .87;
    run(g, c, 1.);
    std::cout << "Touchdown on " << h << " m roof, skid clearance " << rested - Quad::standard().skids
              << " m, liftoff " << g.drone.pos.y - h << " m\n";
    CHECK(g.drone.pos.y > h + 2.);
    g.switchMotors();
    CHECK(!g.quad.stopped);
    auto sp = backLot(-2, 1);
    CHECK(cityObstacle(sp.centre + V(13., 3., 0.), .15));
    CHECK(cityObstacle(sp.centre + V(0., sp.size.y + 24., 0.), .15));
    CHECK(!cityObstacle(sp.centre + V(1., sp.size.y + 24., 0.), .15));
    int tall = 0;
    for (int slot = 0; slot < 44; slot++)
        for (int side : {-1, 1}) {
            auto q = bankLot(slot, side);
            if (q.size.y < 98.)
                continue;
            ++tall;
            CHECK(cityObstacle(q.centre + V(0., 96., 0.), .32));
            CHECK(!cityObstacle(q.centre + V(1., q.size.y + 2., 0.), .32));
        }
    CHECK(tall > 4);
    CHECK(cityObstacle({7.1, 0., -101.}, 1.15));
    CHECK(!cityObstacle({21.7, 0., -101.}, 1.15));
    CHECK(cityObstacle({8., 4., -97.1}, .1));
}
