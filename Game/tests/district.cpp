#include "Landscape.h"
#include "World.h"
#include <iostream>
#include <map>
#include <set>
#include <future>
#include <chrono>

using namespace tide;
#define CHECK(t)                                                                                               \
    do {                                                                                                       \
        if (!(t)) {                                                                                            \
            std::cerr << __LINE__ << " failed " << #t << "\n";                                                 \
            return 1;                                                                                          \
        }                                                                                                      \
    } while (false)
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    const auto& towns = townSites();
    CHECK(towns.size() == 7342);
    auto start = std::chrono::steady_clock::now();
    int setbacks = 0, stairs = 0;
    int verified = 0;
    int viewPoints = 0;
    for (const auto& q : towns) {
        CHECK(flightDistance(q.location, geography(q.pos)) < .01);
        if (q.rank < 12)
            continue;
        int i = int(floor(q.pos.x / townPitch + .5)), j = int(floor((q.pos.z - townOffset) / townPitch + .5));
        auto town = district(i, j);
        ++viewPoints;
        if (town.exists() && town.place >= 0 && flat(town.p, q.pos) < .1) {
            ++verified;
            auto block = blockPlan(town, 0, 0);
            for (int n = 0; n < block.count; ++n) {
                const auto& lot = block.lots[n];
                auto shape = structure(lot);
                for (int k = 1; k < shape.count(); ++k) {
                    auto& a = shape.masses[k - 1];
                    auto& b = shape.masses[k];
                    CHECK(std::abs(a.roof() - b.base.y) < .00001);
                    CHECK(std::abs(a.base.x - b.base.x) + b.size.x * .5 <= a.size.x * .5 + .0001);
                    CHECK(std::abs(a.base.z - b.base.z) + b.size.z * .5 <= a.size.z * .5 + .0001);
                    bool last = k == shape.walls;
                    if (last)
                        ++stairs;
                    else
                        ++setbacks;
                    // A drone should rest directly on a real terrace next to the upper storey.
                    const double dx = b.base.x >= a.base.x ? -.497 : .497;
                    const double dz = b.base.z >= a.base.z ? -.497 : .497;
                    V rim = lot.base + town.u * (a.base.x + a.size.x * dx) +
                            town.v * (a.base.z + a.size.z * dz) + V(0., a.roof(), 0.);
                    CHECK(std::abs(districtSupport(rim) - rim.y) < .001);
                    CHECK(!districtObstacle(rim + V(0., .04, 0.), .0));
                    CHECK(districtObstacle(rim - V(0., .04, 0.), .0));
                    V shaft = lot.base + town.u * b.base.x + town.v * b.base.z + V(0., b.base.y + .06, 0.);
                    CHECK(districtObstacle(shaft, .03));
                    if (last) {
                        shaft.y = lot.base.y + b.roof();
                        CHECK(std::abs(districtSupport(shaft) - shaft.y) < .001);
                    }
                }
            }
        }
    }
    std::cout << setbacks << " setbacks and " << stairs << " service cores probed\n";
    CHECK(setbacks > 210 && stairs > 70);
    CHECK(verified > 50 && verified > viewPoints * .91);
    CHECK(nearbyTowns(groundPoint({-142. * pi / 180., -10. * pi / 180.}), 6000).empty());
    auto set = nearbyTowns({0., 0., 0.}, 8100.);
    std::cout << verified << " out of " << viewPoints << " large city centres. Port region " << set.size()
              << " towns\n";
    CHECK(set.size() >= 9);
    std::array<int, 6> uses{};
    int solids = 0, grades = 0;
    for (auto& t : set) {
        CHECK(roadSample(t.p.x, t.p.z).paved());
        CHECK(std::abs(surfaceHeight(0, t.p.x, t.p.z) - t.p.y) < .01);
        for (int j = -t.nz; j < t.nz; ++j)
            for (int i = -t.nx; i < t.nx; ++i) {
                if (!t.occupied(i, j))
                    continue;
                auto plan = blockPlan(t, i, j);
                CHECK(plan.count <= 8 && plan.count > 0);
                for (int k = 0; k < plan.count; ++k) {
                    auto& lot = plan.lots[k];
                    ++uses[int(lot.use)];
                    if (lot.use == Use::Park)
                        continue;
                    ++solids;
                    CHECK(districtObstacle(lot.base, .1));
                    CHECK(!roadSample(lot.base.x, lot.base.z).paved(1.));
                    V roof = lot.base + V(0., lot.size.y, 0.);
                    CHECK(!districtObstacle(roof + V(0., .2, 0.), .2));
                    CHECK(std::abs(districtSupport(roof) - roof.y) < .01);
                    for (int side : {-1, 1}) {
                        V corner = lot.base + t.u * (lot.size.x * .5 * side) + t.v * (lot.size.z * .5);
                        CHECK(!roadSample(corner.x, corner.z).paved(1.15));
                        CHECK(std::abs(corner.y - surfaceHeight(0, corner.x, corner.z)) < .25);
                    }
                }
                V p = t.point(t.xStreet(i), t.zStreet(j));
                CHECK(roadSample(p.x, p.z).paved());
                CHECK(!districtObstacle(p, 1.6));
            }
    }
    std::cout << solids << " physical lots, land uses ";
    for (auto n : uses)
        std::cout << n << " ";
    std::cout << "\n";
    auto links = regionalRoads({}, 8050.);
    int lateral = 0, miss = 0, blocked = 0;
    double path = 0., grade = 0., rough = 0., gap = 0.;
    V worst{};
    for (auto& l : links) {
        double len = flat(l.a, l.b);
        if (l.width >= 5.4)
            continue;
        path += len;
        if (std::abs(l.b.x - l.a.x) > std::abs(l.b.z - l.a.z))
            ++lateral;
        double last = surfaceHeight(0, l.a.x, l.a.z);
        grade = std::max(grade, std::abs(l.b.y - l.a.y) / len);
        for (int k = 1; k <= 5; k++) {
            V p = mix(l.a, l.b, k / 5.);
            double h = surfaceHeight(0, p.x, p.z);
            gap = std::max(gap, std::abs(h - p.y));
            if (double r = std::abs(h - last) * 5. / len; r > rough) {
                rough = r;
                worst = p;
            }
            last = h;
            if (!roadSample(p.x, p.z).paved())
                ++miss;
            if (districtObstacle(p, 1.3))
                ++blocked;
            ++grades;
        }
    }
    std::cout << links.size() << " link segments, " << int(path) << " m off main road, centre probes " << grades
              << ", gap " << gap << " m, miss " << miss << ", blocked " << blocked << ", plan grade " << grade
              << ", actual " << rough << " at " << worst.x << ", " << worst.z << "\n";
    CHECK(path > 11000 && lateral > 120 && !miss && !blocked);
    CHECK(grade < .145 && rough < .175);
    {
        Traffic::Lane testLane;
        testLane.x = 200.;
        testLane.z = 96.;
        testLane.stops[0] = {30., false};
        testLane.stops[1] = {130., true};
        testLane.intersections = 2;
        for (double epoch : {0., 48., 85920.}) {
            testLane.clock = epoch + 4.;
            CHECK(testLane.signalGap(10., 9.) == 120.); // through green, wait across it
            testLane.clock = epoch + 21.;
            CHECK(testLane.signalGap(10., 9.) == 20.);  // amber, can stop
            CHECK(testLane.signalGap(25., 9.) == 105.); // too close, clear junction
            testLane.clock = epoch + 23.;
            CHECK(testLane.signalGap(25., 9.) == 5.); // all-red interval
            testLane.clock = epoch + 24.;
            CHECK(testLane.signalGap(125., 9.) == testLane.lap() - 95.);
        }
        Traffic flow;
        auto t = district(0, 0);
        V remote = t.p + V(0., 0., 140.);
        V stop = t.point(2.824, 27.);
        flow.neighbourhood(0., 0., t.p, stop, remote, {}, 0., {});
        CHECK(flow.total() == Traffic::count + 12);
        double closest = 1.e8, velocity = 0., gap = 1.e8;
        for (int j = 0; j < 1800; ++j) {
            flow.neighbourhood(.1, j * .1, t.p, stop, remote, {}, 0., {});
            for (int i = Traffic::count; i < flow.total(); ++i) {
                auto car = flow.pose(i);
                auto r = roadSample(car.pos.x, car.pos.z);
                CHECK(r.paved() && !districtObstacle(car.pos, 1.18));
                closest = std::min(closest, flat(car.pos, stop));
                velocity = std::max(velocity, flow.speed(i));
                for (int k = i + 1; k < flow.total(); ++k)
                    gap = std::min(gap, flat(car.pos, flow.pose(k).pos));
            }
        }
        std::cout << "City crews, 180 s, top speed " << velocity << " m/s, pedestrian " << closest
                  << " m, centres " << gap << " m\n";
        CHECK(closest > 2.65 && closest < 8. && gap > 2.56 && velocity > 5.);
        auto q = flow.pose(Traffic::count);
        V p = q.pos + right(q.yaw) * 1.3, v = -right(q.yaw) * 6.7;
        double contact = flow.contact(p, q.yaw, .95, 2.1, 1.64, 1680., v);
        CHECK(contact > 6. && flat(p, q.pos) > 1.93);
        flow.neighbourhood(.1, 181., initial, initial, remote, {}, 0., {});
        CHECK(flow.total() == Traffic::count);
    }
    auto inspect = [](int begin, int end, int sign) {
        double sum = 0.;
        for (int n = begin; n != end; n += sign) {
            double x = townPitch * (n % 17 - .5) + .42, z = townOffset + townPitch * (n / 17 - .5);
            sum += surfaceHeight(0, x, z) + roadSample(x, z).width;
        }
        return sum;
    };
    auto a = std::async(std::launch::async, inspect, 0, 272, 1);
    auto b = std::async(std::launch::async, inspect, 271, -1, -1);
    CHECK(std::abs(a.get() - b.get()) < .00001);
    std::cout << "Thread order reproducible in "
              << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count()
              << " ms\n";
}
