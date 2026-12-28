#include "World.h"
#include "Districts.h"
#include "Landscape.h"
#include <iostream>
using namespace tide;
#define CHECK(x)                                                                                               \
    do {                                                                                                       \
        if (!(x)) {                                                                                            \
            std::cerr << __LINE__ << " failed: " << #x << "\n";                                                \
            return 1;                                                                                          \
        }                                                                                                      \
    } while (false)
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::path("Game/data"));
    constexpr double stride = .943;
    auto stand = servicePose(0., 0.);
    double slip = 0., error = 0., high = 0.;
    for (int j = 0; j <= 8000; ++j) {
        double phase = j / 8000.;
        auto p = servicePose(phase * stride, 1.);
        for (int side = 0; side < 2; ++side) {
            auto& a = p.sides[side];
            auto& b = stand.sides[side];
            double t = std::fmod(phase + .5 * side, 1.);
            if (t < .5) {
                slip = std::max(slip, std::abs((t - .25) * stride - a.foot.pivot.z + b.foot.pivot.z));
                error = std::max(error, std::abs(a.foot.pivot.y - b.foot.pivot.y));
            }
            high = std::max(high, a.foot.pivot.y - b.foot.pivot.y);
            CHECK(a.foot.pivot.y >= b.foot.pivot.y - 1.e-7);
            CHECK(std::abs(length(a.shin.pivot - a.thigh.pivot) - length(b.shin.pivot - b.thigh.pivot)) <
                  1.e-8);
            CHECK(std::abs(length(a.foot.pivot - a.shin.pivot) - length(b.foot.pivot - b.shin.pivot)) < 1.e-8);
            CHECK(std::abs(length(a.hand.pivot - a.arm.pivot) - length(b.hand.pivot - b.arm.pivot)) < 1.e-8);
            CHECK(a.thigh.pitch - a.shin.pitch >= -.087 && a.thigh.pitch - a.shin.pitch < 2.88);
            CHECK(std::abs(a.arm.pitch) < .63);
        }
    }
    std::cout << "Stance slip " << slip << " clearance error " << error << " swing " << high << " m\n";
    CHECK(slip < 1.e-5 && error < 1.e-5 && high > .07);
    V far(1.e5, 0., 1.e5);
    Patrol patrol;
    patrol.update(0., 0., initial, far, far);
    CHECK(patrol.count == 5);
    for (int n = 0; n < patrol.count; ++n) {
        auto& u = patrol.units[n];
        for (double d = 0.; d < u.length; d += .21) {
            V p = u.origin + u.direction * d;
            if (cityObstacle(p, .277) || blockedByDonor(p, .27, 1.31, 0)) {
                std::cerr << "Port route " << n << " @" << p.x << " " << p.z << "\n";
                return 2;
            }
        }
    }
    auto& bot = patrol.units[0];
    bot.along = 4.;
    bot.sign = 1;
    V person = bot.position() + bot.direction * 3.;
    double closest = 1.e4;
    bool retreated = false;
    for (int t = 0; t < 780; ++t) {
        patrol.update(tick, t * tick, initial, person, far);
        closest = std::min(closest, flat(bot.position(), person));
        retreated = retreated || bot.sign < 0;
    }
    CHECK(closest > .61 && closest < 1.62 && retreated && bot.along < 4.1);
    V q = bot.position();
    CHECK(patrol.blocks(q + V(.37, 0., 0.), q + V(.53, 0., 0.), .31));
    CHECK(!patrol.blocks(q + V(.53, 0., 0.), q + V(.37, 0., 0.), .31));
    CHECK(!patrol.blocks(q + V(.07, 2., 0.), q + V(.37, 2., 0.), .31));
    int towns = 0, lanes = 0, checked = 0, issues = 0;
    for (const auto& site : townSites()) {
        if (site.rank < 11)
            continue;
        V street = site.pos;
        street.y = surfaceHeight(0, street.x, street.z);
        patrol.update(0., 311., street, street, far);
        if (!patrol.count)
            continue;
        ++towns;
        for (int i = 0; i < patrol.count; ++i) {
            auto& u = patrol.units[i];
            ++lanes;
            for (double d = 0.; d < u.length; d += .71) {
                auto p = u.origin + u.direction * d;
                if (districtObstacle(p, .282) || roadSample(p.x, p.z).paved(.31)) {
                    if (issues < 6)
                        std::cout << site.name << " #" << i << " " << d << " " << p.x << " " << p.z << "\n";
                    ++issues;
                }
                ++checked;
            }
        }
    }
    std::cout << towns << " towns " << lanes << " patrols " << checked << " samples " << issues
              << " obstacles, yielding distance " << closest << " m\n";
    CHECK(!issues && lanes > 5000 && towns > 910);
    patrol.update(0., 123., {0., 55000., 0.}, far, far);
    CHECK(patrol.count == 0);
    return 0;
}
