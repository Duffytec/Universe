#include "World.h"
#include <iostream>
#include <fstream>
#include <stdexcept>
using namespace tide;
static void need(bool ok, int line) {
    if (!ok)
        throw std::runtime_error("outfit failure at " + std::to_string(line));
}
#define CHECK(x) need(x, __LINE__)
static void same(Matter a, Matter b) {
    for (int i = 0; i < Elements; i++)
        CHECK(std::abs(a.kg[i] - b.kg[i]) < 1.e-7);
}
int main() {
    {
        Game g;
        g.stage = 5;
        g.body.pos = g.pad();
        g.work.store = components(4400., 1300.);
        CHECK(g.refit({{3, 0, 0, 0, 0}}));
        CHECK(g.hatchAvailable() && !g.rack.loaded && g.rack.inside);
        CHECK(g.hullBlocks(g.pad() + V(0., 0., -5.), .32));
        CHECK(!g.hullBlocks(g.pad() + V(3.71, 0., -4.), .32));
        CHECK(g.hullBlocks(g.pad() + V(3.51, 0., 2.89), .32));
        Piece cargo;
        cargo.order.socket = Hull;
        cargo.base = -1;
        cargo.size = {1.1, .81, 1.8};
        cargo.offset = {.04, .405, 0.};
        g.work.pieces = {cargo};
        g.attach();
        CHECK(g.rack.loaded && g.rack.inside && !g.rack.dorsal);
        CHECK(g.work.pieces[0].p.y < g.pad().y + 2.);
        g.hatchOpen = true;
        g.hatch = 1.;
        g.work.pieces[0].twist = pi * .5;
        g.attach();
        CHECK(g.rack.dorsal && !g.hatchOpen && !g.hatchAvailable() && g.hatch == 0.);
        CHECK(g.work.pieces[0].p.y > g.pad().y + 3.);
        for (int i = 4; i < 6; i++) {
            CHECK(g.refit({{i, 0, 0, 0, 0}}));
            CHECK(g.rack.dorsal && g.work.pieces[0].p.y > g.pad().y + 4.);
        }
        g.work.pieces.clear();
        CHECK(g.refit({{3, 0, 0, 0, 0}}));
        g.hatchOpen = true;
        g.hatch = .54;
        auto path = std::filesystem::path("cargo-door.sav");
        CHECK(g.save(path));
        Game h;
        CHECK(h.load(path));
        std::filesystem::remove(path);
        CHECK(h.hatchOpen && h.hatch == g.hatch && !h.rack.dorsal);
        h.startLaunch();
        CHECK(!h.hatchOpen && h.hatch == 0.);
    }
    {
        Game g;
        g.stage = 5;
        g.body.pos = g.pad();
        g.work.store = components(2900., 1250.);
        CHECK(g.refit({{3, 0, 0, 0, 0}}));
        g.board();
        g.phase = Phase::Space;
        g.system = g.route = 2;
        g.ship.pos = landing;
        g.setParking();
        g.command(Command::Satellite);
        CHECK(g.drop.interlock() && g.hatchOpen && g.satellites[2] == 0.);
        for (int i = 0; i < 264; i++)
            g.step({});
        CHECK(g.hatch > .5 && g.drop.age == -1. && g.satellites[2] == 0.);
        auto file = std::filesystem::path("survey-deploy.sav");
        auto roundTrip = [&]() {
            Game h;
            CHECK(g.save(file));
            CHECK(h.load(file));
            std::filesystem::remove(file);
            V a, b;
            CHECK(g.surveyPosition(a) && h.surveyPosition(b) && length(a - b) < .00001);
            CHECK(h.drop.age == g.drop.age && h.hatch == g.hatch);
            g = h;
        };
        roundTrip();
        for (int i = 0; i < 540; i++)
            g.stepSatellites(tick, true);
        CHECK(g.hatch > .99 && g.drop.orbital && g.drop.age > 3. && !g.drop.interlock());
        V chart;
        CHECK(g.surveyPosition(chart) &&
              length(chart - (g.drop.mount + V(.073, .86, -.11) * g.drop.age)) < .001);
        roundTrip();
        g.command(Command::Satellite);
        CHECK(g.dropView && g.tracking());
        CHECK(length(g.trackingView().focus - chart) < .0001);
        const auto birth = g.drop.seed;
        for (int i = 0; i < 270; i++) {
            Control c{};
            c.turn = .8;
            c.strafe = 1.;
            c.rcs = true;
            g.step(c);
        }
        V actual;
        CHECK(g.surveyPosition(actual));
        V dr = (kepler(birth, g.drop.age, gravityKm(2)).r - g.orbitState().r) * 1000.;
        CHECK(length(g.vessel().turn(actual) - dr) < .00001);
        CHECK(length(actual - g.drop.mount - V(.073, .86, -.11) * g.drop.age) > .25);
        roundTrip();
        CHECK(g.drop.orbital);
        g.stepSatellites(240.);
        CHECK(!g.drop.primary && g.mapped() && !g.dropView);
        CHECK(!g.surveyPosition(actual));
    }
    int covered = 0, ok = 0;
    double bottom = 1.e8, top = 0.;
    for (bool fast : {false, true}) {
        Game g;
        g.stage = 5;
        g.boost = g.work.turbo = fast;
        g.body.pos = g.pad();
        Loadout heavy{{2, 2, 2, 2, 2}}, bad{{2, 2, 2, 3, 1}};
        CHECK(g.canRefit() && !g.refit(bad) && !g.refit(heavy) && g.work.store.mass() == 0.);
        CHECK(g.flight.kit.pick == Loadout{}.pick);
        g.work.store = components(2200., 750.);
        auto initial = g.shipBill({}).add(g.work.store);
        for (int code = 0; code < Loadout::choices(0) * 81; code++) {
            Loadout k;
            int digits = code;
            for (int j = 0; j < Loadout::Count; ++j) {
                int options = Loadout::choices(j);
                k.pick[j] = digits % options;
                digits /= options;
            }
            CHECK(k.valid());
            for (int level : {0, 1}) {
                for (int bell = 0; bell < k.stack(level).bells; ++bell) {
                    double gap = k.stackHeight(level) - k.stagePort(level, bell).z - 1.388 * k.bellSize(level);
                    CHECK(std::abs(gap - .2) < 1.e-8);
                }
            }
            for (int j = 0; j < k.mainCount(); ++j) {
                auto port = k.exhaustPoint(j);
                CHECK(std::isfinite(length(port)) && port.z > 0. && port.z < 7.);
                if (k.imported())
                    CHECK(std::abs(length(port - k.mount(j)) - k.engineLength()) < 1.e-8);
            }
            CHECK(g.refit(k));
            auto ship = g.inspect(scanHull);
            CHECK(fabs(ship.bill.mass() - k.dryMass()) < 1.e-6);
            same(ship.bill.add(g.work.store), initial);
            auto& f = g.flight;
            CHECK(f.propellant == k.capacity());
            top = std::max(top, f.budget(fast));
            bottom = std::min(bottom, f.budget(fast));
            double mass = f.mass();
            CHECK(fabs(f.spend(1000., fast) - 1000.) < 1.e-6);
            CHECK(fabs(1000. - f.exhaust(fast) * log(mass / f.mass())) < 1.e-6);
            if (fast)
                continue;
            Ascent a;
            a.kit = k;
            a.setup(mass);
            CHECK(a.mass(mass) ==
                  mass + k.stack(0).empty + k.stack(1).empty + k.stack(1).loadedFuel + k.stack(0).loadedFuel);
            CHECK(a.twr(mass) > 1.04);
            if (a.reachable)
                covered++;
            a.tune(mass);
            if (a.forecast.closed && fabs(a.forecast.low - 300.) < 2. && fabs(a.forecast.high - 300.) < 2.)
                ok++;
            CHECK(a.separate() && a.fuel == k.stack(1).loadedFuel);
        }
        CHECK(g.reclaim(scanHull) && g.stage == 2);
        same(g.work.store, initial);
    }
    std::cout << "486 kits, dv " << bottom << " to " << top << " m/s; guided 300 km " << covered
              << "; height-only +/-2km " << ok << std::endl;
    CHECK(covered >= 175 && ok >= 140);
    for (int variant = 0; variant < Loadout::choices(0); ++variant) {
        int i = variant % 3;
        Game g;
        g.stage = 5;
        g.boost = g.work.turbo = i != 0;
        g.work.store = components(2200., 750.);
        g.startLaunch();
        Loadout k{{variant, i, 2, (i + 1) % 3, 2}};
        CHECK(g.refit(k));
        for (double zoom : {.52, 1., 3.})
            for (double tilt : {-.92, -.08, .452, 1.58}) {
                g.zoomShip = zoom;
                g.tiltShip = tilt;
                CHECK(g.eye().y >= 2.19);
            }
        auto file = std::filesystem::path("modular-ship.sav");
        CHECK(g.save(file));
        Game h;
        CHECK(h.load(file));
        std::filesystem::remove(file);
        CHECK(h.flight.kit.pick == k.pick && h.launch.kit.pick == k.pick && h.flight.mass() == g.flight.mass());
        h.launch.setPower(1.);
        h.fireStage();
        CHECK(!h.canRefit() && !h.refit({}));
        g.phase = Phase::Space;
        g.ship.pos = landing;
        g.setParking();
        CHECK(g.flight.kit.pick == k.pick && !g.refit({}));
        auto& r = g.flight.plan;
        CHECK(r.transfer(g.orbitState(), gravityKm(0), 8000., 120.));
        auto pred = g.flight.project(g.orbitState(), 0, g.boost);
        CHECK(pred.status == Projection::Clear && g.armPlan());
        double cost = r.cost(), start = g.flight.mass();
        for (int j = 0; j < 10000 && r.armed; j++)
            g.step({});
        double miss = length(g.orbitState().r - pred.after[1].r) * 1000.;
        std::cout << "Motor " << i << ", miss " << miss << " m, " << pred.program[0].duration << " s"
                  << std::endl;
        CHECK(!r.armed && miss < .05 &&
              fabs(g.flight.exhaust(g.boost) * log(start / g.flight.mass()) - cost) < .0001);
    }
}
