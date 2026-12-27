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
        for (int code = 0; code < 243; code++) {
            Loadout k;
            int digits = code;
            for (int& i : k.pick) {
                i = digits % 3;
                digits /= 3;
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
    std::cout << "243 kits, dv " << bottom << " to " << top << " m/s; guided 300 km " << covered
              << "; height-only +/-2km " << ok << std::endl;
    CHECK(covered >= 100 && ok >= 80);
    for (int i = 0; i < 3; i++) {
        Game g;
        g.stage = 5;
        g.boost = g.work.turbo = i != 0;
        g.work.store = components(2200., 750.);
        g.startLaunch();
        Loadout k{{2 - i, i, 2, (i + 1) % 3, 2}};
        CHECK(g.refit(k));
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
