#include "World.h"
#include "Practice.h"
#include "RoadPilot.h"
#include "Landscape.h"
#include <iostream>
#include <sstream>
using namespace tide;
namespace {
void require(bool result, const char* why) {
    if (!result)
        throw std::runtime_error(why);
}
void transition() {
    Game g;
    require(g.rainZone() && !g.rain.active(), "live dry");
    g.rain.cycle();
    g.rain.cycle();
    for (int i = 0; i < 240; ++i)
        g.step({});
    require(g.rain.preset == Rain::Shower && g.rain.rate == 1. && g.rain.film > .41 && g.rain.film < .43,
            "surface lag");
    auto test = std::filesystem::temp_directory_path() / "universe-storm-test.sav";
    auto next = std::make_unique<Game>();
    require(g.save(test) && next->load(test) && next->rain.preset == g.rain.preset &&
                next->rain.film == g.rain.film && next->rain.rate == g.rain.rate,
            "wet restore");
    std::filesystem::remove(test);
    next->system = 1;
    require(!next->rainZone(), "other system");
    next->system = 0;
    next->alpine = true;
    require(!next->rainZone(), "alpine");
    g.rain.update(10.);
    g.rain.cycle();
    g.rain.update(2.);
    require(g.rain.rate == 0. && g.rain.film > .8, "evaporation");
    g.rain.cycle();
    g.rain.update(15.);
    require(!g.rain.active(), "persistent overhead");
    for (auto line : {"RAIN 4 0.3 0 1", "RAIN 1 0.3 0 4", "RAIN 0 -1 0 1", "RAIN 2 0 0 nan"}) {
        Rain r;
        std::istringstream s(line);
        require(!r.load(s), "invalid save");
    }
}
double stopping(Rain::Preset preset, double kmh) {
    Game g;
    g.stage = 1;
    g.command(Command::Car);
    g.freeDrive = true;
    g.rain.set(preset, true);
    const auto start = g.car;
    // Fixed rollers hold the contact surface constant while retaining
    // every motor, tyre and brake transient. Start from a rolling wheel.
    g.velocity = kmh / 3.6;
    for (auto& t : g.motion.tyres)
        t.surface = g.velocity;
    Control c;
    c.direct = true;
    c.brake = 1.;
    double d = 0.;
    for (int i = 0; i < 2000 && g.velocity > .13; ++i) {
        double now = g.velocity;
        g.car = start;
        g.driveGround(g.car, c, 0., 1., tick);
        d += .5 * (now + g.velocity) * tick;
    }
    require(g.motion.paved && std::abs(g.velocity) < .14, "brake failure");
    return d;
}
} // namespace
int main(int argc, char** argv) {
    loadRelief(argv[1]);
    transition();
    for (double speed : {50., 100., 140.}) {
        auto dry = stopping(Rain::Local, speed);
        auto wet = stopping(Rain::Shower, speed);
        auto mid = stopping(Rain::Drizzle, speed);
        std::cout << speed << " km/h stopping dry " << dry << " m light " << mid << " m heavy " << wet << " m\n"
                  << std::flush;
        require(dry < mid && mid < wet && wet < 2. * dry, "loss of traction");
    }
    using E = Exercise;
    bool sweep = argc > 2 && std::string(argv[2]) == "--all";
    int n = 0, passed = 0, hits = 0;
    double distance = 0.;
    for (auto e : {E::Drive, E::AvenueDay, E::AvenueNight, E::AvenueWest, E::Crossroads, E::PortRoad, E::Lakes,
                   E::Gardens, E::Pass, E::ShopWalk}) {
        if (!sweep && e != E::Drive && e != E::AvenueNight && e != E::Pass)
            continue;
        auto seed = std::make_unique<Game>();
        startExercise(*seed, e);
        seed->setFreeDrive(true);
        for (auto rain : {Rain::Drizzle, Rain::Shower, Rain::Clearing}) {
            if (!sweep && (e == E::Pass ? rain != Rain::Drizzle : rain != Rain::Shower))
                continue;
            for (int model = 0; model < MotorSkin::Count; ++model) {
                if (!sweep && model != MotorSkin::Shuttle &&
                    (e == E::Pass || (model != 0 && model != MotorSkin::Bike)))
                    continue;
                ++n;
                auto copy = std::make_unique<Game>(*seed);
                Game& g = *copy;
                if (auto err = g.chooseRide(model))
                    throw std::runtime_error(err);
                g.rain.set(rain, true);
                auto plan = garageCruise(g);
                if (!plan.active())
                    plan = planRoad(g.car.pos, forward(g.car.yaw), g.car.pos, true);
                RoadPilot d;
                require(d.engage(g, plan), "missing route");
                double path = 0.;
                int contacts = 0;
                for (int i = 0; i < 120 * (sweep || e == E::Pass ? 42 : 29); i++) {
                    V last = g.car.pos;
                    g.step(d.update(g, plan));
                    path += flat(last, g.car.pos);
                    contacts += g.water.contacts > 0;
                    if (!d.moving())
                        break;
                }
                distance += path;
                hits += contacts;
                if (!contacts && (path > 10. || d.state == RoadPilot::Arrived) && d.state != RoadPilot::Blocked)
                    ++passed;
                else
                    std::cerr << "scene " << int(e) << " rain " << int(rain) << " model " << model << " hit "
                              << contacts << " path " << path << " state " << int(d.state) << '\n';
            }
        }
    }
    std::cout << "Wet runs " << passed << '/' << n << " distance " << distance / 1000. << " km, " << hits
              << " contacts\n";
    return passed == n ? 0 : 1;
}
