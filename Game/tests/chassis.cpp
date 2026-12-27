#include "World.h"
#include <iostream>
#include <stdexcept>
using namespace tide;
static void test(bool ok, const char* signal) {
    if (!ok)
        throw std::runtime_error(signal);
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
    for (int i = 0; i < 420; i++)
        g.step(c);
    std::cout << "3.5s from rest: " << g.velocity << "m/s at " << flat(g.car.pos, start) << "m" << std::endl;
    test(g.velocity > 18. && g.velocity <= 28.1, "traction");
    c.strafe = 1.;
    for (int i = 0; i < 58; i++) {
        g.step(c);
        test(fabs(g.turnRate * g.velocity) < 9.7 && fabs(g.lateralG) <= 1., "cornering limit");
    }
    test(g.car.yaw > 0., "forward steer");
    auto path = std::filesystem::path("chassis.tmp");
    Game other;
    test(g.save(path) && other.load(path) && other.wheelSpin == g.wheelSpin && other.wheelAngle == g.wheelAngle,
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
    g.car.pos = {14., 8., -12.};
    for (int i = 0; i < 60; i++)
        g.step(c);
    test(fabs(g.velocity) < .0001, "airborne car cannot accelerate on tyres");
}