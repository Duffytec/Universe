#include "World.h"
#include "Landscape.h"
#include "Practice.h"
#include "RoadPilot.h"
#include <chrono>
#include <iostream>

using namespace tide;
namespace {
using E = Exercise;
constexpr E visits[] = {E::Count,       E::ShopWalk,    E::Gardens,    E::Crossroads,  E::Esplanade,
                        E::Parks,       E::AvenueDay,   E::AvenueWest, E::AvenueNight, E::AvenueFlight,
                        E::Roam,        E::HarbourWalk, E::Backstreet, E::Arcades,     E::Rooftops,
                        E::Bends,       E::Verge,       E::FirstLight, E::Boulevard,   E::Metropolis,
                        E::NightStreet, E::WorldPorts,  E::PortRoad,   E::RangeWalk};
using Clock = std::chrono::steady_clock;
} // namespace
int main(int argc, char** argv) {
    auto data = argc > 1 ? argv[1] : "Game/data";
    loadRelief(data);
    loadLunarStates(data);
    bool all = argc > 2 && std::string(argv[2]) == "--all";
    int passed = 0, runs = 0, crashes = 0, bridges = 0;
    std::vector<double> elapsed;
    bool rush = argc > 2 && std::string(argv[2]) == "--rush";
    for (int trip = rush ? 1 : 0; trip <= (rush ? 9 : 0); ++trip)
        for (auto scene : visits) {
            auto seed = std::make_unique<Game>();
            if (scene == E::Count)
                equipTrial(*seed);
            else
                startExercise(*seed, scene, trip);
            seed->setFreeDrive(true);
            const bool air = seed->mode == Mode::Drone;
            for (int i = 0; trip && i < trip * 33 + 49; i++) {
                Control c;
                c.brake = 1.;
                if (!air)
                    seed->step(c);
                else {
                    seed->earth += tick;
                    seed->traffic.update(tick, seed->body.pos, seed->car.pos, {}, seed->car.yaw, {});
                    seed->traffic.neighbourhood(tick, seed->earth, seed->drone.pos, seed->body.pos,
                                                seed->car.pos, {}, seed->car.yaw, {});
                }
            }
            for (int type = 0; type < MotorSkin::Count; ++type) {
                if (!all && type != 0 && type != MotorSkin::Shuttle && type != MotorSkin::Bike)
                    continue;
                ++runs;
                auto copy = std::make_unique<Game>(*seed);
                auto& g = *copy;
                V observer = g.active().pos, origin = g.body.pos;
                auto start = Clock::now();
                if (auto error = g.chooseRide(type)) {
                    std::cerr << "trip " << trip << " scene " << int(scene) << " type " << type << ": " << error
                              << '\n';
                    continue;
                }
                auto p = g.car.pos;
                auto face = forward(g.car.yaw);
                auto plan = garageCruise(g);
                elapsed.push_back(std::chrono::duration<double, std::milli>(Clock::now() - start).count());
                bool street = plan.active();
                if (!street)
                    plan = planRoad(p, face, p, true);
                RoadPilot d;
                int contacts = 0;
                double far = 0.;
                bool deck = scene == E::RangeWalk;
                bool go = d.engage(g, plan);
                for (int i = 0; i < 42 * 120 && d.moving() && far < 60.; ++i) {
                    auto input = d.update(g, plan);
                    g.step(input);
                    contacts += g.water.contacts > 0;
                    far = std::max(far, flat(g.car.pos, p));
                }
                bool close = std::min(flat(observer, p), flat(origin, p)) <= 42.01;
                bool travelled =
                    deck ? d.state == RoadPilot::Arrived && far > 25. && std::abs(g.velocity) < .23 : far > 42.;
                crashes += contacts;
                if (go && close && !contacts && travelled && d.state != RoadPilot::Blocked &&
                    d.state != RoadPilot::Departing) {
                    ++passed;
                    bridges += deck;
                } else
                    std::cerr << "trip " << trip << " scene " << int(scene) << " type " << type << " local "
                              << street << " engaged " << go << " within " << close << " contacts " << contacts
                              << " range " << far << " state " << d.state << '\n';
            }
        }
    std::sort(elapsed.begin(), elapsed.end());
    std::cout << "dispatch " << passed << '/' << runs << " deck stops " << bridges << " impacts " << crashes;
    if (!elapsed.empty())
        std::cout << " pickup+local route p50/p95/max ms " << elapsed[elapsed.size() / 2] << '/'
                  << elapsed[(elapsed.size() - 1) * 95 / 100] << '/' << elapsed.back();
    std::cout << '\n';
    return passed == runs ? 0 : 1;
}
