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
}