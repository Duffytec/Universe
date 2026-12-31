#include "World.h"
#include "Practice.h"
#include "Landscape.h"
#include "Wharf.h"
#include "RoadPilot.h"
#include <iostream>
#include <cstdlib>
using namespace tide;
namespace {
void check(bool condition, const char* error) {
    if (!condition) {
        std::cerr << error << '\n';
        std::exit(1);
    }
}
struct Result {
    double launch = 0., time = 0., jerk = 0., release = 0., steer = 0., top = 0., brake = 0.;
};
Result measure(bool direct, int type = 0) {
    Game g;
    g.stage = 1;
    g.command(Command::Car);
    g.coach = type;
    g.freeDrive = true;
    const auto start = g.car;
    Control c;
    c.direct = direct;
    c.move = 1.;
    Result m;
    // Identical flat patch, same tyre, power and suspension update. The
    // rollers keep the vehicle on the patch. Road tests run separately.
    for (int i = 0; i < 120 * 54; ++i) {
        g.car = start;
        g.driveGround(g.car, c, 0., 1., tick);
        if (i == 23)
            m.launch = g.velocity;
        if (i == 119)
            m.release = g.velocity;
        if (!m.time && g.velocity * 3.6 >= 100.)
            m.time = (i + 1) * tick;
        m.jerk = std::max(m.jerk, std::abs(g.motion.jerk));
        check(std::isfinite(g.velocity) && g.velocity >= 0. && g.velocity < 130., "unstable on dry pavement");
    }
    m.top = g.velocity;
    check(m.time && m.top > 42.5 && m.jerk < 43., "unexpected limiter or power step");
    auto path = std::filesystem::temp_directory_path() / "universe-bench-response.tmp";
    Game next;
    check(g.save(path) && next.load(path) && next.velocity == g.velocity && next.freeDrive,
          "high speed restore");
    std::filesystem::remove(path);
    for (int i = 0; i < 42; ++i) {
        c.move = 0.;
        c.jump = true;
        g.car = start;
        g.driveGround(g.car, c, 0., 1., tick);
        if (!m.brake && g.motion.drive < -.01)
            m.brake = (i + 1) * tick;
    }
    c = {};
    c.direct = direct;
    c.strafe = 1.;
    g.velocity = 0.;
    g.motion = {};
    for (int i = 0; i < 18; ++i) {
        g.car = start;
        g.driveGround(g.car, c, 0., 1., tick);
    }
    m.steer = g.wheelAngle;
    std::cout << "Model " << type << (direct ? " direct " : " comfort ") << "0.2s " << m.launch << " m/s 1s "
              << m.release << " m/s, 0-100 " << m.time << " s, 54s " << m.top * 3.6 << " km/h, jerk " << m.jerk
              << " steering 150ms " << m.steer << " rad, brake " << m.brake << "s\n";
    return m;
}
double quad(bool direct) {
    Game g;
    g.freeDrive = true;
    g.command(Command::Drone);
    check(g.mode == Mode::Drone, "free launch");
    g.drone.pos = {0., 50., 19.};
    g.quad.start(g.drone);
    Control c;
    c.direct = direct;
    c.move = 1.;
    for (int i = 0; i < 360; ++i)
        g.step(c);
    check(std::abs(g.drone.pos.y - 50.) < 3. && g.droneCharge >= 99.99 && g.charge >= 99.99, "hold / supply");
    auto v = length(g.quad.velocity);
    std::cout << "quad 3 s " << v << " m/s\n";
    return v;
}
} // namespace
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    loadLunarStates(argc > 1 ? argv[1] : "Game/data");
    for (bool snow : {false, true})
        for (auto kind : {Command::Drone, Command::Car}) {
            Game g;
            if (snow)
                g.enterPeaks();
            g.setFreeDrive(true);
            g.command(kind);
            check(g.mode != Mode::Foot, "free seat before unlock");
            auto file = std::filesystem::temp_directory_path() / "universe-early-gear.tmp";
            check(g.save(file, true), "early free travel checkpoint");
            g.setFreeDrive(false);
            check(g.mode == Mode::Foot, "return borrowed vehicle at station");
            check(g.save(file, true), "resume normal play");
            Game broken = g;
            broken.stage = 20;
            check(!broken.save(file, true) && broken.load(file) && broken.stage == 0 && !broken.freeDrive,
                  "invalid save replaced good checkpoint");
            std::filesystem::remove(file);
        }
    for (int side : {-1, 1}) {
        Indicators lamp;
        lamp.toggle(side);
        check(lamp.side() == side && lamp.lit(), "manual indicator");
        lamp.advance(0., 0., 0, .38);
        check(!lamp.lit() && lamp.side() == side, "indicator at red light");
        lamp.advance(.32 * side, 5., 0, .38);
        check(lamp.lit() && lamp.side() == side, "turn");
        lamp.advance(.01 * side, 4., 0, tick);
        check(!lamp.side(), "turn reset");
        lamp.toggle(2);
        lamp.advance(.23 * side, 4., side, .09);
        lamp.advance(.0, 4., side, .09);
        check(lamp.side() == 2, "hazard override");
        lamp.toggle(2);
        check(lamp.side() == side, "route resumed");
        lamp.advance(.0, 3., 0, tick);
        check(!lamp.side(), "manual takeover cleared planned turn");
    }
    auto comfort = measure(false), drive = measure(true);
    check(drive.launch > comfort.launch * 1.6 && drive.steer > comfort.steer * 1.78 &&
              drive.time < comfort.time * .76,
          "insufficient direct input gain");
    for (int i = 1; i < Game::coachCount; ++i)
        measure(true, i);
    double a = quad(false), b = quad(true);
    check(b > a * 1.14, "unresponsive flight control");
    return 0;
}
