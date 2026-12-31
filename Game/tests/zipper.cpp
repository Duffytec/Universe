#include "World.h"
#include "Practice.h"
#include "Landscape.h"
#include "RoadPilot.h"
#include <iostream>
using namespace tide;
int main(int argc, char** argv) {
    loadRelief(argv[1]);
    bool sweep = argc > 2 && std::string(argv[2]) == "--all";
    int complete = 0, pairs = 0;
    double slowest = 0.;
    for (int epoch = 0; epoch < (sweep ? 44 : 2); ++epoch) {
        Game seed;
        startExercise(seed, Exercise::Drive);
        seed.setFreeDrive(true);
        for (int i = 0; i < epoch * 73; ++i) {
            Control rest;
            rest.jump = true;
            seed.step(rest);
        }
        for (int model = 0; model < MotorSkin::Count; ++model) {
            if (!sweep && model != 5 && model != 6 && model != MotorSkin::Flatbed &&
                model != MotorSkin::Shuttle)
                continue;
            ++pairs;
            auto copy = std::make_unique<Game>(seed);
            Game& g = *copy;
            if (auto e = g.chooseRide(model))
                throw std::runtime_error(e);
            auto route = garageCruise(g);
            if (!route.active())
                route = planRoad(g.car.pos, forward(g.car.yaw), g.car.pos, true);
            RoadPilot driver;
            if (!driver.engage(g, route))
                throw std::runtime_error("driver");
            int hits = 0, frame = 0;
            for (; frame < 120 * 55 && g.car.pos.z > -133.; ++frame) {
                g.step(driver.update(g, route));
                hits += g.water.contacts > 0;
            }
            if (hits || g.car.pos.z > -133.) {
                std::cerr << epoch << " vehicle " << model << " contacts " << hits << " at " << g.car.pos.z
                          << " phase " << int(driver.state) << '\n';
                continue;
            }
            ++complete;
            slowest = std::max(slowest, tick * frame);
        }
    }
    std::cout << "Port merge " << complete << "/" << pairs << " time " << slowest << " s max\n";
    return complete == pairs ? 0 : 1;
}
