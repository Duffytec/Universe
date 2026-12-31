#include "World.h"
#include "Practice.h"
#include "Landscape.h"
#include "ScoutPilot.h"
#include <iostream>
#include <stdexcept>
#include <memory>
using namespace tide;
namespace fs = std::filesystem;
namespace {
int taken = 0, saved = 0;
void need(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}
MotorTarget target(const Game& g, int id) {
    for (auto a : g.streetTargets({}, g.eye()))
        if (a.unit.skin.printed() && a.unit.skin.key.id == uint64_t(id))
            return a;
    throw std::runtime_error("no such rover");
}
void resume(Game& g, const fs::path& path) {
    auto loaded = std::make_unique<Game>();
    need(g.save(path, true) && loaded->load(path), "resume mounted");
    need(g.work.pilot == loaded->work.pilot && g.site() == loaded->site() && g.mode == loaded->mode &&
             g.traffic.fleet.current.key == loaded->traffic.fleet.current.key,
         "changed controls");
    need(loaded->work.pieces.size() == g.work.pieces.size() &&
             std::abs(loaded->work.store.mass() - g.work.store.mass()) < 1.e-6,
         "copied workshop mass");
    for (auto& a : g.work.pieces) {
        auto& b = *loaded->work.find(a.id);
        need(a.order.parent == b.order.parent && std::abs(a.mass() - b.mass()) < 1.e-6, "load attachment");
    }
    loaded->step({});
    need(std::isfinite(loaded->car.pos.y), "finite");
    ++saved;
}
void mount(Game& g, int id) {
    auto a = target(g, id);
    auto old = g.traffic.fleet.current.key;
    V hit = a.unit.centre();
    auto b = g.aimVehicle({}, g.eye(), unit(hit - g.eye()), &hit);
    need(b && a.unit.skin.key == b.unit.skin.key, "sample selected another chassis");
    need(g.takeWheel(a) && !g.traffic.fleet.aboard && g.work.pilot == id && g.mode == Mode::Car, "mount");
    need(g.traffic.fleet.current.key == old && g.traffic.fleet.rest.empty(), "left a duplicate");
    need(!g.takeWheel(a), "already active");
    ++taken;
}
} // namespace
int main(int argc, char** argv) {
    auto data = argc > 1 ? argv[1] : "Game/data";
    loadRelief(data);
    loadLunarStates(data);
    auto file = fs::temp_directory_path() / "universe_printed_vehicle_test.tmp";
    for (bool free : {false, true}) {
        auto game = std::make_unique<Game>();
        auto& g = *game;
        equipTrial(g);
        g.setFreeDrive(free);
        double initial = g.work.store.mass();
        for (double offset : {-3., 3.}) {
            g.body = {{offset, 0., 20.}, 0., -.14};
            Order a;
            a.product = Rover;
            if (!g.print(a))
                throw std::runtime_error(g.message);
            if (offset > 0.)
                continue;
            a.product = Collector;
            a.socket = Roof;
            a.parent = 1;
            if (!g.print(a))
                throw std::runtime_error(g.message);
        }
        g.body = {{0., 0., 24.}, 0., -.12};
        auto ev = g.car.pos;
        g.work.find(1)->v = {1., .5, -4.};
        mount(g, 1);
        need(g.velocity == 4. && g.motion.lateral == 1. && g.work.find(1)->v == V(0., .5, 0.),
             "incoming momentum");
        resume(g, file);
        mount(g, 3);
        need(g.work.find(1)->v == V(1., .5, -4.), "outgoing momentum");
        need(!g.velocity && !g.motion.lateral, "crossed drivetrains");
        resume(g, file);
        need(g.roadCar.pos == ev, "lost car");
        auto other = target(g, 1), bad = other;
        bad.unit.skin.key.id = 2;
        need(!g.takeWheel(bad) && g.work.pilot == 3, "selected solar panel");
        bad.unit.skin.key.id = UINT64_MAX;
        need(!g.takeWheel(bad), "bad ID");
        bad = other;
        bad.unit.pos.z += 27.;
        need(!g.takeWheel(bad), "stale rover");
        for (auto t : g.streetTargets({}, g.eye()))
            if (t.unit.skin.key == g.roadSkin().key) {
                need(g.takeWheel(t), "back to road");
                break;
            }
        need(g.roadSeat() && g.car.pos == ev && g.traffic.fleet.rest.empty(), "wrong car");
        mount(g, 1);
        auto current = g.car.pos;
        g.command(Command::Car);
        need(g.mode == Mode::Foot && (!free || flat(g.body.pos, current) < 5.), "remote dismount");
        need(std::abs(initial - g.work.store.mass() - g.work.find(1)->mass() - g.work.find(3)->mass()) < 1.e-6,
             "material accounting");
        g.command(Command::Drone);
        mount(g, 3);
        resume(g, file);
    }
    {
        auto app = std::make_unique<Game>();
        auto& g = *app;
        startExercise(g, Exercise::RedRover);
        g.command(Command::Car);
        need(g.mode == Mode::Foot && !g.work.pilot && g.site() == 2, "EVA");
        auto id = g.work.pieces.front().id;
        need(g.streetTargets({bayMotor(g.car.pos, 0., {0., 1., 0.}, 2)}, g.eye()).size() == 1,
             "city vehicle on red planet");
        mount(g, id);
        resume(g, file);
        ScoutPilot scout;
        need(!scout.engage(g, g.car.pos + forward(g.car.yaw) * 54.), "terrain pilot");
        double lateral = 0., worst = 0.;
        for (int n = 0; n < 120 * 45 && scout.moving(); ++n) {
            g.step(scout.update(g));
            auto& a = *g.work.find(id);
            auto& b = g.work.pieces.back();
            auto d = b.p - a.p;
            lateral = std::max(lateral, flat(a.p, b.p));
            worst = std::max(worst, std::abs(length(d) - length(b.offset)));
            need(b.order.parent == id && b.order.product == Collector && b.order.socket == Roof &&
                     std::abs(d.Dot(forward(a.yaw, a.pitch))) < .00001 && d.y > 0.,
                 "panel mount axis");
        }
        std::cout << "54 m trail, panel lateral offset up to " << lateral << " m, mount error " << worst
                  << " m\n";
        need(scout.state == ScoutPilot::Hold, "terrain drive");
        need(worst < 1.e-6, "detached panel");
    }
    {
        auto app = std::make_unique<Game>();
        auto& g = *app;
        equipTrial(g);
        g.enterPeaks();
        auto a = g.streetTargets({}, g.eye());
        need(a.size() == 1 && g.takeWheel(a.front()) && g.roadSeat(), "valley seat");
        resume(g, file);
        g.command(Command::Car);
        need(g.mode == Mode::Foot && !g.traffic.fleet.aboard, "valley dismount");
    }
    fs::remove(file);
    std::cout << taken << " exact workshop transfers, " << saved << " restores. Road, snow and Red Plain OK.\n";
}
