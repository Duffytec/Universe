#include "Practice.h"
#include "ScoutPilot.h"
#include "RoadPilot.h"
#include "Landscape.h"
#include <chrono>
#include <iostream>
using namespace tide;
namespace {
void require(bool ok, const char* name) {
    if (!ok)
        throw std::runtime_error(name);
}
using E = Exercise;
struct Results {
    int trials = 0, ok = 0, impacts = 0, framed = 0, count = 0, miss = 0;
    double delay = 0., speed = 0., longest = 0., distance = 0.;
    void run(Game& g, E e, int model, int air, int seconds) {
        auto origin = g.car.pos;
        auto route = garageCruise(g);
        if (!route.active())
            route = planRoad(origin, forward(g.car.yaw), origin, true);
        RoadPilot d;
        require(d.engage(g, route), "no drive");
        g.quad.type = Quad::Platform(air);
        ScoutPilot camera;
        ++trials;
        if (auto error = camera.film(g)) {
            std::cerr << int(e) << " launch " << model << ' ' << air << " " << error << '\n';
            return;
        }
        double locked = -1., start = g.proper, peak = 0.;
        int contacts = 0;
        V prev = origin;
        const int frames = seconds * 120;
        for (int i = 0; i < frames && g.paired(); ++i) {
            if (i == 1200 && int(e) % 2)
                camera.orbit(.57, .013);
            if (i == 1850 && int(e) % 2)
                camera.orbit(-.38, -.046);
            auto action = d.update(g, route);
            auto was = g.drone.pos;
            camera.alongside(g, action);
            require(std::abs(g.proper - start - (i + 1) * tick) < 1.e-6, "double simulation");
            require(g.roadSeat() && g.quad.velocity.GetSquaredLength() <= 64.01 * 64.01 &&
                        length(g.drone.pos - was) < .62,
                    "teleport");
            ++count;
            distance += flat(g.car.pos, prev);
            prev = g.car.pos;
            if (g.quad.impact > .1 || g.water.contacts > 0)
                ++contacts;
            if (!g.airborneCamera())
                continue;
            if (locked < 0)
                locked = i * tick;
            speed = std::max(speed, std::abs(g.velocity));
            peak = std::max(peak, length(g.car.pos - g.drone.pos));
            if (i % 12 == 0 && i * tick > locked + .85) {
                V view = g.quad.optics(g.drone.pitch).turn({0., 0., -1.});
                double fov = atan(tan(33. * pi / 180.) / g.quad.focal);
                V sight = unit(g.car.pos + V{0., .52 * g.roadSkin().size().y, 0.} - g.drone.pos);
                if (view.Dot(sight) > cos(fov))
                    ++framed;
                else
                    ++miss;
            }
        }
        delay = std::max(delay, locked);
        longest = std::max(longest, peak);
        impacts += contacts;
        if (contacts || locked < 0. || !g.paired()) {
            std::cerr << "fail " << int(e) << ' ' << model << ' ' << air << " contacts " << contacts
                      << " range " << peak << " lock " << locked << " elapsed " << g.proper - start << ' '
                      << g.message << '\n';
            return;
        }
        ++ok;
    }
};
void hands() {
    Game g;
    startExercise(g, E::Drive);
    ScoutPilot camera;
    g.stage = 1;
    g.freeDrive = false;
    require(camera.film(g) && !g.paired(), "early camera unlock");
    g.stage = 2;
    g.droneCharge = 2.;
    require(camera.film(g) && !g.paired(), "launch low battery");
    g.droneCharge = 100.;
    require(!camera.film(g), "launch");
    for (int k = 0; k < 330; ++k)
        camera.alongside(g, {});
    require(g.airborneCamera() && g.droneCharge < 99.95, "in-flight charging");
    double before = g.droneCharge;
    auto id = g.roadSkin().key;
    g.wing = Game::Wing::Free;
    Control fly;
    fly.move = fly.lift = 1.;
    fly.direct = true;
    auto enter = g.drone.pos;
    V p = g.car.pos;
    for (int k = 0; k < 276; ++k) {
        auto coast = ScoutPilot::split(g, fly, false);
        require(coast.brake == 1. && !coast.lift && !coast.move, "wheel isolation");
        camera.alongside(g, coast, fly);
    }
    require(g.droneCharge < before && flat(g.car.pos, p) < .01 && flat(g.drone.pos, enter) > 8. &&
                g.drone.pos.y > enter.y + 12.,
            "manual flight");
    require(!camera.film(g) && g.wing == Game::Wing::Tracking && g.roadSkin().key == id, "resume");
    for (int k = 0; k < 600; ++k)
        camera.alongside(g, {});
    auto file = std::filesystem::temp_directory_path() / "universe-flightcam-test.sav";
    auto next = std::make_unique<Game>();
    require(g.save(file, true) && next->load(file) && !next->paired() && next->roadSeat() &&
                next->droneCharge == g.droneCharge,
            "load in car");
    std::filesystem::remove(file);
    g.droneCharge = 2.;
    g.kit.trail(12, 3, 34.);
    camera.alongside(g, {});
    require(!g.sensing() && !g.kit.path, "mixed aerial and dashboard clouds");
    require(!g.paired() && g.roadSeat(), "low battery ends only flight");
    g.setFreeDrive(true);
    require(!camera.film(g), "relaunch");
    g.command(Command::Car);
    require(!g.paired() && g.mode == Mode::Foot, "dismount with camera");
}
} // namespace
int main(int argc, char** argv) {
    loadRelief(argv[1]);
    loadLunarStates(argv[1]);
    bool full = argc > 2 && std::string(argv[2]) == "--all";
    std::cout << std::unitbuf;
    hands();
    Results r;
    for (E e : {E::AvenueDay, E::Drive, E::AvenueWest, E::Crossroads, E::PortRoad, E::AvenueNight, E::Gardens,
                E::ShopWalk}) {
        if (!full && e != E::AvenueDay && e != E::Drive)
            continue;
        auto seed = std::make_unique<Game>();
        startExercise(*seed, e);
        seed->setFreeDrive(true);
        for (int type = 0; type < MotorSkin::Count; ++type) {
            if (!full && type != 0 && type != MotorSkin::Shuttle && type != MotorSkin::Bike)
                continue;
            auto chosen = std::make_unique<Game>(*seed);
            require(!chosen->chooseRide(type), "vehicle deployment");
            for (int model = 0; model < Quad::Count; model++) {
                if (!full && model == Quad::Micro && type != MotorSkin::Bike)
                    continue;
                auto game = std::make_unique<Game>(*chosen);
                r.run(*game, e, type, model, full ? 31 : 19);
            }
        }
    }
    for (auto e : {E::Polders, E::Causeway, E::Pass, E::Lakes}) {
        if (!full && e != E::Polders)
            continue;
        Game g;
        startExercise(g, e);
        g.setFreeDrive(true);
        r.run(g, e, g.coach, Quad::X2, full ? 97 : 53);
    }
    std::cout << "Companion " << r.ok << '/' << r.trials << " for " << r.distance * .001 << " km, " << r.count
              << " dual ticks, " << r.impacts << " contacts, lock " << r.delay << " s max, framed " << r.framed
              << "/" << r.framed + r.miss << " speed " << r.speed * 3.6 << " km/h, far " << r.longest << " m\n";
    return r.ok == r.trials && r.framed > 99 * r.miss ? 0 : 1;
}
