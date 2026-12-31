#include "RoadPilot.h"
#include "MapMove.h"
#include "Practice.h"
#include "Landscape.h"
#include "Roads.h"
#include <chrono>
#include <iostream>
#include <cstdlib>

using namespace tide;
namespace {
const char* town = "";
int type = 0;
void require(bool value, const char* rule) {
    if (!value) {
        std::cerr << town << " " << type << " failed " << rule << "\n";
        std::exit(1);
    }
}
} // namespace
int main(int argc, char** argv) {
    const char* data = argc > 1 ? argv[1] : "Game/data";
    loadRelief(data);
    loadLunarStates(data);
    const bool extended = argc > 2 && std::string(argv[2]) == "--all";
    const char* cities[] = {"Shanghai",    "Tokyo",     "Lhasa",   "London",    "Santiago",       "Lagos",
                            "Nanjing",     "Paris",     "Beijing", "New York",  "Berlin",         "Delhi",
                            "Cairo",       "Oslo",      "Nairobi", "Cape Town", "Rio de Janeiro", "Vancouver",
                            "Mexico City", "Melbourne", "Geneva",  "Helsinki",  "Addis Ababa"};
    auto start = std::make_unique<Game>();
    equipTrial(*start);
    const Geo ocean{-2.7, .05};
    require(!MapMove::allowed(*start) && MapMove::place(*start, ocean, true), "campaign bypass");
    start->setFreeDrive(true);
    int attempts = 0, miss = 0, redirects = 0, stops = 0;
    int moved = 0, paved = 0, flown = 0;
    double worst = 0., time = 0.;
    for (int i = 0; i < (extended ? int(std::size(cities)) : 6); ++i) {
        town = cities[i];
        auto& results = matchPlace(town);
        require(!results.empty(), "unknown destination");
        auto& site = townSites().at(results.front());
        for (type = 0; type < Game::garageCount; ++type) {
            auto state = std::make_unique<Game>(*start);
            auto& g = *state;
            bool fly = type >= MotorSkin::Count;
            require(!g.chooseRide(type, {.51, .34, .708}), "garage");
            auto pilot = g.body.pos, old = g.car.pos;
            auto skin = g.roadSkin();
            auto mass = g.work.store.mass();
            auto t0 = std::chrono::steady_clock::now();
            auto error = MapMove::place(g, site.location, fly);
            auto elapsed =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            time = std::max(time, elapsed);
            require(!error, error);
            auto p = g.active().pos;
            auto d = flat(p, site.pos);
            require(std::isfinite(p.y) && p.y >= g.floorAt(p) - .03 && p.y >= g.waterAt(p) - .12 &&
                        g.clearSurface(p, p, g.mode),
                    "blocked starting point");
            require(g.work.store.mass() == mass && g.earth == start->earth && g.proper == start->proper,
                    "changed cargo or time");
            require(g.roadSkin().key == skin.key && g.roadSkin().body() == skin.body() &&
                        g.roadSkin().paint() == skin.paint(),
                    "changed car");
            if (fly) {
                require(d < .015 && g.body.pos == pilot && g.car.pos == old && g.quad.live &&
                            int(g.quad.type) == type - MotorSkin::Count,
                        "aerial placement");
                ++flown;
            } else {
                require(g.roadSeat() && g.body.pos == g.car.pos && g.traffic.fleet.aboard && d <= 42.01 &&
                            g.velocity == 0.,
                        "seat transfer");
                worst = std::max(worst, d);
                paved += roadSample(p).paved();
            }
            if (!fly && (extended || (type == 0 && i < 3) || (i == 0 && type >= MotorSkin::Count - 4))) {
                auto trial = std::make_unique<Game>(g);
                auto& car = *trial;
                auto plan = garageCruise(car);
                bool custom = plan.active();
                if (!custom)
                    plan = planRoad(p, forward(car.car.yaw), p, true);
                RoadPilot ai;
                int contacts = 0, count = 0, wait = 0;
                double range = 0.;
                bool go = ai.engage(car, plan);
                for (; count < 42 * 120 && ai.moving() && range < 60.; ++count) {
                    auto ctrl = ai.update(car, plan);
                    car.step(ctrl);
                    contacts += car.water.contacts > 0;
                    wait += std::abs(car.velocity) < .1;
                    range = std::max(range, flat(p, car.car.pos));
                }
                if (!go || contacts || range <= 42. || ai.state == RoadPilot::Blocked ||
                    ai.state == RoadPilot::Departing) {
                    std::cerr << town << " " << type << " engaged " << go << " custom " << custom
                              << " contacts " << contacts << " distance " << range << " state " << ai.state
                              << " ticks " << count << " wait " << wait << "\n";
                    ++miss;
                }
                redirects += custom;
                stops = std::max(stops, wait);
                ++attempts;
            }
            Control gas;
            gas.move = 1.;
            gas.direct = true;
            for (int step = 0; step < 144; ++step)
                g.step(gas);
            require(length(g.active().pos - p) > .4, "cannot drive away");
            ++moved;
        }
    }
    std::cout << "Tour " << (attempts - miss) << "/" << attempts << " maximum stopped seconds " << stops / 120.
              << " local " << redirects << "\n";
    require(attempts && !miss, "automatic departure after relocation");
    require(paved + flown == moved, "selected city centre not on road");
    require(!start->chooseRide(0), "car");
    auto a = std::make_unique<Game>(*start);
    require(MapMove::place(*a, ocean, false) && a->car.pos == start->car.pos, "vehicle sent into ocean");
    require(!MapMove::place(*a, ocean, true) && a->mode == Mode::Drone && a->car.pos == start->car.pos,
            "unreachable sea");
    require(a->drone.pos.y > a->waterAt(a->drone.pos) + 10., "aircraft too low");
    require(MapMove::place(*a, {std::numeric_limits<double>::quiet_NaN(), 0.}, true) != nullptr,
            "bad longitude");
    require(MapMove::place(*a, {0., 1.61}, true) != nullptr, "bad latitude");
    a->system = 1;
    require(!MapMove::allowed(*a), "earth only");
    std::cout << "Surface relocation " << moved << " starts, " << paved << " on road, " << flown
              << " drones, worst " << worst << " m / " << time << " ms\n";
}
