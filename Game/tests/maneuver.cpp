#include "World.h"
#include <iostream>
#include <stdexcept>
using namespace tide;
void need(bool test, const char* reason) {
    if (!test)
        throw std::runtime_error(reason);
}
static Game begin(bool fast) {
    Game g;
    g.stage = 5;
    g.boost = fast;
    g.board();
    g.phase = Phase::Space;
    g.ship.pos = landing;
    g.setParking();
    return g;
}
int main(int argc, char** argv) {
    loadLunarStates(argv[1]);
    for (int i = 0; i < 6; ++i) {
        Game g = begin(i % 2);
        double mu = gravityKm(0);
        g.flight.cargo = i == 4 ? 4500. : 0.;
        if (i >= 2)
            g.setParking(true);
        auto& route = g.flight.plan;
        double target = i < 2 ? 10371. : i < 4 ? 15000. : 8000.;
        need(route.transfer(g.orbitState(), mu, target), "generate Hohmann");
        auto guess = g.flight.project(g.orbitState(), 0, g.boost);
        if (guess.status == Projection::TooEarly) {
            double delay = ceil(guess.earliest) + 5. - route.burns[0].time;
            for (int i = 0; i < route.count; ++i)
                route.burns[i].time += delay;
            guess = g.flight.project(g.orbitState(), 0, g.boost);
        }
        need(guess.status == Projection::Clear && g.armPlan(), "enable");
        auto final = guess.after[1];
        double cost = route.cost(), start = g.flight.mass(),
               clock = guess.program[1].wait + guess.program[1].duration;
        int firing = 0;
        for (int it = 0; it < 9000 && route.armed; ++it) {
            double prop = g.flight.propellant;
            g.step({});
            if (prop > g.flight.propellant) {
                ++firing;
                need(prop - g.flight.propellant < 3.5, "instantaneous loss");
                if (firing == 17) {
                    const auto path = std::filesystem::path("active-maneuver.sav");
                    need(g.save(path), "write burn");
                    Game other;
                    need(other.load(path), "read burn");
                    std::filesystem::remove(path);
                    need(other.flight.plan.continuous && other.flight.plan.armed, "live burn");
                    g = std::move(other);
                }
            }
        }
        auto e = elements(g.orbitState(), mu);
        double err = length(g.orbitState().r - final.r) * 1000.;
        std::cout << (g.boost ? "Turbo " : "Std ") << target << "km, " << firing << " powered ticks, phase "
                  << int(g.phase) << ", " << guess.program[0].duration << " / " << guess.program[1].duration
                  << " s, radius " << e.low << " x " << e.high << " km, miss " << err << " m, cost " << cost
                  << "m/s" << std::endl;
        need(firing > 50 && !route.armed && err < .05 && length(g.orbitState().v - final.v) < 1.e-6,
             "forecast");
        need(fabs(g.proper - clock) < 1.e-6, "event time");
        need(fabs(g.flight.exhaust(g.boost) * log(start / g.flight.mass()) - cost) < .0001, "mass");
    }
    {
        auto pass = begin(false);
        pass.system = 1;
        auto& r = pass.flight.plan;
        r.transfer(pass.orbitState(), gravityKm(0), 15000.);
        auto pr = pass.flight.project(pass.orbitState(), 1, false);
        for (int j = 0; j < r.count; ++j)
            r.burns[j].time += ceil(pr.earliest) + 5. - 30.;
        pr = pass.flight.project(pass.orbitState(), 1, false);
        need(pass.flight.project(pass.orbitState(), 0, false).gateAt < 0., "no portal in Earth parking orbit");
        need(pr.gateAt > 0. && length(pr.portal / orbitalScale(0) + core - gate) < throat + .000001,
             "predict intercept");
        need(pass.armPlan(), "arm intercept probe");
        for (int j = 0; j < 9000 && r.armed; ++j)
            pass.step({});
        std::cout << "gate probe " << int(pass.phase) << " at " << pass.proper << "s range "
                  << length(pass.ship.pos - gate) << " km-u." << std::endl;
        std::cout << "predicted gate at " << pr.gateAt << " s" << std::endl;
        need(pass.transit() && fabs(pr.gateAt - pass.proper) < .0001, "intercept");
    }
    Game g = begin(true);
    auto& plan = g.flight.plan;
    plan.insert(.1, {900, 0, 0});
    need(!g.armPlan() && g.flight.project(g.orbitState(), 0, true).status == Projection::TooEarly, "late");
    plan.move(0, 65.);
    plan.insert(69., {300, 0, 0});
    need(!g.armPlan() && g.flight.project(g.orbitState(), 0, true).status == Projection::Overlap, "overlap");
    plan.erase(1);
    need(g.armPlan(), "manual node");
    for (int i = 0; i < 3000 && g.flight.propellant > 9530.; ++i)
        g.step({});
    double used = g.flight.propellant;
    Control stop;
    stop.jump = true;
    g.step(stop);
    need(!plan.armed && used < 9530. && used > 9400. && used == g.flight.propellant, "cut");
    std::cout << "Mid-burn abort " << 9600. - used << " kg spent; overlap and start guards OK\n";
}