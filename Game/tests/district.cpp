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
    int verified = 0;
    int viewPoints = 0;
    for (const auto& q : towns) {
        CHECK(flightDistance(q.location, geography(q.pos)) < .01);
        if (q.rank < 12)
            continue;
        int i = int(floor(q.pos.x / townPitch + .5)), j = int(floor((q.pos.z - townOffset) / townPitch + .5));
        auto town = district(i, j);
        ++viewPoints;
        if (town.exists() && town.place >= 0 && flat(town.p, q.pos) < .1)
            ++verified;
    }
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
