#include "ScoutPilot.h"
#include "Practice.h"
#include <iostream>
#include <chrono>
#include <stdexcept>
using namespace tide;
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    loadLunarStates(argc > 1 ? argv[1] : "Game/data");
    int arrivals = 0, attempts = 0, exact = 0;
    double worstTick = 0., mean = 0.;
    int ticks = 0;
    for (auto type : {Exercise::Rover, Exercise::RedRover, Exercise::MarsRover, Exercise::Ski}) {
        Game start;
        startExercise(start, type);
        if (type == Exercise::Ski) {
            start.changeSkis(false);
            start.command(Command::Car);
        }
        if (start.mode != Mode::Car) {
            std::cerr << "No rover " << int(type) << "\n";
            continue;
        }
        for (double offset : {0., .63, -1.13, 1.72, 3.04}) {
            auto g = start;
            auto seat = g.car;
            auto destination = seat.pos + forward(seat.yaw + offset) * (type == Exercise::Ski ? 53. : 138.);
            ScoutPilot pilot;
            if (auto message = pilot.engage(g, destination)) {
                std::cout << int(type) << " " << offset << " rejected " << message << "\n";
                continue;
            }
            ++attempts;
            if (g.car.pos != seat.pos)
                throw std::runtime_error("teleport");
            auto abort = pilot;
            Control manual;
            manual.strafe = -.8;
            if (abort.update(g, manual).strafe != manual.strafe || abort.engaged())
                throw std::runtime_error("manual steering takeover");
            int t = 0;
            double peak = 0., error = 0.;
            while (pilot.moving() && t < 120 * 124) {
                auto beforeTick = std::chrono::steady_clock::now();
                auto c = pilot.update(g);
                auto us =
                    std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - beforeTick)
                        .count();
                worstTick = std::max(worstTick, us);
                mean += us;
                ++ticks;
                if (std::abs(c.strafe) > 1. || std::abs(c.move) > 1. || c.brake > 1.)
                    throw std::runtime_error("controller range");
                V before = g.car.pos;
                g.step(c);
                if (g.mode != Mode::Car || flat(g.car.pos, before) > .19 || !std::isfinite(g.car.pos.y))
                    throw std::runtime_error("motion");
                peak = std::max(peak, std::abs(g.velocity));
                ++t;
            }
            for (int j = 0; j < 120; ++j)
                g.step(pilot.update(g));
            error = flat(g.car.pos, pilot.target);
            if (pilot.requested != destination || pilot.offset > 30. ||
                pilot.offset > flat(seat.pos, destination) * .52 ||
                std::abs(pilot.offset - flat(destination, pilot.target)) > 1.e-7)
                throw std::runtime_error("target accounting");
            if (pilot.offset < .05)
                ++exact;
            bool ok = pilot.state == ScoutPilot::Hold && error < 2.2 && std::abs(g.velocity) < .32 && peak > 1.;
            std::cout << (ok ? "PASS " : "FAIL ") << int(type) << " " << offset << " offset " << pilot.offset
                      << " waypoints " << pilot.waypoints.size() << " state " << int(pilot.state) << " t "
                      << t / 120. << " v " << peak << " error " << error << " stop " << g.velocity << " yaw "
                      << wrap(azimuth(destination - g.car.pos) - g.car.yaw) << "\n";
            arrivals += ok;
        }
    }
    std::cout << arrivals << "/" << attempts << " trail trips, original goals " << exact << " fallback "
              << arrivals - exact << " controller us mean " << mean / ticks << " peak " << worstTick << "\n";
    return arrivals == attempts && attempts == 20 && exact >= 13 ? 0 : 1;
}
