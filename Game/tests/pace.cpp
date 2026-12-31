#include "RoadPilot.h"
#include "Practice.h"
#include "Landscape.h"
#include "Coast.h"
#include <iostream>
#include <stdexcept>
using namespace tide;
namespace {
void require(bool ok, const char* reason) {
    if (!ok)
        throw std::runtime_error(reason);
}
int runs = 0, blocks = 0, queues = 0;
double worst = 0., closest = 1.e6, restart = 0.;

void fit(Game& g, int k) {
    g.traffic.fleet.current = g.roadSkin().fitted(k, {});
    g.coach = g.traffic.fleet.current.model;
    g.setFreeDrive(true);
}
void inputs() {
    Game g;
    startExercise(g, Exercise::AvenueDay);
    fit(g, 0);
    RoadPilot d;
    RoadPlan blank;
    require(d.adjustPace(g, 1) && d.pacing() && d.setKph == 10, "start from rest");
    d.adjustPace(g, -1);
    d.adjustPace(g, -1);
    require(!d.engaged() && !d.pacing(), "release at minimum");
    g.velocity = 50. / 3.6;
    g.motion.assist = false;
    g.motion.drifting = true; // direct rack with unrestricted yaw, not necessarily a slide
    require(d.adjustPace(g, 1) && d.setKph == 50, "capture road speed");
    d.adjustPace(g, 2);
    require(d.setKph == 60, "speed step");
    for (int i = 0; i < 6; ++i) {
        Control input;
        input.strafe = .37;
        input.turn = -.15;
        input.tilt = .42;
        input.direct = true;
        auto steer = d.update(g, blank, input);
        require(steer.strafe == input.strafe && steer.turn == input.turn && steer.tilt == input.tilt &&
                    d.pacing(),
                "driver steering");
        input.move = .92;
        auto over = d.update(g, blank, input);
        require(d.overriding && over.move == input.move && d.pacing() && !over.brake, "accelerator override");
        input.move = i == 0 ? -1. : 0.;
        input.jump = i == 1;
        input.handbrake = i == 2;
        input.brake = i == 3 ? .32 : 0.;
        if (i == 4)
            g.changeCoach(1);
        if (i == 5)
            g.motion.lateral = 5.;
        auto manual = d.update(g, blank, input);
        require(!d.engaged() && !d.pacing() && manual.brake == input.brake && manual.jump == input.jump &&
                    manual.handbrake == input.handbrake && manual.move == input.move,
                "handback");
        if (i == 4)
            g.changeCoach(-1);
        g.motion.lateral = 0.;
        d.adjustPace(g, 1);
    }
    auto route = planRoad(g.car.pos, forward(g.car.yaw), {}, true);
    require(d.engage(g, route) && !d.pacing() && d.engaged(), "route takeover");
    g.command(Command::Car);
    require(!d.adjustPace(g, 1), "not driving");
}
// Closed-loop dynamometer. Keep the same tyre patch, integrating along
// a virtual straight to test a braking, stopping and restarting lead car.
double following(int kind, bool wet, bool direct) {
    Game g;
    startExercise(g, Exercise::AvenueDay);
    g.traffic = {};
    g.traffic.withdrawn = (1u << Traffic::count) - 1;
    fit(g, kind);
    g.earth = 6.;
    g.rain.set(wet ? Rain::Shower : Rain::Local, true);
    const auto start = g.car;
    const V f = forward(start.yaw);
    RoadPilot d;
    RoadPlan empty;
    int kph = kind == MotorSkin::Bike ? 20 : kind == MotorSkin::Plant ? 30 : 70;
    require(d.adjustPace(g, 1) && d.adjustPace(g, (kph - d.setKph) / 5), "activate control");
    double gapTotal = 0., peak = 0., distance = 0., lead = 0.;
    Control input;
    input.direct = direct;
    StreetMotor car = bayMotor(start.pos, start.yaw, {0., 1., 0.}, 3);
    double span = .5 * (car.skin.size().z + g.roadSkin().size().z);
    for (int j = 0; j < 120 * 82; ++j) {
        g.car = start;
        double t = tick * j;
        input.move = t >= 21. && t < 23. ? 1. : 0.;
        if (j == 120 * 32) {
            lead = distance + std::max(22., g.velocity * 2.64);
            g.traffic.fleet.rest.push_back({car, {}});
        }
        if (t >= 32.) {
            double speed = kph / 3.6 * .578 * std::clamp((54. - t) / 1.63, 0., 1.);
            if (t >= 65.)
                speed = std::min(kph / 3.6 * .74, (t - 65.) * 1.7);
            double gap = lead - distance;
            auto& shell = g.traffic.fleet.rest.front();
            shell.car.pos = start.pos + f * (gap + span);
            shell.coast = f * speed;
            closest = std::min(closest, gap);
            if (t >= 48. && t < 52.)
                gapTotal += gap / (4. * 120.);
            if (t >= 62. && t < 65.)
                require(g.velocity == 0. && gap > 2. && gap < 4.5, "halt and hold");
            lead += speed * tick;
        }
        auto cmd = d.update(g, empty, input);
        g.driveGround(g.car, cmd, 0., 1., tick);
        distance += g.velocity * tick;
        require(d.pacing() && std::isfinite(g.velocity) && !g.motion.shock, "lost cruise or impact");
        if (t >= 17. && t < 21.)
            worst = std::max(worst, std::abs(g.velocity * 3.6 - kph));
        if (t >= 30. && t < 32.)
            restart = std::max(restart, std::abs(g.velocity * 3.6 - kph));
        peak = std::max(peak, g.velocity * 3.6);
    }
    require(peak > kph + 1. && g.velocity * 3.6 > kph * .68, "pass and resume");
    ++runs;
    return gapTotal;
}
// The same red phase, in both travel directions of each real paved
// lane. Isolate lights from lead vehicles, then retest with normal traffic.
void street(int kind, Exercise ex, bool wet, int lane, bool live) {
    Game g;
    startExercise(g, ex);
    if (!live) {
        auto towns = nearbyTowns(g.car.pos, 280.);
        require(!towns.empty(), "missing test district");
        auto t = towns.front();
        int l = lane >= 0 ? lane : -1 - lane;
        if (l >= t.avenue.lanes(2))
            return;
        g.traffic = {};
        g.traffic.withdrawn = (1u << Traffic::count) - 1;
        double z0 = t.zStreet(2), z1 = t.zStreet(3);
        double a = lane >= 0 ? z1 : z0, b = lane >= 0 ? z0 : z1;
        g.car.pos = t.point(Avenue::offset(l) * (lane >= 0 ? 1. : -1.), .622 * a + .378 * b);
        g.car.yaw = wrap(t.yaw + (lane >= 0 ? 0. : pi));
        g.car.pos.y = g.floorAt(g.car.pos);
    }
    fit(g, kind);
    g.earth = 25. + 48 * 500;
    g.rain.set(wet ? Rain::Shower : Rain::Local, true);
    auto a = g.car;
    RoadPilot d;
    RoadPlan empty;
    int kph = kind == MotorSkin::Bike ? 20 : kind == MotorSkin::Plant ? 30 : 40;
    require(d.adjustPace(g, 1) && d.adjustPace(g, (kph - d.setKph) / 5), "activate street");
    double stop = 0.;
    Control input;
    input.direct = true;
    for (int i = 0; i < 120 * 32; ++i) {
        auto cmd = d.update(g, empty, input);
        require(!cmd.turn && !cmd.strafe, "no steering input");
        if (live)
            g.step(cmd);
        else {
            g.driveGround(g.car, cmd, 0., 1., tick);
            g.earth += tick;
        }
        require(d.pacing() && !g.motion.shock, "lost pace or hit traffic");
        if (i >= 19 * 120 && i <= 22 * 120) {
            require(d.state == RoadPilot::Lights && g.velocity == 0., "missed light");
            stop = flat(a.pos, g.car.pos);
        }
    }
    require(stop > 21. && stop < 55. && flat(a.pos, g.car.pos) > stop + 16., "red or green response");
    if (live)
        ++queues;
    else
        ++blocks;
}
} // namespace
int main(int argc, char** argv) {
    loadLunarStates(argv[1]);
    loadRelief(argv[1]);
    bool all = argc > 2 && std::string(argv[2]) == "--all";
    inputs();
    for (int k = 0; k < MotorSkin::Count; ++k) {
        for (bool direct : {false, true}) {
            if (!all && !direct && k != 0 && k < MotorSkin::Plant)
                continue;
            double dry = following(k, false, direct), wet = following(k, true, direct);
            require(wet > dry + 1.1, "rain headway");
            if (!k)
                std::cout << "GT " << direct << " headway dry " << dry << " m wet " << wet << " m\n";
        }
    }
    std::cout << runs << " pace trials, worst " << worst << " km/h, resume " << restart
              << " km/h, shortest gap " << closest << " m\n";
    require(closest > 2. && worst < .35 && restart < .22, "tracking velocity or obstacle margin");
    for (auto ex : {Exercise::AvenueDay, Exercise::AvenueWest, Exercise::AvenueNight})
        for (bool wet : {false, true}) {
            for (int lane = -4; lane < 4; ++lane)
                street(0, ex, wet, lane, false);
            for (int k = 0; k < MotorSkin::Count; ++k)
                if (all || k == 0 || k == MotorSkin::Shuttle)
                    street(k, ex, wet, 0, true);
        }
    require(blocks == 44, "avenue coverage");
    std::cout << blocks << " signal lanes and " << queues << " runs with traffic, no collisions\n";
}
