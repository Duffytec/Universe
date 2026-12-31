#include "World.h"
#include <iostream>
#include <chrono>
#include <cstdlib>
using namespace tide;
void check(bool pass, const char* message) {
    if (!pass) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}
bool fly(Game& g, bool trace) {
    g.command(Command::Pilot);
    Control c;
    c.wait = true;
    double next = 0.;
    bool rise = g.luna.leg == Lander::Rise;
    for (int k = 0; k < 22000 && g.landingMoon(); k++) {
        g.step(c);
        auto& l = g.luna;
        if (g.phase == Phase::Space)
            break;
        auto& a = l.radar;
        if (trace && l.time > next) {
            std::cout << l.time << "s " << k << " leg " << l.leg << " height " << a.height << " r "
                      << a.clearance << " vy " << a.speed.y << " lateral " << a.lateral << " down " << l.pitch
                      << " bank " << l.bank << " throttle " << l.nozzle << " fuel " << g.flight.propellant
                      << "\n";
            next = l.time + (rise                   ? 5.
                             : a.clearance > 35000. ? 120.
                             : a.clearance > 5000.  ? 15.
                             : a.clearance > 100.   ? 3.
                                                    : 1.);
        }
        if (l.crash)
            break;
    }
    if (rise && g.phase == Phase::Space) {
        auto a = elements(g.orbitState(), lunarMu);
        if (trace)
            std::cout << "orbit " << a.low - 1737.4 << " " << a.high - 1737.4 << " fuel " << g.flight.propellant
                      << " budget " << g.flight.budget(g.boost) << "\n";
        return g.flight.lunar && a.low > 1780. && a.high < 1820.;
    }
    if (!rise && g.luna.landed) {
        if (trace)
            std::cout << "touch " << g.luna.lastImpact << " " << g.luna.lastDrift << " slope "
                      << g.luna.radar.grade * 180 / pi << " sun " << g.localLight().y << " day "
                      << g.location().lon * 180 / pi << " " << g.location().lat * 180 / pi << " budget "
                      << g.flight.budget(g.boost) << "\n";
        return true;
    }
    auto& a = g.luna.radar;
    std::cout << "FAILED leg " << g.luna.leg << " rise " << rise << " crash " << g.luna.crash << " height "
              << a.height << " AGL " << a.clearance << " vy " << a.speed.y << " lateral " << a.lateral
              << " angle " << a.grade * 180 / pi << " fuel " << g.flight.propellant << " budget "
              << g.flight.budget(g.boost) << " latitude " << g.location().lat * 180 / pi << "\n";
    return false;
}

void roundTrip(int n) {
    Game g;
    g.stage = 5;
    g.earth = g.proper = n * 16327.1;
    g.boost = true;
    g.flight.kit.pick = {1, 1, 2, 0, 0};
    g.flight.propellant = g.flight.kit.capacity();
    if (n % 2) {
        g.startLaunch(true);
        g.fireStage();
        g.launch.warp = 3;
        for (int k = 0; k < 50000 && g.powered(); k++)
            g.step({});
    } else {
        g.board();
        g.phase = Phase::Space;
        g.ship = {landing, 0., .1};
        g.setParking();
    }
    check(g.phase == Phase::Space, "launch");
    MoonPass prediction;
    auto f = g.flight;
    check(targetMoon(g, f, true, 180., prediction), "TLI targeting");
    g.flight.plan = f.plan;
    check(g.armPlan(true), "TLI");
    for (int k = 0; k < 50000 && !g.flight.lunar; k++)
        g.step({});
    check(g.flight.lunar, "SOI");
    check(brakeMoon(g, g.flight, true) && g.armPlan(true), "LOI");
    for (int k = 0; k < 50000 && g.flight.plan.armed; k++)
        g.step({});
    std::cout << "LOI available " << g.flight.budget(g.boost) << " m/s ";
    check(g.descendRock() && fly(g, false), "descent");
    std::cout << "surface available " << g.flight.budget(g.boost) << " m/s ";
    g.command(Command::Collect);
    g.command(Command::Use);
    check(fly(g, false), "ascent");
    std::cout << "LLO available " << g.flight.budget(g.boost) << " m/s ";
    MoonPass exit;
    auto path = g.flight;
    check(departMoon(g, path, true, 62., exit), "TEI targeting");
    g.flight.plan = path.plan;
    check(g.armPlan(true), "TEI");
    for (int k = 0; k < 95000 && g.phase == Phase::Space; k++)
        g.step({});
    check(g.entering(), "atmosphere");
    g.descent.warp = 3;
    for (int k = 0; k < 25000 && g.entering(); k++)
        g.step({});
    std::cout << "TEI " << exit.cost << " m/s residual " << g.flight.propellant << " kg. Peak "
              << g.descent.peakLoad << " g\n";
    check(g.phase == Phase::Ground && g.outpost() && g.flight.propellant > 0., "home");
}

