#include "World.h"
#include "Landscape.h"
#include "Practice.h"
#include "RoadPilot.h"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
using namespace tide;
namespace {
void expect(bool ok, const char* why) {
    if (!ok) {
        std::cerr << why << "\n";
        std::exit(1);
    }
}
void releaseAndResume() {
    auto start = std::make_unique<Game>();
    startExercise(*start, Exercise::Causeway);
    start->step({});
    int index = start->traffic.localEnd();
    expect(index < start->traffic.total(), "no through traffic");
    auto target = start->traffic.vehicle(index);
    auto current = start->traffic.fleet.current.key;
    for (int parked = 0; parked < 5; ++parked) {
        auto scene = std::make_unique<Game>(*start);
        auto& g = *scene;
        if (parked == 1)
            g.motion.handbrake = true;
        if (parked == 2)
            g.car.pos += right(g.car.yaw) * 1.54;
        if (parked == 3)
            g.car.yaw = wrap(g.car.yaw + pi);
        if (parked == 4)
            g.velocity = -2.;
        auto first = g.car.pos;
        expect(g.takeWheel({target}), "could not take a car on a through lane");
        auto& cars = g.traffic.fleet.rest;
        expect(cars.size() == 1 && cars.front().car.skin.key == current && cars.front().car.pos == first,
               "duplicate or warped vehicle");
        expect(bool(cars.front().run.service) == !parked, "bad lane eligibility");
        if (parked)
            continue;
        for (int k = 0; k < 400; ++k)
            g.step({});
        const auto& car = cars.front();
        expect(length(car.coast) > 1. && flat(first, car.car.pos) > 4., "original car blocked traffic");
        auto path = std::filesystem::temp_directory_path() / "universe-lane-release.sav";
        auto loaded = std::make_unique<Game>();
        expect(g.save(path, true) && loaded->load(path), "service save round trip failed");
        auto& restored = loaded->traffic.fleet.rest.front();
        expect(restored.car.pos == car.car.pos && restored.run.service == car.run.service &&
                   restored.run.s == car.run.s && restored.coast == car.coast,
               "service lost motion");
        std::ifstream input(path, std::ios::binary);
        std::string valid((std::istreambuf_iterator<char>(input)), {});
        input.close();
        const auto record = valid.find("THROUGH 1\n0 ");
        expect(valid.find("FARTIDE 45") == 0 && record != std::string::npos, "expected sparse handover record");
        for (const char* invalid :
             {"THROUGH 2\n0 ", "THROUGH 1\n1 ", "THROUGH 1\n0 -1 ", "THROUGH 1\n0 7 1e25 "}) {
            auto corrupt = valid;
            corrupt.replace(record, 12, invalid);
            std::ofstream(path, std::ios::binary | std::ios::trunc) << corrupt;
            expect(!loaded->load(path), "corrupt service accepted");
        }
        std::filesystem::remove(path);
        auto before = length(restored.coast);
        loaded->step({});
        expect(std::abs(length(restored.coast) - before) < .1 && flat(restored.car.pos, car.car.pos) < .25,
               "jump on resume");
        auto pick = loaded->aimVehicle({}, restored.car.centre() + V{0., 4., 0.}, {0., -1., 0.});
        auto route = convoyRoute(loaded->traffic, current);
        expect(pick && pick.unit.skin.key == current && pick.speed > 1. && route.circuit &&
                   route.lengths.back() > 2400.,
               "lost car or return lane");
        expect(loaded->takeWheel(pick) && std::abs(loaded->velocity - pick.speed) < 1.e-6 &&
                   loaded->traffic.fleet.rest.size() == 1,
               "handover changed momentum");
        auto& old = loaded->traffic.fleet.rest.front();
        auto at = old.car.pos;
        loaded->car.pos.x += 1500.;
        loaded->settleVehicles(tick);
        expect(old.car.pos == at && old.coast == V{}, "distant traffic still ran");
    }
}
} // namespace
int main(int argc, char** argv) {
    loadLunarStates(argc > 1 ? argv[1] : "Game/data");
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    int trials = 0, blocked = 0, collisions = 0, errors = 0, stalled = 0, open = 0;
    double total = 0, peak = 0., longest = 0.;
    releaseAndResume();
    bool full = argc >= 3 && std::string(argv[2]) == "--long";
    bool all = full || (argc >= 3 && std::string(argv[2]) == "--all");
    int seconds = full ? 660 : 120;
    using E = Exercise;
    for (int id :
         {-1, int(E::Causeway), int(E::AvenueDay), int(E::Boulevard), int(E::Backstreet), int(E::Crossroads)}) {
        auto seed = std::make_unique<Game>();
        if (id >= 0)
            startExercise(*seed, E(id));
        seed->step({});
        auto& flow = seed->traffic;
        for (int i = id < 0 ? 0 : Traffic::count; i < (id < 0 ? Traffic::count : flow.total()); ++i) {
            if (!flow.available(i) || (id >= 0 && length(seed->active().pos - flow.pose(i).pos) > 378.))
                continue;
            if (!all && i != (id < 0 ? 3 : 24) && i != (id < 0 ? 18 : 31) &&
                !(id == int(E::Causeway) && (i == 32 || i == 33)) &&
                !(id == int(E::Backstreet) && (i == 25 || i == 36)) &&
                !(id == int(E::Crossroads) && (i == 25 || i == 37)))
                continue;
            auto state = std::make_unique<Game>(*seed);
            auto& g = *state;
            auto unit = flow.vehicle(i);
            auto plan = convoyRoute(flow, unit.skin.key);
            RoadPilot d;
            ++trials;
            if (!plan.circuit)
                ++open;
            if (!g.takeWheel({unit}) || !d.engage(g, plan)) {
                ++errors;
                std::cerr << "fail " << id << " " << i << std::endl;
                continue;
            }
            double dist = 0., maxErr = 0.;
            int hit = 0, halt = 0, wait = 0, first = -1;
            double firstSpeed = 0.;
            for (int k = 0; k < seconds * 120 && d.moving(); k++) {
                auto old = g.car.pos;
                auto input = d.update(g, plan);
                g.step(input);
                dist += flat(old, g.car.pos);
                maxErr = std::max(maxErr, std::abs(d.error));
                if (g.water.contacts > 0) {
                    ++hit;
                    if (first < 0) {
                        first = k;
                        firstSpeed = g.velocity;
                    }
                }
                halt = std::abs(g.velocity) < .1 ? halt + 1 : 0;
                wait = std::max(wait, halt);
            }
            bool bad = !d.moving();
            bool stuck = dist < 100. || wait > 45 * 120 || (full && dist < .98 * plan.lengths.back());
            total += dist;
            blocked += bad;
            collisions += hit > 0;
            stalled += stuck;
            peak = std::max(peak, maxErr);
            longest = std::max(longest, wait / 120.);
            if (hit || bad || stuck)
                std::cerr << id << " " << i << " lap " << plan.lengths.back() << " c " << plan.circuit
                          << " contacts " << hit << " first " << first << " v " << firstSpeed << " dist "
                          << dist << " err " << maxErr << " state " << d.state << " wait " << wait / 120.
                          << std::endl;
        }
        std::cout << id << " " << trials << " open " << open << " km " << total / 1000 << " failed " << errors
                  << " impacts " << collisions << " blocked " << blocked << " stalled " << stalled << " peak "
                  << peak << " wait " << longest << std::endl;
    }
    expect(trials >= (all ? 144 : 13) && !open && !errors && !collisions && !blocked && !stalled && peak < .8,
           "incomplete city takeover");
}
