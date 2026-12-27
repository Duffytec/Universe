#include "World.h"
#include "Blueprint.h"
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <memory>
#include <filesystem>
using namespace tide;
namespace fs = std::filesystem;
void need(bool ok, const char* why) {
    if (!ok)
        throw std::runtime_error(why);
}
std::unique_ptr<Game> makeBoat(bool floats = false) {
    auto game = std::make_unique<Game>();
    auto& g = *game;
    g.stage = 5;
    g.work.store = components(404., 152.);
    g.waterTrial();
    Order order;
    order.product = JetPod;
    need(g.print(order), "print waterjet");
    if (floats)
        for (int side : {-1, 1}) {
            Order o;
            o.parent = 1;
            o.socket = side < 0 ? Port : Starboard;
            o.along = -.21;
            need(g.print(o), "fit float");
        }
    return game;
}
void wait(Game& g, int ticks, Control c = {}) {
    for (int i = 0; i < ticks; ++i)
        g.step(c);
}
void verifyCraft(const char* legacy) {
    auto game = makeBoat();
    auto& g = *game;
    Control in;
    wait(g, 270);
    g.command(Command::Use);
    need(g.sailing(), "boarding");
    wait(g, 140);
    const auto& pod = *g.helmPod();
    in.move = 1.;
    wait(g, 24, in);
    need(!pod.drive.port && !pod.drive.starboard, "zero-charge interlock");
    auto stock = g.work.store.mass();
    g.command(Command::Battery);
    need(pod.drive.energy > .54 && std::abs(g.work.store.mass() - stock + battery().mass()) < .0001, "battery");
    double initial = g.velocity;
    wait(g, 5, in);
    need(std::abs(g.velocity - initial) < .33 && pod.drive.port < .21, "spool-up");
    wait(g, 690, in);
    need(g.sailing() && g.velocity > 2.1 && g.ripples.active(), "underway");
    need(g.ripples.bursts > 0, "twin discharge spray");
    auto path = fs::path("test-waterjet.sav");
    auto restore = std::make_unique<Game>();
    need(g.save(path) && restore->load(path) && restore->sailing(), "read occupied boat");
    fs::remove(path);
    need(length(restore->body.pos - g.body.pos) < 1.e-5 &&
             restore->helmPod()->drive.energy == pod.drive.energy &&
             restore->helmPod()->drive.port == pod.drive.port &&
             std::abs(restore->helmPod()->drive.turn - pod.drive.turn) < 1.e-8,
         "power and motion state");
    double yaw = pod.yaw;
    in.strafe = 1.;
    wait(g, 157, in);
    need(wrap(pod.yaw - yaw) > .33 && pod.drive.port > pod.drive.starboard, "differential thrust");
    std::cout << "Underway " << g.velocity << " m/s, right turn " << wrap(pod.yaw - yaw) * 180 / pi
              << " deg, energy " << pod.drive.energy << "\n";
    in = {};
    in.jump = true;
    wait(g, 395, in);
    need(g.sailing() && std::abs(g.velocity) < .58, "reverse braking");
    in = {};
    in.move = -1.;
    in.wait = true;
    double t = g.earth;
    wait(g, 43, in);
    need(g.velocity < -.82 && std::abs(g.earth - t - 258. * tick) < 1.e-6, "reverse in accelerated time");
    g.command(Command::Use);
    need(!g.sailing() && !g.work.skipper && g.mode == Mode::Foot, "exit");
    wait(g, 19);
    need(g.swim.wet > .12, "water after dismount");
    if (legacy) {
        need(restore->load(legacy), "version 26 save");
        const auto& w = restore->work;
        need(w.library.size() == 1 && w.pieces.size() == 1 && w.pieces[0].order.product == Custom &&
                 std::abs(w.pieces[0].kg - 7.04366) < .001 && w.pieces[0].order.face == 1,
             "previous CAD index");
        std::cout << "Version 26 CAD product 6 -> " << w.pieces[0].order.product << "  mass " << w.pieces[0].kg
                  << " kg\n";
    }
}
void exitSpace() {
    auto test = makeBoat();
    auto& g = *test;
    double direction = g.body.yaw;
    g.body.yaw = wrap(direction + pi);
    need(g.interact().type != Target::Skiff, "controls behind character");
    g.body.yaw = direction;
    need(g.interact().type == Target::Skiff, "controls in reach");
    g.command(Command::Use);
    auto& p = g.work.pieces.front();
    p.p = {-43., -1.73, 27.};
    g.attach();
    g.rideSkiff();
    g.blocks.push_back({p.p, {5., 0., 5.}});
    g.command(Command::Use);
    need(g.sailing(), "no space to dismount");
    g.blocks.back().half = {5., 0., .92};
    g.command(Command::Use);
    need(!g.sailing() && !inside(g.blocks.back(), g.body.pos, .42) &&
             g.clearSurface(g.body.pos, p.p, Mode::Foot),
         "safe side");
}
void hydrostatics(fs::path dir) {
    auto boat = makeBoat(), wide = makeBoat(true);
    auto bare = flotation(boat->work.pieces), sponsons = flotation(wide->work.pieces);
    std::cout << "Loaded waterlines " << bare.draft << " m vs " << sponsons.draft << " m  GM " << bare.gm
              << " / " << sponsons.gm << " m\n";
    need(bare.hull() && bare.floats() && !bare.risky() && !bare.obstructed, "can launch");
    double expected = .56 * bare.mass / (356. * 1.025);
    need(std::abs(bare.draft - expected) < 1.e-8 && std::abs(bare.offset) < 1.e-7, "still-water column load");
    need(sponsons.draft < bare.draft && sponsons.gm > bare.gm, "stability gain");
    Order o;
    o.product = Collector;
    o.parent = 1;
    o.socket = Roof;
    need(boat->print(o) && flotation(boat->work.pieces).obstructed, "blocked seat");
    boat->boardSkiff(1);
    need(!boat->sailing(), "no overlapping driver");
    o.socket = Tail;
    need(boat->relocate(2, o) && !flotation(boat->work.pieces).obstructed, "aft collector clears seat");
    boat->boardSkiff(1);
    need(boat->sailing(), "clear station");
    auto test = makeBoat();
    Importer tools;
    auto bracket = tools.read(dir / "designs" / "Saddle.obj", dir.parent_path());
    need(bracket.error.empty() && test->work.addDesign(bracket.design) == Custom, "import saddle");
    o.product = Custom;
    o.socket = Starboard;
    o.scale = 1.3;
    o.feed = Feed::Steel;
    need(test->print(o), "mount bracket");
    auto small = flotation(test->work.pieces);
    need(small.offset > .01 && !small.risky(), "small outboard tool");
    need(test->dismantle(2), "replace tool");
    o.scale = 2.1;
    need(test->print(o), "mount enlarged tool");
    auto starboard = flotation(test->work.pieces);
    std::cout << "Imported steel " << test->work.pieces[1].kg << " kg, lateral load " << starboard.offset
              << " m, GM " << starboard.gm << " m\n";
    need(starboard.floats() && starboard.offset > .021 && starboard.risky(), "one-sided load");
    o.socket = Port;
    need(test->relocate(3, o), "mirror CAD");
    auto port = flotation(test->work.pieces);
    need(std::abs(starboard.offset + port.offset) < 1.e-6 && std::abs(starboard.gm - port.gm) < 1.e-6,
         "mirror moments");
}
void overload() {
    auto game = makeBoat();
    auto& g = *game;
    Order o;
    o.product = JetPod;
    o.socket = Port;
    o.parent = 1;
    auto stock = g.work.store.mass();
    need(!g.print(o) && g.work.store.mass() == stock, "two helms");
    o.product = Girder;
    o.feed = Feed::Steel;
    o.socket = Roof;
    o.scale = 1.5;
    need(g.print(o), "steel");
    auto& pod = g.work.pieces[0];
    std::cout << "Overload " << pod.mass() << " kg, " << pod.volume << " L";
    need(pod.mass() > pod.volume * 1.025, "negative reserve");
    need(!flotation(g.work.pieces).floats(), "sink prediction");
    // The slipway is just over a metre deep. Move to the same open
    // channel used by the two cruise tests before measuring sinking.
    pod.p = {-43., -1.73, 27.};
    g.attach();
    std::cout << " depth " << g.waterAt(pod.p) - g.floorAt(pod.p);
    wait(g, 480);
    std::cout << " freeboard " << pod.p.y - g.waterAt(pod.p) << " m\n";
    need(pod.p.y < g.waterAt(pod.p) - .75, "overload sinks");
    auto pv = makeBoat();
    o = {};
    o.product = Collector;
    o.parent = 1;
    o.socket = Tail;
    need(pv->print(o), "solar collector");
    wait(*pv, 600);
    std::cout << "Solar energy " << pv->work.pieces[0].drive.energy * PumpDrive::joules << " J\n";
    need(pv->work.pieces[0].drive.energy > 0., "sunlight to electric pump");
}
struct Summary {
    double speed = 0., bank = 0., wet = 0., maxRoll = 0., maxPitch = 0., peak = 0., travel = 0., energy = 0.;
    int finished = 0, thrown = 0, straight = 0, rollover = 0;
};
Summary trial(bool floats, int count) {
    Summary runs;
    for (int j = 0; j < count; ++j) {
        auto game = makeBoat(floats);
        auto& g = *game;
        auto& p = g.work.pieces[0];
        g.earth = g.proper = 3.8617 * j;
        g.command(Command::Use);
        need(g.sailing(), "mount");
        g.command(Command::Battery);
        // Both hulls see the same inbound waves. Move away from ferry traffic.
        p.p = {-43., -1.73, 27.};
        g.attach();
        g.rideSkiff();
        wait(g, 215);
        double start = p.p.x;
        Control in;
        in.move = 1.;
        double speed = 0., squares = 0., wet = 0.;
        for (int k = 0; k < 840; ++k) {
            if (k == 660)
                in.strafe = (j % 2 ? 1. : -1.);
            g.step(in);
            if (!g.sailing()) {
                ++runs.thrown;
                if (k < 660)
                    ++runs.rollover;
                if (runs.thrown < 4)
                    std::cout << "case " << j << " tick " << k << " roll " << p.bank << " pitch " << p.pitch
                              << "\n";
                break;
            }
            runs.maxRoll = std::max(runs.maxRoll, std::abs(p.bank));
            runs.maxPitch = std::max(runs.maxPitch, std::abs(p.pitch));
            runs.peak = std::max(runs.peak, g.velocity);
            if (k >= 300 && k < 660) {
                speed += g.velocity;
                squares += p.bank * p.bank;
                wet += p.wet;
            }
            if (k == 659) {
                ++runs.straight;
                runs.speed += speed / 360.;
                runs.bank += squares / 360.;
                runs.wet += wet / 360.;
                runs.travel += start - p.p.x;
                runs.energy += .55 - p.drive.energy;
            }
        }
        if (g.sailing())
            ++runs.finished;
    }
    double n = std::max(1, runs.straight);
    std::cout << (floats ? "Twin floats" : "Bare sled") << " trials " << count << ", straight " << runs.straight
              << ", finish " << runs.finished << "  cruise " << runs.speed / n << " m/s peak " << runs.peak
              << "  roll RMS " << sqrt(runs.bank / n) * 180 / pi << " deg peak " << runs.maxRoll * 180 / pi
              << "  pitch " << runs.maxPitch * 180 / pi << " wet " << runs.wet / n << " dx " << runs.travel / n
              << " kWh " << runs.energy / n * 1.26 << "\n";
    return runs;
}
int main(int argc, char** argv) {
    need(argc > 1, "asset directory");
    loadLunarStates(argv[1]);
    std::cout << std::unitbuf;
    int count = argc >= 3 ? std::max(1, atoi(argv[2])) : 8;
    auto bare = trial(false, count), floating = trial(true, count);
    need(bare.finished == count && floating.finished == count, "roll stability");
    need(bare.speed > floating.speed * 1.07 && floating.speed > count * 3., "drag and powered cruise");
    need(floating.bank < bare.bank * .72, "wider flotation reduces bank");
    verifyCraft(argc >= 4 ? argv[3] : nullptr);
    exitSpace();
    hydrostatics(argv[1]);
    overload();
}