void checkSave(Game& g) {
    auto file =
        std::filesystem::temp_directory_path() /
        ("tide-lander-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".sav");
    Game other;
    check(g.save(file) && other.load(file), "lander save");
    std::filesystem::remove(file);
    check(other.luna.landed == g.luna.landed && other.phase == g.phase && other.mode == g.mode &&
              other.luna.leg == g.luna.leg && other.luna.program == g.luna.program,
          "landing flags");
    check(length(other.luna.p.v - g.luna.p.v) < 1.e-10 && length(other.luna.p.r - g.luna.p.r) < 1.e-10 &&
              other.flight.propellant == g.flight.propellant &&
              length(other.luna.target - g.luna.target) < 1.e-10,
          "load flight");
    g = std::move(other);
}
void hand() {
    Game g;
    g.moonTrial();
    auto launch = g.luna.p;
    check(g.exitLander(), "abort to orbit");
    check(g.descendRock() && length(launch.r - g.luna.p.r) < .000001 && length(launch.v - g.luna.p.v) < 1.e-9,
          "resume descent without state jump");
    checkSave(g);
    Control control;
    control.move = control.tilt = 1.;
    control.strafe = .46;
    control.turn = .6;
    for (int i = 0; i < 85; i++)
        g.step(control);
    double steering = g.luna.heading;
    check(steering > 0 && g.luna.pitch > .195 && g.luna.bank > .04 && g.flight.propellant < 13699.,
          "manual tilt throttle bank yaw");
    auto& l = g.luna;
    auto n = moonNormal({.09, -.07});
    double top = moonHeight(n);
    auto s = moonFrame(g.earth).global(n);
    auto drop = [&](double h, double down) {
        V r = s * ((seleneM + top + h) * .001);
        l.start({r, lunarSpin(g.earth).Cross(r) - s * (down * .001)}, g.earth, g.flight.propellant);
        g.syncLander();
    };
    drop(5., 14.);
    for (int i = 0; i < 120 && !l.crash; i++)
        g.step({});
    check(l.crash, "hard impact");
    checkSave(g);
    g.command(Command::Recall);
    check(!l.crash && std::abs(l.radar.clearance - 5.) < .01, "respawn");
    s = moonFrame(g.earth).global(n);
    drop(3., 1.2);
    Control hover;
    hover.jump = true;
    g.step(hover);
    for (int i = 0; i < 60; i++)
        g.step({});
    check(l.radar.speed.y < -1.15 && l.radar.speed.y > -1.37, "gravity trim preserves downward velocity");
    for (int i = 0; i < 480 && g.landingMoon(); i++)
        g.step({});
    check(g.luna.landed && l.lastImpact > 1.14 && l.lastImpact < 1.4, "manual touchdown");
    checkSave(g);
    Control jump;
    jump.jump = true;
    g.step(jump);
    double peak = 0.;
    for (int i = 0; i < 370; i++) {
        g.step({});
        peak = std::max(peak, g.body.pos.y - g.floorAt(g.body.pos));
    }
    check(peak > 1.2 && peak < 1.46, "moon gravity");
    g.command(Command::Car);
    check(g.mode == Mode::Car, "drive");
    control = {};
    control.move = 1.;
    V initial = g.car.pos;
    for (int i = 0; i < 250; i++)
        g.step(control);
    check(flat(initial, g.car.pos) > .6 && g.velocity < 3.8, "low grip travel");
    checkSave(g);
    control.move = 0.;
    control.jump = true;
    for (int i = 0; i < 580; i++)
        g.step(control);
    g.command(Command::Car);
    check(g.mode == Mode::Foot, "stop");
    g.car.pos.x = 850.;
    g.command(Command::Recall);
    check(flat(g.car.pos, {}) < 7. && flat(g.body.pos, g.car.pos) < 5.4, "Stranded buggy recovery");
    g.command(Command::Collect);
    double mass = g.flight.cargo;
    g.command(Command::Collect);
    check(std::abs(g.flight.cargo - 3.2) < 1.e-8 && g.flight.cargo == mass, "finite lunar sampling");
    g.command(Command::Use);
    checkSave(g);
    check(g.luna.seated && g.flight.cargo == mass, "manual launch prepared with sample");
    g.command(Command::Recall);
    check(g.luna.landed && g.flight.cargo == mass, "voluntary disembarkation");
    g.command(Command::Use);
    check(g.luna.seated && g.flight.cargo == mass, "reboard with sample");
    control = {};
    control.move = 1.;
    for (int i = 0; i < 220; i++)
        g.step(control);
    check(g.luna.radar.clearance > 1. && g.luna.radar.speed.y > 2. && !l.seated && l.program == Lander::Hand,
          "unassisted liftoff");
    checkSave(g);
}
int main(int argc, char** argv) {
    check(argc > 1, "assets");
    loadLunarStates(argv[1]);
    loadRelief(argv[1]);
    hand();
    // Tangent-frame motion must not move the Moon-fixed stone grid.
    for (int ix = -10; ix <= 10; ++ix)
        for (int iz = -10; iz <= 10; ++iz) {
            auto n = moonNormal({ix * pi * .099, iz * pi * .05});
            MoonPatch map(n);
            V local(63., 0., -58.);
            check(length(map.point(map.cell(local)) - local) < 1.e-8, "Moon-fixed grid projection");
        }
    for (int i = 0; i < 2; i++)
        roundTrip(i);
    Game g;
    g.moonTrial();
    check(fly(g, false), "soft landing");
    g.command(Command::Collect);
    check(g.flight.cargo > 3.19, "sample mass");
    g.command(Command::Use);
    check(g.landingMoon() && g.luna.seated, "boarding");
    check(fly(g, false), "ascent");

    int cases = argc > 2 ? std::atoi(argv[2]) : 32;
    int soft = 0, orbital = 0;
    double maxImpact = 0., left = 1e5, maxGrade = 0.;
    Random rng{4130283};
    for (int i = 0; i < cases; i++) {
        Game q;
        q.earth = q.proper = rng.next() * 3.e8;
        double h = (i % 5) == 0 ? 2780.0 : rng.range(75., 300.);
        q.moonTrial(h);
        q.flight.kit.pick = {i % 3, (i / 3) % 3, 2, 0, 0};
        double r = 1737.4 + h;
        V n = forward(rng.range(-pi, pi), rng.range(-1.52, 1.52));
        V d = unit(n.Cross(forward(rng.range(-pi, pi), rng.range(-1.52, 1.52))));
        q.luna.start({n * r, d * (h > 1000 ? .00001 : sqrt(lunarMu / r))}, q.earth, q.flight.propellant);
        if (!fly(q, false)) {
            std::cout << " case " << i << " h " << h << "\n";
            continue;
        }
        soft++;
        maxImpact = std::max(maxImpact, q.luna.lastImpact);
        maxGrade = std::max(maxGrade, q.luna.radar.grade);
        q.command(Command::Use);
        if (!fly(q, false)) {
            std::cout << " case " << i << " h " << h << "\n";
            continue;
        }
        left = std::min(left, q.flight.budget(q.boost));
        orbital++;
    }
    std::cout << "soft " << soft << " orbit " << orbital << " cases " << cases << " maxImpact " << maxImpact
              << " maxGrade " << maxGrade * 180. / pi << " left " << left << "\n";
    check(soft == cases && orbital == cases, "coverage");
    return 0;
}
