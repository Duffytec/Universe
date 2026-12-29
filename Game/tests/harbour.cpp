#include "Wharf.h"
#include "Promenade.h"
#include "Roads.h"
#include "Landscape.h"
#include "World.h"
#include "Practice.h"
#include <iostream>
#include <set>
#include <stdexcept>

using namespace tide;
namespace {
size_t samples = 0, soundings = 0;
double grade = 0., km = 0., shoal = -1.e6;
void check(bool condition, const Berth& b, const char* what) {
    if (!condition)
        throw std::runtime_error("Port " + std::to_string(b.port) + ": " + what);
}
void dock(const Game& g, const Berth& b, bool full) {
    auto point = [&](double x, double z, double y = 0.) { return b.point(x, z, y); };
    V crane = point(b.gantry(0) + 9., b.railZ - 15.24, 1.);
    check(cityObstacle(crane, .162), b, "gantry leg");
    check(!cityObstacle(point(b.gantry(0), b.railZ, 2.), 1.4), b, "drive under crane");
    check(cityObstacle(point(b.coach(), b.coachZ, .7), .37), b, "bus");
    check(cityObstacle(point(101., b.mastZ, .54), .215), b, "mast");
    check(cityObstacle(point(b.shipX, b.shipZ, -3.), .284), b, "hull");
    check(cityObstacle(point(b.tugX, b.tugZ, -2.), .284), b, "tug");
    check(!cityObstacle(point(-94., -9., -2.), .42), b, "free water ahead of bow");
    for (int j = -48; j <= 48; j++) {
        V q = point(j * 2., .031, .43);
        check(std::abs(g.floorAt(q) - b.edge.y) < 1.e-4, b, "continuous apron");
    }
    for (int bay = 0; bay < 6; bay++)
        for (int row = 0; row < 3; row++)
            for (int col = 0; col < 4; col++) {
                auto p = point(b.yardX(bay, col), b.yardZ(row), .42);
                check(cityObstacle(p, .16) == bool(b.storage(bay, row, col)), b, "storage footprint");
                p.y += 7.15;
                if (b.storage(bay, row, col))
                    check(std::abs(g.floorAt(p) - b.edge.y - 7.813) < .004, b, "container roof");
            }
    for (bool tug : {false, true}) {
        double x = tug ? b.tugX : b.shipX, z = tug ? b.tugZ : b.shipZ;
        double length = tug ? 16.9 : 73.89, beam = tug ? 6.06 : 11.72;
        for (double u = -length; u <= length; u += full ? .85 : 5.6)
            for (double w = -beam; w <= beam; w += full ? .99 : 2.3) {
                auto q = point(x + u, z + w);
                double h = earthFloor(q.x, q.z);
                shoal = std::max(shoal, h);
                ++soundings;
                check(h < (tug ? -7.93 : -10.29), b, "insufficient under-keel clearance");
            }
        V centre = point(x, z - (tug ? 6. : 11.));
        centre.y = -1.86;
        V vel = b.v * 8. + b.u;
        check(b.contact(centre, vel, b.yaw, {1.34, .89, 2.51}) && vel.Dot(b.v) < 0., b, "raft impact");
        check(!b.contact(centre, vel, b.yaw, {1.34, .89, 2.51}), b, "raft still penetrating");
    }
    if (b.port < 0)
        return;
    const double width = flat(b.start, b.end);
    km += .001 * width;
    const int count = int(std::ceil(width * (full ? 2. : .44)));
    V dir = unit({b.along.x, 0., b.along.z}), cross{-dir.z, 0., dir.x};
    for (double s : {-2.57, 2.57, -1.76, 1.76, -.91, .91, 0.}) {
        if (!full && (std::abs(s) > 1.8 || std::abs(s) < 1.1))
            continue;
        V prev = b.start + cross * s;
        for (int t = 0; t <= count; ++t) {
            auto p = mix(b.start, b.end, double(t) / count) + cross * s;
            double level = p.y;
            p.y = g.floorAt(p);
            check(!cityObstacle(p, std::abs(s) > 2.1 ? .56 : 1.27), b, "blocked driveway");
            check(roadSample(p).paved(), b, "missing pavement");
            check(p.y > -.75 && std::abs(p.y - level) < .41, b, "flooded or broken ramp");
            double slope = t ? std::abs(p.y - prev.y) * count / width : 0.;
            grade = std::max(grade, slope);
            check(slope < .134, b, "steep driveway");
            prev = p;
            ++samples;
        }
    }
}
// Replay the same inputs and physics as the player. Exercise both 9.5 m
// radius curves, the main-road intersection and both directions on the apron.
void westernBerth() {
    double driven = 0., verticalStep = 0.;
    int tries = 4;
    for (int i = 0; i < tries; i++) {
        Game g;
        g.stage = 5;
        g.mode = Mode::Car;
        g.car = i == 0   ? Pilot{{14., 0., 11.}, 0.}
                : i == 1 ? Pilot{{161.5, 0., 181.}, 0.}
                : i == 2 ? Pilot{Esplanade::cargo(), 0.}
                         : Pilot{{14., 0., -290.}, pi};
        g.body = {initial};
        auto& car = g.car;
        auto way = planRoad(car.pos, forward(car.yaw), Esplanade::cargo(), i == 2);
        check(way.active(), homeBerth(), "Missing road from quay");
        double off = 0., dy = 0., peak = 0., progress = 0.;
        for (double s = 0; s < way.lengths.back(); s += .12) {
            V p = way.sample(s);
            auto q = p;
            p.y = g.floorAt(p);
            if (!roadSample(p).paved() || cityObstacle(p, 1.14) || std::abs(p.y - q.y) > .16) {
                check(false, homeBerth(), "Broken road at western berth");
            }
        }
        double goal = std::min(way.lengths.back() - 1.5, 875.);
        bool bad = false;
        int st = 0;
        for (; st < 120 * 215 && progress < goal; ++st) {
            auto cue = way.cue(car.pos, forward(car.yaw));
            double s = cue.progress + 4.68;
            auto dest = way.sample(s);
            auto tangent = way.sample(s + .88) - way.sample(s - .77);
            V aim = dest + right(azimuth(tangent)) * .78;
            double err = wrap(azimuth(aim - car.pos) - car.yaw);
            double speed = cue.distance < 27. && cue.angle != 0. ? 4.25 : 8.51;
            for (auto t : way.turns)
                if (std::abs(t.offset - cue.progress) < 20.)
                    speed = 4.22;
            Control c{};
            c.strafe = std::clamp(err * 3.86, -1., 1.);
            c.move = std::clamp((speed - g.velocity) * .49, 0., 1.);
            c.brake = std::clamp((g.velocity - speed - .16) * .348, .0, .71);
            auto prev = car.pos;
            g.step(c);
            dy = std::max(dy, std::abs(prev.y - car.pos.y));
            peak = std::max(peak, g.velocity);
            off = std::max(off, std::abs(cue.off));
            progress = std::max(progress, cue.progress);
            if (g.water.contacts || !roadSample(car.pos).paved() || g.mode != Mode::Car) {
                bad = true;
                break;
            }
        }
        check(!bad && progress >= goal && off < 2.15 && peak > 6., homeBerth(), "Lost lane on quayside");
        check(dy < .011, homeBerth(), "Jolt at quay joint");
        driven += progress;
        verticalStep = std::max(verticalStep, dy);
    }
    std::cout << "Western berth " << tries << " drives " << driven << " m, peak vertical step " << verticalStep
              << " m\n";
}
} // namespace
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    Game g;
    bool full = argc > 2 && std::string(argv[2]) == "--all";
    std::set<int> sites;
    dock(g, homeBerth(), full);
    westernBerth();
    for (auto& b : berths()) {
        sites.insert(b.place);
        dock(g, b, full);
    }
    std::cout << sites.size() << " cities, " << berths().size() << " berths plus home, " << km << " km access, "
              << samples << " road samples, grade " << grade << ", " << soundings << " soundings, shallowest "
              << shoal << "\n";
    if (sites.size() < 175)
        return 1;
}
