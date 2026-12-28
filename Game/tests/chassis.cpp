#include "World.h"
#include <iostream>
#include <stdexcept>
using namespace tide;
static void test(bool ok, const char* signal) {
    if (!ok) {
        std::cerr << signal << "\n";
        std::exit(1);
    }
}
int main() {
    {
        Game car;
        car.stage = 5;
        car.command(Command::Car);
        Control action;
        action.brake = .8;
        car.step(action);
        test(car.brakeLights(), "held at rest");
        action.brake = 0.;
        action.move = -1.;
        for (int k = 0; k < 160; k++)
            car.step(action);
        test(car.velocity < -.5 && car.longG < -.1 && !car.brakeLights(), "reverse is not braking");
        action.move = 1.;
        car.step(action);
        test(car.velocity < -.4 && car.brakeLights(), "braking in reverse");
    }
    Game g;
    g.stage = 5;
    g.command(Command::Car);
    double heading = g.car.yaw;
    V start = g.car.pos;
    g.look(.5, .1);
    test(fabs(g.observer().yaw - heading) > .4 && g.car.yaw == heading, "view only");
    Control c;
    c.strafe = 1.;
    for (int i = 0; i < 300; i++)
        g.step(c);
    test(fabs(g.car.yaw - heading) < 1.e-9 && g.wheelAngle > .52 && flat(g.car.pos, start) < .001,
         "stationary steering");
    c.strafe = 0.;
    for (int i = 0; i < 170; i++)
        g.step(c);
    c.move = 1.;
    c.sprint = true;
    double peakJ = 0., peakA = 0., bank = 0.;
    for (int i = 0; i < 420; i++) {
        double speed = g.velocity;
        g.step(c);
        peakJ = std::max(peakJ, std::abs(g.motion.jerk));
        peakA = std::max(peakA, g.motion.accel);
        test(fabs((g.velocity - speed) / tick - g.motion.accel) < 1e-6, "measured acceleration");
        if (i == 6)
            test(g.velocity < .04 && g.velocity > 0., "instant start");
        if (i == 150)
            test(g.motion.pitch > .02, "suspension response");
    }
    std::cout << "Peak acceleration " << peakA << " m/s2, pedal jerk " << peakJ << " m/s3\n";
    test(peakJ < 13.6 && peakJ >= 13. && peakA > 6.9 && peakA < 7.6, "power ramp");
    std::cout << "3.5s from rest: " << g.velocity << "m/s at " << flat(g.car.pos, start) << "m" << std::endl;
    test(g.velocity > 18. && g.velocity <= 28.1, "traction");
    c.strafe = 1.;
    for (int i = 0; i < 58; i++) {
        g.step(c);
        bank = std::max(bank, std::abs(g.motion.roll));
        test(fabs(g.turnRate * g.velocity) < 9.7 && fabs(g.lateralG) <= 1., "cornering limit");
    }
    test(bank > .01 && fabs(g.motion.lateral) > .01, "lateral slip and roll");
    test(g.car.yaw > 0., "forward steer");
    auto path = std::filesystem::path("chassis.tmp");
    Game other;
    test(g.save(path) && other.load(path) && other.wheelSpin == g.wheelSpin &&
             other.wheelAngle == g.wheelAngle && other.motion.lateral == g.motion.lateral &&
             other.motion.pitchRate == g.motion.pitchRate,
         "chassis save");
    test(other.motion.initialized && other.motion.tyres[1].surface == g.motion.tyres[1].surface &&
             other.motion.tyres[1].spin == g.motion.tyres[1].spin,
         "Wheel save");
    Game predicted = g;
    for (int i = 0; i < 24; ++i) {
        other.step(c);
        predicted.step(c);
        test(std::abs(other.velocity - predicted.velocity) < 1.e-9, "Wheel phase preserved");
    }
    std::filesystem::remove(path);
    c = {};
    c.jump = true;
    for (int i = 0; i < 550; i++)
        g.step(c);
    test(fabs(g.velocity) < .001, "brake");
    g.car.pos = start;
    g.car.yaw = 0.;
    c = {};
    c.move = -1.;
    c.strafe = .4;
    for (int i = 0; i < 90; i++)
        g.step(c);
    test(g.velocity < 0. && g.car.yaw < 0., "reverse");
    g.velocity = 0.;
    g.turnRate = 0.;
    g.motion = {};
    g.car.pos = {14., 8., -12.};
    for (int i = 0; i < 60; i++)
        g.step(c);
    test(fabs(g.velocity) < .0001, "airborne car cannot accelerate on tyres");
    Game coast;
    coast.stage = 1;
    coast.command(Command::Car);
    c = {};
    c.move = 1.;
    for (int i = 0; i < 420; ++i)
        coast.step(c);
    double u = coast.velocity;
    test(u > 12. && u < 15., "partial throttle");
    for (int i = 0; i < 245; ++i)
        coast.step({});
    std::cout << "Drive, then 2.04 s coast: " << u << " to " << coast.velocity << " m/s\n";
    test(coast.velocity < u && coast.velocity > u - 2., "regeneration is gradual");
    V p = coast.car.pos;
    coast.command(Command::Car);
    for (int i = 0; i < 540; i++)
        coast.step({});
    test(flat(p, coast.car.pos) > 4. && length(coast.streetSpeed) < .03, "remote park must brake to rest");
    Game snow;
    snow.stage = 5;
    snow.enterPeaks();
    snow.command(Command::Car);
    Game raw = snow;
    raw.motion.assist = false;
    c.move = 1.;
    c.sprint = true;
    double maxSlip = 0., maxRaw = 0., events = 0.;
    for (int j = 0; j < 260; ++j) {
        snow.step(c);
        raw.step(c);
        if (j < 200) {
            maxSlip = std::max(maxSlip, snow.motion.sliding);
            maxRaw = std::max(maxRaw, raw.motion.sliding);
        }
        events += snow.motion.intervention > 0.;
    }
    std::cout << "Snow acceleration: slip " << maxSlip << " vs " << maxRaw << " torque limiter ticks " << events
              << " speed " << snow.velocity << " vs " << raw.velocity << " m/s\n";
    test(maxSlip < .23 && maxRaw > .5 && events > 40., "Torque control under slip");
    test(snow.velocity > raw.velocity + .1, "Snow traction usable");
    // Equal initial state and zero drive torque before the brake request.
    snow = Game();
    snow.stage = 5;
    snow.enterPeaks();
    snow.command(Command::Car);
    for (int i = 0; i < 124; i++)
        snow.step(c);
    for (int i = 0; i < 58; i++)
        snow.step({});
    Game brake = snow;
    V from = snow.car.pos;
    double brakeSpeed = snow.velocity;
    brake.motion.assist = false;
    c = {};
    c.jump = true;
    maxSlip = maxRaw = 0.;
    for (int j = 0; j < 770 && snow.velocity > 3.; ++j) {
        snow.step(c);
        brake.step(c);
        maxSlip = std::max(maxSlip, snow.motion.sliding);
        maxRaw = std::max(maxRaw, brake.motion.sliding);
    }
    std::cout << "Snow brake: slip " << maxSlip << " vs " << maxRaw << " speed at assisted 3m/s "
              << brake.velocity << " vs " << snow.velocity << std::endl;
    for (int i = 0; i < 1650 && (std::abs(snow.velocity) > .00001 || std::abs(brake.velocity) > .00001); ++i) {
        snow.step(c);
        brake.step(c);
    }
    double best = flat(from, snow.car.pos), rawStop = flat(from, brake.car.pos);
    std::cout << "From " << brakeSpeed << " m/s, distances " << best << " m and " << rawStop
              << " m (final speed " << snow.velocity << " " << brake.velocity << ")\n";
    test(best + .1 < rawStop && snow.velocity == 0. && brake.velocity == 0., "Braking on gentle snow grade");
    test(maxSlip < .30 && maxRaw > .88, "Anti-lock");
    Game turn;
    turn.stage = 5;
    turn.command(Command::Car);
    c = {};
    c.strafe = 1.;
    c.move = 1.;
    for (int i = 0; i < 117; ++i)
        turn.step(c);
    const auto& tyres = turn.motion.tyres;
    test(tyres[1].steer > tyres[0].steer && tyres[2].steer == 0., "Ackermann");
    test(tyres[2].surface > tyres[3].surface && tyres[0].normal > tyres[1].normal,
         "Outer tyre covers more distance and carries load");
    for (int i = 0; i < 4; ++i)
        test(tyres[i].normal > 0., "Contact patch");
}