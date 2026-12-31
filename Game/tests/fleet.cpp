#include "World.h"
#include "Wharf.h"
#include "Landscape.h"
#include "Districts.h"
#include "Practice.h"
#include "RoadPilot.h"
#include <cstdlib>
#include <iostream>
#include <sstream>
using namespace tide;
namespace {
void require(bool ok, const char* reason) {
    if (!ok) {
        std::cerr << reason << "\n";
        std::exit(1);
    }
}
void resume(const Game& g) {
    Game restored;
    auto path = std::filesystem::temp_directory_path() / "universe-street-transfer.sav";
    require(g.save(path) && restored.load(path), "could not reload acquired vehicle");
    std::filesystem::remove(path);
    require(restored.traffic.fleet.current.key == g.traffic.fleet.current.key &&
                restored.traffic.fleet.rest.size() == g.traffic.fleet.rest.size() &&
                restored.traffic.fleet.aboard == g.traffic.fleet.aboard &&
                restored.traffic.withdrawn == g.traffic.withdrawn && g.mode == restored.mode &&
                length(g.car.pos - restored.car.pos) < .01 && g.velocity == restored.velocity &&
                g.coach == restored.coach && g.roadSkin().paint() == restored.roadSkin().paint(),
            "handoff state changed on reload");
}
void drive(Game& g, int index) {
    auto car = g.traffic.vehicle(index);
    double speed = g.traffic.speed(index);
    auto target = g.aimVehicle({}, car.centre() + V{0., 4., 0.}, {0., -1., 0.});
    require(target && target.unit.skin.key == car.skin.key, "incorrect reticle target");
    auto route = convoyRoute(g.traffic, car.skin.key);
    require(route.active() && route.laneCentre, "no followable lane");
    require(g.takeWheel(target), "transfer rejected");
    require(g.roadSeat() && g.traffic.fleet.aboard && g.roadSkin().paint() == car.skin.paint() &&
                g.coach == car.skin.model && g.car.pos == car.pos && fabs(wrap(g.car.yaw - car.yaw)) < 1.e-7 &&
                fabs(g.velocity - speed) < 1.e-6,
            "wrong vehicle or lost momentum");
    require(!g.takeWheel(target), "double claim");
    RoadPilot driver;
    require(driver.engage(g, route) && driver.engaged(), "autodrive not available after transfer");
    Game trial = g;
    V start = trial.car.pos;
    for (int i = 0; i < 180; ++i)
        trial.step(driver.update(trial, route));
    require(driver.engaged() && driver.state != RoadPilot::Blocked, "driver failed to join lane");
    Control manual;
    manual.strafe = .5;
    require(driver.update(trial, route, manual).strafe == manual.strafe && !driver.engaged(),
            "lost first steering input");
    if (speed > 2.3)
        require(flat(start, trial.car.pos) > .15, "car would not move on cruise");
    V p = car.pos, v{};
    g.traffic.contact(p, car.yaw, 1., 2., 1.5, 1600., v);
    require(length(car.pos - p) < .01, "invisible traffic collision");
}
} // namespace
int main(int argc, char** argv) {
    loadLunarStates(argc > 1 ? argv[1] : "Game/data");
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    {
        Game rider;
        auto bike = cycleMotor({166.094, 0., 33.}, 0.);
        require(rider.takeWheel({bike}), "cycle");
        require(rider.traffic.fleet.cycled(bike.pos) && !cityObstacle(bike.pos, .29, &rider.traffic.fleet),
                "vacated cycle still colliding");
        require(rider.inspect(scanEV).bill.mass() < 36., "rider must not be recycled");
        rider.car.pos.x = 161.5;
        Control input;
        input.direct = true;
        input.move = 1.;
        double lean = 0.;
        for (int i = 0; i < 353; ++i) {
            if (i > 289)
                input.strafe = .53;
            rider.step(input);
            lean = std::max(lean, std::abs(rider.motion.roll));
        }
        require(lean > .31 && rider.motion.tyres[0].normal > 1. && rider.motion.tyres[2].normal > 1. &&
                    rider.motion.tyres[1].normal == 0. && rider.motion.tyres[3].normal == 0.,
                "two wheel contact and lean");
        resume(rider);
        rider.command(Command::Car);
        require(rider.mode == Mode::Foot, "dismount");
        auto personal = rider.traffic.fleet.rest.front().car;
        require(rider.takeWheel({personal}) && !rider.cycling(), "switch to personal car");
        resume(rider);
        require(rider.takeWheel({rider.traffic.fleet.rest.front().car}) && rider.cycling(), "cycle restored");
        resume(rider);
    }
    Game g;
    for (int index = 0; index < Traffic::count; index++) {
        drive(g, index);
        require(!g.traffic.available(index), "convoy agent still live");
        for (int k = 0; k < 12; ++k)
            g.step({});
        if (index % 5 == 0)
            resume(g);
    }
    resume(g);
    require(g.traffic.fleet.rest.size() == Traffic::count, "unexpected stowed vehicles");
    auto first = g.traffic.fleet.rest.front().car;
    require(g.takeWheel({first}) && g.traffic.fleet.current.key.source == MotorSource::Personal,
            "reclaim original");
    resume(g);
    g.command(Command::Car);
    require(!g.traffic.fleet.aboard && g.mode == Mode::Foot && flat(g.car.pos, g.body.pos) < 10.,
            "exit at car");
    for (int i = 0; i < donorCount; ++i) {
        if (!motorDonor(i))
            continue;
        Game game;
        auto vehicle = salvageMotor(i);
        require(game.takeWheel({vehicle}) && game.car.pos == vehicle.pos && (game.taken & (1u << i)) &&
                    game.traffic.fleet.current.key == vehicle.skin.key,
                "donor mismatch");
        resume(game);
    }
    int local = 0, highway = 0;
    for (auto exercise : {Exercise::Causeway, Exercise::AvenueDay, Exercise::Boulevard, Exercise::Backstreet,
                          Exercise::Crossroads}) {
        Game site;
        startExercise(site, exercise);
        site.step({});
        auto& flow = site.traffic;
        for (int k = Traffic::count; k < flow.total(); ++k) {
            if (length(site.active().pos - flow.pose(k).pos) > 350.)
                continue;
            Game probe = site;
            auto id = flow.key(k);
            drive(probe, k);
            auto& t = probe.traffic;
            if (k < flow.localEnd())
                local++;
            else
                highway++;
            // Drop and reload stream subscriptions. Alias protection must
            // survive index changes and a lane returning after eviction.
            for (V near : {V{1.e7, 0., 1.e7}, site.active().pos}) {
                t.neighbourhood(.1, probe.earth, near, probe.body.pos, probe.car.pos, {}, probe.car.yaw, {});
                for (int j = Traffic::count; j < t.total(); ++j)
                    require(!t.available(j) || t.key(j) != id, "claimed traffic reappeared after streaming");
            }
            resume(probe);
        }
    }
    std::cout << local << " local, " << highway << " intercity vehicles driven\n";
    require(local > 4 && highway > 0, "missing moving lane coverage");
    Game bus;
    auto b = busMotor(homeBerth());
    bus.body.pos = b.pos + V{0., 0., 3.};
    require(cityObstacle(b.pos, .2) && bus.takeWheel({b}) && !cityObstacle(b.pos, .2, &bus.traffic.fleet),
            "terminal ghost");
    resume(bus);
    std::istringstream bad("FLEET 1 999 2 0 0 1 1 1");
    Fleet corrupt;
    require(!corrupt.load(bad), "accepted oversized garage");
    std::cout << "Convoy, terminal, depot, identity and save continuity OK\n";
}
