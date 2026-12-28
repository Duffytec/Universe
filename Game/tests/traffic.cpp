#include "World.h"
#include <sstream>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <cstdlib>
using namespace tide;
namespace {
void check(bool c, const char* msg) {
    if (!c) {
        std::cerr << msg << "\n";
        std::exit(1);
    }
}
} // namespace
int main() {
    for (int i = 0; i <= 7200; i++) {
        double t = i * .02;
        auto r = RailLine::at(t), next = RailLine::at(t + .01), prev = RailLine::at(t - .01);
        check(r.x - 29.73 >= -199.5 && r.x + 29.73 <= 5.5, "train remains on track");
        check(fabs((next.x - prev.x) / .02 - r.speed) < .0001 && fabs(next.speed - prev.speed) < .03,
              "continuous timetable");
        check(std::abs(RailLine::at(t + 60.).x - r.x) < 1.e-8, "periodic rail line");
        check(r.occupied({r.x, 8.68, -81.}, .32) && !r.occupied({r.x, 8.68, -78.36}, .32) &&
                  !r.occupied({r.x, 1.7, -81.}, .32),
              "rail clearance");
    }
    Traffic flow;
    double peak = 0., gap = 1.e8, bend = 0., worst = 0., close = 1.e8, step = 0.;
    V off{500., 0., 500.};
    int stops = 0, rolling = 0;
    double jerk = 0.;
    for (int k = 0; k < 3600; k++) {
        V ped = (k >= 920 && k < 1750) ? V(11.54, 0., -5.) : off;
        auto old = flow;
        flow.update(.1, ped, off);
        for (int j = 0; j < Traffic::count; j++) {
            auto p = flow.pose(j);
            double x = std::max(0., fabs(p.pos.x - 64.) - 42.), z = std::max(0., fabs(p.pos.z + 10.) - 82.);
            worst = std::max(worst, fabs(hypot(x, z) - 10.46));
            gap = std::min(gap, flat(p.pos, flow.pose((j + 1) % Traffic::count).pos));
            if (k > 180 && k < 910) {
                if (fabs(flow.steer(j)) > .193)
                    bend = std::max(bend, flow.speed(j));
                peak = std::max(peak, flow.speed(j));
                jerk = std::max(jerk, fabs(old.cars[j].accel - flow.cars[j].accel) * 10.);
            }
            if (k > 961)
                close = std::min(close, flat(p.pos, ped));
            if (k == 1610 && flow.speed(j) < .4)
                stops++;
            if (k == 3500 && flow.speed(j) > 3.)
                rolling++;
            step = std::max(step, flat(p.pos, old.pose(j).pos));
        }
    }
    std::cout << "Loop max error " << worst << "m; straight " << peak << " turn " << bend
              << " m/s; min spacing " << gap << "m; walker " << close << "m; stopped " << stops << " rolling "
              << rolling << " step " << step << " m jerk " << jerk << " m/s3\n"
              << std::flush;
    check(stops > 6 && rolling == Traffic::count && peak > 8. && bend < 8.1 && close > 3.11 && gap > 4.81 &&
              step < 1.4 && worst < .001,
          "following distances or speed");
    auto p = flow.pose(0);
    auto f = forward(p.yaw);
    V actor = p.pos - f * 4.55, velocity = f * 26.;
    auto start = actor;
    double strike = flow.contact(actor, p.yaw, 1.04, 2.31, 1.68, 1550., velocity);
    check(strike > 10. && velocity.Dot(f) < 19. && flat(actor, p.pos) > 4.67, "rear end");
    V push = right(p.yaw);
    auto high = p.pos + push * 1.2 + V(0., 5., 0.);
    velocity = -push * 7.;
    check(!flow.contact(high, p.yaw, .31, .31, 1.8, 91., velocity), "vertical clearance");
    V walker = p.pos + push * 1.21;
    check(flow.contact(walker, p.yaw, .31, .31, 1.8, 91., velocity) > 6. && flat(walker, p.pos) > 1.33,
          "side contact");
    Game g;
    g.stage = 5;
    g.command(Command::Car);
    auto lead = g.traffic.pose(3);
    g.car = {lead.pos - forward(lead.yaw) * 8.72, lead.yaw, 0.};
    g.velocity = 23.;
    int hits = 0;
    double low = 1.e8;
    Control in;
    in.move = 1.;
    for (int i = 0; i < 150; i++) {
        g.step(in);
        hits += g.water.contacts;
        low = std::min(low, flat(g.car.pos, g.traffic.pose(3).pos));
    }
    std::cout << "On-road hits " << hits << ", final EV speed " << g.velocity << " m/s, nearest centres " << low
              << "m\n"
              << std::flush;
    check(hits && g.velocity < 18. && low > 4.67, "driven collision");
    auto path = std::filesystem::path("traffic.tmp");
    Game next;
    check(g.save(path) && next.load(path), "save a queue");
    {
        // The previous release ended just before the traffic table.
        std::ifstream in(path, std::ios::binary);
        std::string old((std::istreambuf_iterator<char>(in)), {});
        in.close();
        auto block = old.find("\nTRAFFIC ");
        check(block != std::string::npos, "missing traffic block");
        old.erase(block + 1);
        old.replace(0, 10, "FARTIDE 22");
        // v28 adds a fourth field to the drive line. A v22 reader
        // expects the next tag after the gate flag.
        auto drive = old.find("\nDRIVE ");
        check(drive != std::string::npos, "missing drive");
        auto end = old.find_first_of("\r\n", drive + 1);
        auto ring = old.rfind(' ', end);
        old.erase(ring, end - ring);
        std::ofstream out(path, std::ios::binary);
        out << old << "END\n";
        out.close();
        Game legacy;
        check(legacy.load(path) && flat(legacy.car.pos, g.car.pos) < 1.e-7 && legacy.mode == g.mode,
              "v22 car save");
    }
    std::filesystem::remove(path);
    for (int i = 0; i < 512; i++) {
        g.step({});
        next.step({});
        for (int j = 0; j < Traffic::count; j++)
            check(flat(g.traffic.pose(j).pos, next.traffic.pose(j).pos) < .00001, "resume trajectory");
    }
    std::istringstream invalid("TRAFFIC 0.031 1 7 0 2 8 0");
    check(!flow.load(invalid), "truncated data accepted");
}
