#include "World.h"
#include "Practice.h"
#include "Landscape.h"
#include "Wharf.h"
#include <iostream>
#include <sstream>
#include <cstdlib>

using namespace tide;
namespace fs = std::filesystem;
namespace {
int trial = 0;
void require(bool test, const char* detail) {
    if (!test) {
        std::cerr << "Garage " << trial << ": " << detail << '\n';
        std::exit(1);
    }
}
void selectRide(Game& g, int type) {
    auto error = g.chooseRide(type, {.216, .414, .712});
    require(!error, error);
    if (type < MotorSkin::Count)
        require(g.roadSeat() && g.roadSkin().body() == type, "different vehicle");
    else
        require(g.mode == Mode::Drone && int(g.quad.type) == type - MotorSkin::Count, "different rotorcraft");
}
void checkpoint(const Game& g, const fs::path& tmp) {
    auto before = g.roadSkin();
    auto q = std::make_unique<Game>();
    require(g.save(tmp, true) && q->load(tmp), "load");
    auto after = q->roadSkin();
    require(after.body() == before.body() && after.key == before.key && after.model == before.model &&
                after.factory().model == before.factory().model && after.paint() == before.paint(),
            "body mismatch");
    require(g.mode == q->mode && g.quad.type == q->quad.type &&
                g.traffic.fleet.aboard == q->traffic.fleet.aboard,
            "active seat changed");
    q->step({});
    require(std::isfinite(q->velocity), "step after load");
}
} // namespace
int main(int argc, char** argv) {
    const char* data = argc > 1 ? argv[1] : "Game/data";
    loadRelief(data);
    loadLunarStates(data);
    auto tmp = fs::temp_directory_path() / "universe-garage-cases.tmp";
    int delivered = 0, packed = 0, resumed = 0;
    for (int start = 0; start < 4; ++start)
        for (int type = 0; type < Game::garageCount; ++type) {
            trial = start * 100 + type;
            auto state = std::make_unique<Game>();
            auto& g = *state;
            if (start == 0) {
                equipTrial(g);
                require(g.chooseRide(type) && g.mode == Mode::Foot, "garage bypass in campaign");
            } else if (start == 1 || start == 2)
                startExercise(g, start == 1 ? Exercise::AvenueDay : Exercise::AvenueNight);
            else
                g.enterPeaks();
            g.setFreeDrive(true);
            auto id = g.traffic.fleet.current.key;
            auto mass = g.inspect(scanEV).bill.mass();
            auto stock = g.work.store.mass();
            selectRide(g, type);
            ++delivered;
            require(g.traffic.fleet.current.key == id &&
                        std::abs(g.inspect(scanEV).bill.mass() - mass) < 1.e-6 && g.work.store.mass() == stock,
                    "materials created");
            V p = g.active().pos;
            if (type < MotorSkin::Count)
                require(p.y >= g.floorAt(p) - .02 && p.y >= g.waterAt(p) - .12, "underground delivery");
            checkpoint(g, tmp);
            Control gas;
            gas.move = 1.;
            gas.direct = true;
            for (int i = 0; i < 105; ++i)
                g.step(gas);
            require(length(g.active().pos - p) > .08, "vehicle failed to move");
            checkpoint(g, tmp);
            resumed += 2;
        }
    for (int type = 0; type < MotorSkin::Count; ++type) {
        trial = 400 + type;
        Game g;
        auto van = g.traffic.vehicle(3);
        require(g.takeWheel({van}), "traffic");
        g.setFreeDrive(true);
        g.car = {{14., 0., 20.}, 0.};
        g.body = g.car;
        g.velocity = 10.;
        g.motion.lateral = .84;
        auto vehicle = g.car;
        auto tonnes = g.inspect(scanEV).bill.mass();
        selectRide(g, type);
        require(g.car.pos == vehicle.pos && g.car.yaw == vehicle.yaw && g.velocity == 10. &&
                    g.motion.lateral == .84 && g.roadSkin().key == van.skin.key && !g.traffic.available(3),
                "momentum");
        require(g.inspect(scanEV).bill.mass() == tonnes, "replacement changed donor");
        auto skin = g.roadSkin();
        checkpoint(g, tmp);
        auto lead = g.traffic.vehicle(9);
        require(g.takeWheel({lead}), "second driver");
        checkpoint(g, tmp);
        auto old = std::find_if(g.traffic.fleet.rest.begin(), g.traffic.fleet.rest.end(),
                                [&](auto& m) { return m.car.skin.key == van.skin.key; });
        require(old != g.traffic.fleet.rest.end() && old->car.skin.body() == type, "body at rest");
        require(g.takeWheel({old->car}) && g.roadSkin().body() == type, "reboard");
        ++packed;
    }
    Game g;
    g.setFreeDrive(true);
    auto cycle = cycleMotor({14., 0., 20.}, 0.);
    require(g.takeWheel({cycle}), "bike");
    auto kg = g.inspect(scanEV).bill.mass();
    selectRide(g, MotorSkin::Shuttle);
    require(kg == g.inspect(scanEV).bill.mass() && g.runningGear().halfBase > 3. &&
                g.roadSkin().drive().kg > 11000.,
            "bike conversion duplicates resources");
    checkpoint(g, tmp);
    selectRide(g, MotorSkin::Bike);
    g.velocity = 10.;
    g.blocks.push_back({g.car.pos, {100., 1., 100.}});
    require(g.chooseRide(MotorSkin::Shuttle) && g.cycling() && g.velocity == 10., "bad exchange rollback");
    require(g.chooseRide(-1) && g.chooseRide(Game::garageCount) && g.cycling(), "invalid type");
    Fleet corrupt;
    for (auto entry :
         {"FLEET2 0 0 1 0 4 1 1 0 5 79", "FLEET2 0 0 1 0 4 1 1 0 -1 8", "FLEET2 0 0 1 0 1 1 1 0 4 13"}) {
        std::istringstream f(entry);
        require(!corrupt.load(f), "corrupt body accepted");
    }
    fs::remove(tmp);
    std::cout << "Garage selected " << delivered << ", resumed " << resumed << ", changed while moving "
              << packed << ", rollback, aerial and donor checks OK\n";
}
