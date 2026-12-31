#include "World.h"
#include "Practice.h"
#include "Landscape.h"
#include <iostream>
#include <cstdlib>
using namespace tide;
namespace {
void require(bool ok, const char* why) {
    if (!ok) {
        std::cerr << why << '\n';
        std::exit(1);
    }
}
std::unique_ptr<Game> crawler() {
    auto car = std::make_unique<Game>();
    equipTrial(*car);
    car->setFreeDrive(true);
    require(!car->chooseRide(MotorSkin::Plant), "pickup");
    car->car = {{14., 0., 16.}, 0.};
    car->body = car->car;
    return car;
}
} // namespace
int main(int argc, char** argv) {
    auto data = argc > 1 ? argv[1] : "Game/data";
    loadRelief(data);
    loadLunarStates(data);
    double drift = 0., rounded = 0., full = 0.;
    for (double sign : {-1., 1.})
        for (bool direct : {false, true}) {
            auto car = crawler();
            auto& g = *car;
            V p = g.car.pos;
            auto& w = g.motion.tyres;
            Control c;
            c.strafe = sign;
            c.direct = direct;
            double turn = 0., phase[2]{};
            for (int k = 0; k < 360; ++k) {
                auto before = g.car.yaw;
                double a = w[0].surface, b = w[1].surface;
                g.driveGround(g.car, c, 0., 1., tick);
                turn += sign * wrap(g.car.yaw - before);
                phase[0] += pi * tick * (a + w[0].surface) / Crawler::length;
                phase[1] += pi * tick * (b + w[1].surface) / Crawler::length;
                require(w[0].surface == w[2].surface && w[1].surface == w[3].surface, "split belt");
                require(!w[0].steer && !w[1].steer, "rotating shoes");
            }
            require(sign * w[0].surface > .35 && sign * w[1].surface < -.35, "counter rotation");
            require(turn > 2.1 && turn < 3.61, "yaw progress");
            for (int i = 0; i < 2; ++i)
                require(std::abs(wrap(phase[i] - w[i].spin)) < 1.e-9, "visual motion lost slip");
            drift = std::max(drift, flat(g.car.pos, p));
            require(drift < .015, "pivot drift");
            if (direct)
                full = turn;
            else
                rounded = turn;
            c = {};
            c.brake = 1.;
            for (int k = 0; k < 160; ++k)
                g.driveGround(g.car, c, 0., 1., tick);
            require(std::abs(g.turnRate) + std::abs(g.velocity) + std::abs(w[0].surface) +
                            std::abs(w[1].surface) <
                        .02,
                    "stop");
            for (double gas : {1., -1.}) {
                auto moving = crawler();
                Control pedal;
                pedal.direct = direct;
                pedal.strafe = sign * .63;
                pedal.move = gas;
                for (int k = 0; k < 232; ++k)
                    moving->driveGround(moving->car, pedal, 0., 1., tick);
                require(moving->velocity * gas > 1. && moving->turnRate * gas * sign > .07, "moving turn");
                pedal.brake = .12;
                double start = moving->car.yaw;
                for (int k = 0; k < 31; ++k)
                    moving->driveGround(moving->car, pedal, 0., 1., tick);
                require(wrap(moving->car.yaw - start) * sign * gas > .006, "cannot steer when braking");
            }
        }
    for (int i = 0; i < 2; ++i) {
        auto idle = crawler();
        Control c;
        c.direct = true;
        c.strafe = 1.;
        for (int k = 0; k < 132; ++k)
            idle->driveGround(idle->car, c, i ? 0. : 1., i ? 0. : 1., tick);
        require(std::abs(idle->car.yaw) < .001, "turn without grip or power");
    }
    for (int snow : {0, 1}) {
        auto p = snow ? std::make_unique<Game>() : crawler();
        auto& g = *p;
        if (snow) {
            g.enterPeaks();
            require(g.alpine, "valley");
            g.setFreeDrive(true);
            require(!g.chooseRide(MotorSkin::Plant), "snow delivery");
        }
        auto& f = g.snowField;
        Control c;
        c.direct = true;
        c.strafe = 1.;
        for (int i = 0; i < 240; ++i)
            g.step(c);
        std::cout << "surface " << snow << " contact " << f.marks << " pages " << f.resident() << " rubber "
                  << f.rubber << '\n';
        require(f.rubber == !snow && f.marks >= 4 && f.marks < 230 && f.resident() > 0, "bounded moving marks");
        c = {};
        c.brake = 1.;
        for (int i = 0; i < 150; ++i)
            g.step(c);
        auto revision = f.revision;
        for (int i = 0; i < 40; ++i)
            g.step(c);
        require(f.revision == revision, "idle stamp");
        f.follow(g.car.pos + V{80., 0., 0.}, g.site());
        require(!f.resident(), "expired tread");
    }
    require(full > rounded + .23, "mode response");
    std::cout << "Neutral turn 3 s comfort/direct " << rounded * 180. / pi << "/" << full * 180. / pi
              << " deg, drift " << drift << " m\n";
}
