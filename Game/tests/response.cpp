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
void mobile() {
    Game g;
    startExercise(g, Exercise::AvenueDay);
    g.setFreeDrive(true);
    auto origin = g.body.pos;
    Control gas;
    gas.move = 1.;
    gas.direct = true;
    for (int j = 0; j < 480; ++j)
        g.step(gas);
    check(g.velocity > 4.8 && flat(g.car.pos, origin) > 21. && flat(g.body.pos, g.car.pos) < .01,
          "travel with the vehicle");
    for (int j = 0; j < Game::coachCount; ++j) {
        auto before = g.car;
        auto type = g.coach;
        auto forward = g.velocity, side = g.motion.lateral;
        g.changeCoach(1);
        check(g.coach == (type + 1) % Game::coachCount && before.pos == g.car.pos && before.yaw == g.car.yaw &&
                  g.velocity == forward && g.motion.lateral == side,
              "rolling shell exchange");
        g.step(gas);
    }
    auto arrival = g.car.pos;
    g.command(Command::Drone);
    check(g.mode == Mode::Drone && flat(g.body.pos, arrival) < 8. && !g.traffic.fleet.aboard &&
              length(g.drone.pos - arrival) < 9.,
          "local launch");
    g.command(Command::Drone);
    g.command(Command::Car);
    check(g.traffic.fleet.aboard, "reboard");
    g.command(Command::Car);
    check(g.mode == Mode::Foot && flat(g.body.pos, arrival) < 8., "exit at destination");
    // On an older remote-drive save the operator can still be a world away.
    g = Game{};
    g.setFreeDrive(true);
    g.command(Command::Car);
    g.body.pos.x += 67891.;
    g.traffic.fleet.aboard = false;
    g.command(Command::Drone);
    check(flat(g.drone.pos, g.car.pos) < 8., "resume old drive");
    g = Game{};
    auto van = g.traffic.vehicle(3);
    check(g.takeWheel({van}), "board traffic");
    g.setFreeDrive(true);
    g.panels[g.coach].dent[2] = 70;
    auto old = g.coach;
    for (int j = 0; j < Game::coachCount; ++j) {
        g.changeCoach(1);
        check(g.coach == (old + j + 1) % Game::coachCount && g.roadSkin().key == van.skin.key &&
                  g.panels[g.coach].dent[2] == 70 && !g.traffic.available(3),
              "stable driving identity");
    }
    g.repairCoach();
    check(!g.panels[g.coach].peak(), "rolling repair");
    auto path = std::filesystem::temp_directory_path() / "universe-flex-seat.tmp";
    g.changeCoach(1);
    Game read;
    check(g.save(path, true) && read.load(path) && read.roadSkin().key == van.skin.key &&
              read.coach == g.coach && read.traffic.fleet.aboard,
          "new shell resume");
    std::filesystem::remove(path);
    // Test every directed pair during level flight and a turn. Do not
    // rescale linear velocity or copy rotor speeds between different frames.
    double delta = 0., rotor = 0.;
    int switches = 0;
    for (int from = 0; from < Quad::Count; ++from)
        for (int dir : {-1, 1})
            for (int bank : {0, 1}) {
                Game a;
                a.setFreeDrive(true);
                a.command(Command::Drone);
                a.drone.pos = {14., 97., 1.};
                auto& q = a.quad;
                q.type = Quad::Platform(from);
                q.start(a.drone);
                Control input;
                input.direct = true;
                input.move = .61;
                for (int j = 0; j < 360; ++j) {
                    input.strafe = (bank && j > 281) ? .53 : 0.;
                    input.turn = (bank && j > 311) ? .17 : 0.;
                    a.step(input);
                }
                auto previous = q;
                auto at = a.drone;
                a.changeQuad(dir);
                check(int(q.type) == (from + Quad::Count + dir) % Quad::Count && at.pos == a.drone.pos &&
                          at.yaw == a.drone.yaw && q.velocity == previous.velocity && q.q.v == previous.q.v &&
                          q.q.w == previous.q.w && q.omega == previous.omega,
                      "midair continuity");
                for (int j = 0; j < 4; ++j) {
                    double pred = previous.spec().thrust(previous.speed[j]) / previous.spec().weight;
                    double actual = q.spec().thrust(q.speed[j]) / q.spec().weight;
                    rotor = std::max(rotor, std::abs(actual - std::min(pred, q.spec().peak / q.spec().weight)));
                }
                for (int j = 0; j < 480; ++j) {
                    a.step(j < 24 ? input : Control{});
                    delta = std::max(delta, std::abs(at.pos.y - a.drone.pos.y));
                    check(q.top().y > .53 && length(q.omega) < 8. && q.impact == 0., "stable after transfer");
                }
                check(length(q.velocity) < 1.2 && a.save(path, true) && read.load(path) &&
                          read.quad.type == q.type,
                      "resume in flight");
                ++switches;
            }
    std::filesystem::remove(path);
    std::cout << "Rolling variants and local exit, " << switches
              << " midflight changes, largest rotor weight-ratio error " << rotor << ", height drift " << delta
              << " m\n";
    check(rotor < 1.e-7 && delta < 2., "airframe mismatch");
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
struct Slide {
    double side = 0., peak = 0., gain = 0., rack = 0., exit = 0.;
};
Slide slide(bool assist, bool rear, bool catchSlide, int direction = 1) {
    Game g;
    g.stage = 1;
    g.command(Command::Car);
    g.freeDrive = true;
    auto start = g.car;
    g.motion.assist = assist;
    g.velocity = 21.;
    Slide result;
    double speed = g.velocity;
    for (int i = 0; i < 540; i++) {
        g.car.pos = start.pos;
        Control c;
        c.direct = true;
        c.strafe = direction * (i < 50 ? .94 : (i < 86 && catchSlide ? -1. : 0.));
        c.handbrake = rear && i >= 14 && i < 50;
        g.driveGround(g.car, c, 0., 1., tick);
        if (i == 43) {
            result.rack = std::abs(g.wheelAngle);
            if (rear)
                check(g.motion.tyres[2].surface == 0. && g.motion.tyres[3].surface == 0. &&
                          g.motion.tyres[0].surface > 12. && g.motion.tyres[1].surface > 12.,
                      "independent rear axle");
        }
        double now = std::hypot(g.velocity, g.motion.lateral);
        result.side = std::max(result.side, std::abs(g.motion.lateral));
        result.peak = std::max(result.peak, std::abs(g.turnRate));
        result.gain += std::max(0., now - speed);
        speed = now;
    }
    result.exit = g.velocity;
    std::cout << "75.6 km/h, assist " << assist << " rear " << rear << " opposite lock " << catchSlide
              << " side " << result.side << " yaw " << result.peak << " rack " << result.rack << " exit "
              << result.exit << " gain " << result.gain << "\n";
    check(result.gain < .015 && std::abs(g.motion.lateral) < .1 && std::abs(g.turnRate) < .08,
          "energy on flat, free rolling or recovery");
    return result;
}
void skid() {
    auto normal = slide(true, false, false), raw = slide(false, false, false), loose = slide(true, true, false);
    auto recover = slide(true, true, true), left = slide(true, true, true, -1);
    check(raw.rack > normal.rack * 1.7 && raw.peak > normal.peak * 1.3, "steering stop still active");
    check(loose.side > normal.side * 4. && recover.exit > 11.5 && loose.exit < recover.exit * .5,
          "handbrake and catch");
    check(std::abs(left.side - recover.side) < .46 && std::abs(left.exit - recover.exit) < .75,
          "asymmetric slide");
    Game g;
    startExercise(g, Exercise::AvenueDay);
    g.velocity = 21.;
    for (int i = 0; i < 145; ++i) {
        Control c;
        c.direct = true;
        c.strafe = i < 42 ? .94 : i < 80 ? -1. : 0.;
        c.handbrake = i >= 14 && i < 42;
        g.step(c);
        if (i == 13)
            check(!g.snowField.rubber, "unloaded rolling marks");
    }
    auto& f = g.snowField;
    std::cout << "Street rubber " << f.marks << " stamps on " << f.resident() << " pages\n";
    check(f.rubber && f.resident() > 3 && f.cut(g.car.pos) == 0., "paved marks should not deform ground");
    g.motion = {};
    g.car.pos += V(135., 0., 0.);
    g.snowStep(g.body.pos, g.car.pos, tick);
    check(f.pages.empty(), "distant tyre stamps");
}
} // namespace
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    loadLunarStates(argc > 1 ? argv[1] : "Game/data");
    mobile();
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
    skid();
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
