#include "World.h"
#include "Districts.h"
#include "Landscape.h"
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
int main(int argc, char** argv) {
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
    // Cross a straight at nearly 40 km/h with a quarter-second offset.
    // The tail can still be on the road when the other vehicle arrives.
    for (int side : {-1, 1}) {
        Traffic cross;
        constexpr double t0 = 2.13;
        double clearance = 1.e8;
        V v(side * 10.64, 0., 0.);
        for (int k = 0; k < 450; ++k) {
            V point = V(11.54, 0., 52.) + v * (k * tick - t0);
            cross.update(tick, V(800.), point, v, side * .5 * pi);
            V delta = cross.pose(0).pos - point;
            clearance = std::min(clearance, std::max(std::abs(delta.x), std::abs(delta.z)));
        }
        std::cout << "Crossing " << side << " clearance " << clearance << " m\n";
        check(clearance > 3.43 && cross.speed(0) > 1., "crossing vehicle was clipped or stranded");
    }
    Traffic flow;
    double near = 1.e9, farthest = 0.;
    for (int i = 1; i < Traffic::count; ++i) {
        double headway = flow.cars[i].arcLength - flow.cars[i - 1].arcLength;
        near = std::min(near, headway);
        farthest = std::max(farthest, headway);
    }
    check(near > 9.5 && farthest > near * 3., "harbour arrival spacing");
    std::cout << "Harbour initial headway " << near << " to " << farthest << " m\n";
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
        auto target = g.traffic.key(3);
        auto* their = g.traffic.fleet.damage(target);
        auto* kept = next.traffic.fleet.damage(target);
        check(their && kept && their->peak() > 0 && their->dent == kept->dent,
              "other vehicle damage after save");
        check(their->dent[Bodywork::RearLeft] > 0 && their->dent[Bodywork::FrontLeft] == 0,
              "contact on rear of other vehicle");
        auto test = next;
        check(test.takeWheel({test.traffic.vehicle(3)}) && test.panels[test.coach].dent == their->dent &&
                  !test.traffic.fleet.damage(target),
              "damage follows transfer from traffic");
        std::istringstream invalid("IMPACTS 1 2 1 -1 0 0 0 0 0 0 0");
        Fleet marks;
        check(!marks.loadMarks(invalid), "invalid impact accepted");
    }
    {
        // v22 ended before the traffic table and predates the later
        // fleet, vacant-slot and impact history records.
        std::ifstream in(path, std::ios::binary);
        std::string old((std::istreambuf_iterator<char>(in)), {});
        in.close();
        auto block = old.find("\nTRAFFIC ");
        check(block != std::string::npos, "missing traffic block");
        auto fleet = old.find("\nFLEET ");
        check(fleet < block, "expected fleet before traffic");
        old.erase(fleet + 1);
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
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    int sites = 0, cities = 0, changes = 0, matched = 0, samples = 0, offroad = 0, empty = 0, checked = 0;
    double worstGap = 0.;
    V far(9e7, 0., 0.);
    for (auto& site : townSites()) {
        if (site.rank < 11 || sites++ % 7)
            continue;
        auto town = district(int(floor(site.pos.x / townPitch + .5)),
                             int(floor((site.pos.z - townOffset) / townPitch + .5)));
        if (town.nx < 4)
            continue;
        ++cities;
        Traffic f;
        for (int i = -town.nx; i <= town.nx; ++i) {
            V eye = town.point(town.xStreet(i), 0.);
            double time = 153.3 + (i + town.nx) * .137;
            f.neighbourhood(.037, time, eye, far, far, {}, 0., {});
            auto before = f;
            f.neighbourhood(0., time, eye + town.v * 101., far, far, {}, 0., {});
            check(f.used <= Traffic::routeLimit && f.settlement == town.seed, "district traffic ownership");
            double closest = 1.e5;
            for (int j = Traffic::count; j < f.localEnd(); ++j) {
                auto id = f.identity(j);
                int old = Traffic::count;
                while (old < before.localEnd() && before.identity(old) != id)
                    ++old;
                auto car = f.pose(j);
                closest = std::min(closest, flat(eye, car.pos));
                if (old == before.localEnd()) {
                    ++changes;
                } else {
                    check(flat(before.pose(old).pos, car.pos) < 1.e-7 && before.speed(old) == f.speed(j),
                          "popping local traffic");
                    ++matched;
                }
                if (f.ordinal(j) || (i != 0 && i != -town.nx && i != town.nx))
                    continue;
                auto& lane = f.routes[f.circuit(j)];
                for (double s = 0.; s < lane.lap(); s += 4.13) {
                    auto p = lane.pose(s).pos;
                    ++samples;
                    if (!roadSample(p.x, p.z).paved() || districtObstacle(p, 1.18)) {
                        if (offroad < 4)
                            std::cerr << "Off road " << site.name << " " << town.local(p).x << " "
                                      << town.local(p).z << "\n";
                        ++offroad;
                    }
                }
                V dir = right(car.yaw);
                V p = car.pos + dir * 1.36, vel = -dir * 6.;
                auto copy = f;
                check(copy.contact(p, car.yaw, .79, 1.82, 1.64, 1680., vel) > 5.92,
                      "contact lost by street bound");
                ++checked;
            }
            if (!f.used)
                ++empty;
            worstGap = std::max(worstGap, closest);
        }
        f.neighbourhood(.05, 200., town.p + V(0., 330., 0.), far, far, {}, 0., {});
        check(!f.used, "distant traffic remained active in flight");
    }
    std::cout << cities << " cities / " << empty << " empty stops, " << changes << " streamed, " << matched
              << " carried, " << checked << " contacts, " << samples << " path samples / " << offroad
              << " off road, farthest " << worstGap << " m\n";
    check(cities > 100 && matched > changes && changes > 2000 && samples > 200000 && !empty && !offroad &&
              worstGap < 398.,
          "street streaming");
}
