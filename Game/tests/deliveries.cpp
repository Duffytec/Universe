#include "World.h"
#include "Landscape.h"
#include "Quarters.h"
#include <algorithm>
#include <iostream>
#include <set>
#include <string>
using namespace tide;
namespace {
int errors = 0, visitors = 0, routes = 0, encounters = 0, shared = 0;
uint64_t samples = 0;
double lift = 0., peak = 0., maxStep = 0., grade = 0.;
V off(9000000., 0., 0.);
void check(bool ok, V p, const char* what) {
    if (!ok && errors++ < 14)
        std::cerr << std::fixed << what << " near " << p.x << " " << p.y << " " << p.z << "\n";
}
void encounter(Traffic t, V eye, bool walker) {
    // Place a parked car or walker ahead of an approaching courier.
    // The controller must come to a standstill and drive off again.
    auto& lane = t.routes.front();
    double pos = 19.;
    check(lane.active == Traffic::Lane::normalCars && lane.active == int(lane.bed.size()), eye,
          "local population");
    for (int k = 0; k < lane.active; ++k) {
        lane.cars[k] = {lane.arc(pos + lane.lap() * k / lane.active), 8., 0.};
        lane.seat(k);
    }
    auto obstacle = lane.pose(pos + 23.);
    double least = 1.e8, stopped = 1.e8;
    for (int n = 0; n < 140; ++n) {
        V q = n < 89 ? obstacle.pos : off;
        t.neighbourhood(.1, 331. + .1 * n, eye, walker ? q : off, walker ? off : q, {}, obstacle.yaw, {});
        auto at = t.pose(Traffic::count);
        if (n < 89) {
            least = std::min(least, flat(at.pos, q));
            stopped = std::min(stopped, t.speed(Traffic::count));
        }
    }
    check(least > (walker ? 2.94 : 4.9) && least < 8. && stopped < .2 && t.speed(Traffic::count) > 3., eye,
          "halt or resume");
    auto car = t.pose(Traffic::count);
    V motion = forward(car.yaw) * 24., contact = car.pos - forward(car.yaw) * 4.56;
    check(t.contact(contact, car.yaw, 1.04, 2.31, 1.68, 1550., motion) > 6., car.pos, "no traffic contact");
    ++encounters;
}
void visit(V p, bool live) {
    p.y = earthFloor(p.x, p.z);
    Traffic t;
    t.neighbourhood(0., 331., p, off, off, {}, 0., {});
    if (!t.used || !t.routes[0].neighbourhood) {
        check(!live, p, "no delivery circuit");
        return;
    }
    check(t.used <= Traffic::routeLimit, p, "unbounded traffic");
    ++visitors;
    double near = 1.e8;
    std::set<uint32_t> ids;
    for (int i = Traffic::count; i < t.localEnd(); ++i) {
        auto car = t.pose(i);
        near = std::min(near, flat(p, car.pos));
        check(ids.insert(t.identity(i)).second, p, "duplicate vehicle");
    }
    check(!live || near < 248., p, "distant traffic only");
    for (int i = 0; i < t.used; ++i) {
        auto& lane = t.routes[i];
        ++routes;
        for (double d = 0.; d < lane.lap(); d += live ? .53 : 2.17) {
            Pilot car = lane.pose(d);
            V q = car.pos;
            check(roadSample(q).paved(), q, "off road");
            check(!districtObstacle(q + V(0., .21, 0.), 1.041), q, "collision");
            double rise = std::abs(q.y - earthFloor(q.x, q.z));
            lift = std::max(lift, rise);
            grade = std::max(grade, std::abs(std::tan(car.pitch)));
            check(rise < .20 && std::isfinite(car.pitch), q, "wheelbase error");
            ++samples;
        }
    }
    if (!live)
        return;
    encounter(t, p, false);
    encounter(t, p, true);
    for (int n = 0; n < 600; ++n) {
        auto last = t;
        t.neighbourhood(.05, 331. + .05 * n, p, off, off, {}, 0., {});
        for (int i = Traffic::count; i < t.localEnd(); ++i) {
            auto at = t.pose(i);
            auto& lane = t.routes[t.circuit(i)];
            auto exact = lane.pose(t.travel(i));
            double step = flat(last.pose(i).pos, at.pos);
            maxStep = std::max(step, maxStep);
            peak = std::max(peak, std::abs(exact.pos.y - at.pos.y));
            check(std::abs(exact.pos.y - at.pos.y) < .088 && step < .52, at.pos, "discontinuous motion");
        }
    }
    auto prev = t;
    t.neighbourhood(0., 361., p + V(75., 0., -22.), off, off, {}, 0., {});
    for (int i = Traffic::count; i < prev.localEnd(); ++i)
        for (int k = Traffic::count; k < t.localEnd(); ++k)
            if (prev.identity(i) == t.identity(k)) {
                check(flat(prev.pose(i).pos, t.pose(k).pos) < 1.e-7, p, "jump after moving observer");
                ++shared;
            }
    t.neighbourhood(0., 361., p + V(0., 1600., 0.), off, off, {}, 0., {});
    check(!t.used, p, "distant simulations");
}
} // namespace
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    // At three diagonal terrace corners the old rectangular falloff
    // caused a ridge under the middle of a normal 2.79 m wheelbase.
    for (V p : {V(721057.335, 611.312827, -1244085.535), V(5776705.335000, 332.050433, 8740033.815000),
                V(3958657.335, 1802.508927, -5425052.015)}) {
        for (int i = -3; i <= 3; ++i) {
            double z = p.z + 1.25 * i;
            double front = earthFloor(p.x, z - 1.395), rear = earthFloor(p.x, z + 1.395);
            check(std::abs(.5 * (front + rear) - earthFloor(p.x, z)) < .062 && std::abs(front - rear) < .49, p,
                  "terrace corner crease");
        }
    }
    for (V p : {V{32544., 4., -47168.}, V{5135424., 155., -6656096.}, V{-2435808., 42., -2857184.},
                V{6038400., 133., -3277856.}, V{-1243392., 4., -2634848.}, V{7625952., 54., -3628928.},
                V{9734016., 35., -4593440.}, V{339744., 24., 1691008.}})
        visit(p, true);
    if (argc > 2 && std::string(argv[2]) == "--all") {
        std::set<uint64_t> seen;
        for (auto& site : townSites()) {
            if (site.field < 0)
                continue;
            for (auto& page : cityPages(site.pos, 2750.)) {
                if (!seen.insert(courtPageKey(page->corner)).second)
                    continue;
                for (auto& b : page->blocks)
                    if (b.verge) {
                        visit(page->origin(b.cell), false);
                        break;
                    }
            }
        }
    }
    std::cout << visitors << " neighbourhoods " << routes << " circuits " << samples
              << " samples, max axle deviation " << lift << " m, slope " << grade << ", interpolation error "
              << peak << " m, max step " << maxStep << " m, " << shared << " retained, " << encounters
              << " yielding trials, " << errors << " errors\n";
    return errors || shared < 18 || encounters < 16 || samples < 15000;
}
