#include "World.h"
#include "Wharf.h"
#include <iostream>
#include <stdexcept>
using namespace tide;
void need(bool ok, const char* why) {
    if (!ok)
        throw std::runtime_error(why);
}
int main(int argc, char** argv) {
    need(argc == 2, "asset directory");
    loadLunarStates(argv[1]);
    double clearance = 1.e8, rateError = 0., roll = 0., pitch = 0., heave = 0., slopeError = 0.;
    Game g;
    auto first = g.ferries().ships[0];
    g.stage = 2;
    const auto t0 = g.earth;
    for (int step = 0; step <= 20000; ++step) {
        double t = t0 + ShuttleBoat::circuit * step / 20000.;
        SeaTraffic vessels;
        vessels.sample(t, t, g.ripples);
        for (int k = 0; k < SeaTraffic::count; ++k) {
            auto v = vessels.ships[k];
            ShuttleBoat after;
            after.steer(k, t + .001);
            V vel = (after.centre - v.centre) * 1000.;
            vel.y = 0.;
            rateError = std::max(rateError, length(vel - v.speedAt(v.centre)));
            double x = v.centre.x, z = v.centre.z;
            double d =
                std::hypot(std::max(0., std::abs(x + 78.) - 12.8), std::max(0., std::abs(z + 54.) - 17.4));
            for (double bridge : {-53., -142.})
                for (double beam : {-3.2, 3.2})
                    d = std::min(d, hypot(x - bridge, z + 81. - beam) - 1.15);
            need(homeBerth().probe(v.centre, 6.41, false) < -1.e5, "cargo vessel or tug in ferry lane");
            clearance = std::min(clearance, d);
            heave = std::max(heave, std::abs(v.centre.y + 2.));
            pitch = std::max(pitch, std::abs(v.z.y));
            roll = std::max(roll, std::abs(v.x.y));
            need(std::abs(v.x.Dot(v.y)) + std::abs(v.z.Dot(v.y)) < 1.e-12, "orthogonal frame");
            V deck = v.toWorld({.216, .739, 3.61});
            slopeError = std::max(slopeError, std::abs(v.surface(deck) - deck.y));
            need(!v.aboard(deck - V(0., 2., 0.)) && v.aboard(deck), "under deck");
        }
        if (step == 20000)
            need(flat(first.centre, vessels.ships[0].centre) < 1.e-8, "closed circuit");
    }
    std::cout << "Lane error " << rateError << " m/s. Centre clearance " << clearance << " m. Heave " << heave
              << " roll " << roll << " pitch " << pitch << " deck " << slopeError << " m" << std::endl;
    need(clearance > 6.41 && rateError < .00059, "check tangent joins and channel");
    need(heave > .084 && pitch > .015 && roll > .04 && slopeError < 1.e-8, "six point hydrostatics");
    g.body.pos = first.toWorld({0., -1.33, 6.25});
    need(g.interact().type == Target::Ferry, "ladder");
    g.command(Command::Use);
    need(first.aboard(g.body.pos), "embark");
    V seat = first.toLocal(g.body.pos);
    double shift = 0., drift = 0.;
    int waves = 0;
    auto file = std::filesystem::path("marine.test");
    // A full lap, including a save halfway through a turn.
    for (int j = 0; j < int(ShuttleBoat::circuit / tick); ++j) {
        g.step({});
        auto& ship = g.ferries().ships[0];
        double dx = length(ship.toLocal(g.body.pos) - seat);
        if (dx > .4)
            std::cerr << "deck crossed at " << j << ", " << dx << ", y " << g.body.pos.y << std::endl;
        need(dx < .1, "ride");
        shift = std::max(shift, dx);
        if (j == 3471) {
            need(g.save(file), "save");
            Game saved;
            need(saved.load(file), "restore");
            g = std::move(saved);
            std::filesystem::remove(file);
        }
        if (g.ripples.active() && g.water.count)
            ++waves;
    }
    need(g.interact().type == Target::Ferry && waves > 12000, "active wake");
    g.command(Command::Use);
    need(!g.ferries().ships[0].aboard(g.body.pos), "disembark");
    auto wp = g.body.pos;
    for (int j = 0; j < 360; ++j)
        g.step({});
    need(g.swim.wet > .5 && length(g.body.pos - wp) > 1., "swimmer");
    std::cout << "Seat shift " << shift << " m. Wake steps " << waves << " swimmer " << length(g.body.pos - wp)
              << " m" << std::endl;
    Game swim;
    swim.body.pos = first.toWorld({0., -1.44, -6.85});
    auto stem = swim.body.pos;
    for (int j = 0; j < 278; ++j)
        swim.step({});
    need(flat(stem, swim.body.pos) > 3.4, "bow failed to push swimmer");
    Game container;
    container.work.store.add(container.work.recipe({Float}).bill);
    container.body.pos = first.toWorld({0., -1.46, -10.});
    need(container.print({Float}), "print");
    Piece& item = *container.work.find(1);
    item.p = first.toWorld({0., 0., -6.92});
    V old = item.p;
    container.body.pos += V(7., 0., 0.);
    for (int j = 0; j < 224; ++j)
        container.step({});
    need(flat(item.p, old) > 3.3, "bow failed to push float");
    std::cout << "Bow moved swimmer " << flat(stem, swim.body.pos) << " m, cargo " << flat(old, item.p) << " m"
              << std::endl;
    Game cargo;
    cargo.work.store.add(cargo.work.recipe({Float}).bill);
    need(cargo.print({Float}), "cargo");
    auto& part = *cargo.work.find(1);
    cargo.body.pos = first.toWorld({0., .739, 2.34});
    V slot(.19, .739, 3.81);
    part.p = first.toWorld(slot) + V(0., part.foot, 0.);
    part.rest = 2.;
    double skid = 0.;
    for (int j = 0; j < 4920; ++j) {
        cargo.step({});
        const auto& ship = cargo.ferries().ships[0];
        skid = std::max(skid, length(ship.toLocal(part.p - V(0., part.foot, 0.)) - slot));
    }
    need(skid < .04, "loose cargo slipped");
    V before = part.p;
    // The vessel departed while its vicinity was asleep.
    cargo.earth += 16.;
    cargo.proper += 16.;
    cargo.body.pos += V(4., 0., 0.);
    double dip = 0., wet = 0.;
    for (int j = 0; j < 280; ++j) {
        cargo.step({});
        dip = std::max(dip, before.y - part.p.y);
        wet = std::max(wet, part.wet);
    }
    std::cout << "Cargo skid " << skid << " m, drop after wake-up " << dip << " m wet " << wet << std::endl;
    need(dip > .54 && wet > .01, "asleep in the air");
    Game quad;
    quad.stage = 2;
    quad.command(Command::Drone);
    quad.drone.pos = first.toWorld({0., 3.024, .127}) + V(0., quad.quad.spec().skids, 0.);
    quad.quad.start(quad.drone);
    quad.switchMotors();
    need(quad.quad.stopped, "stop on cabin roof");
    for (int j = 0; j < 4800; ++j) {
        quad.step({});
        auto& ferry = quad.ferries().ships[0];
        drift = std::max(drift, flat(ferry.centre, quad.drone.pos));
        need(quad.drone.pos.y > -.1, "lost cabin roof");
    }
    std::cout << "Stopped quad on moving roof, distance from centre " << drift << " m" << std::endl;
    need(drift < 1.15, "deck friction");
}
