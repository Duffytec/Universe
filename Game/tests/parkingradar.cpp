#include "ParkingSense.h"
#include "Landscape.h"
#include "Practice.h"
#include <cstdlib>
#include <iostream>
using namespace tide;
namespace {
using S = ParkingSense;
void expect(bool value, const char* text) {
    if (!value) {
        std::cerr << text << "\n";
        std::exit(1);
    }
}
} // namespace
int main(int argc, char** argv) {
    loadLunarStates(argc > 1 ? argv[1] : "Game/data");
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    auto initialState = std::make_unique<Game>();
    auto& g = *initialState;
    startExercise(g, Exercise::AvenueDay);
    g.step({});
    g.traffic = {};
    auto home = g.car;
    auto& fleet = g.traffic.fleet;
    auto add = [&](double x, double z, double angle = 0., double height = 0.) {
        V p = g.car.pos + forward(g.car.yaw) * z + right(g.car.yaw) * x + V{0., height, 0.};
        fleet.rest.push_back({bayMotor(p, g.car.yaw + angle, {0., 1., 0.}, 3), {}});
    };
    S probe;
    int checks = 0;
    for (int model = 0; model < MotorSkin::Bike; ++model) {
        fleet.current = fleet.current.fitted(model, {});
        g.coach = fleet.current.model;
        const auto size = g.roadSkin().size();
        double w = .5 * size.x, d = .5 * size.z;
        auto scan = [&](double k = 0.) { return probe.scan(g, w, d, k); };
        for (double yaw : {-.79, .0, .615, 2.68}) {
            g.car.yaw = wrap(home.yaw + yaw);
            for (int sign : {-1, 1}) {
                for (double gap : {.12, .61, 1.27, 2.56}) {
                    fleet.rest.clear();
                    add(sign * (w + gap + 1.025), d * .21);
                    auto side = scan();
                    int a = (sign > 0 ? S::Right : S::Left) + 1;
                    expect(std::abs(side.gap[a] - gap) < 1.e-6, "side distance");
                    fleet.rest.clear();
                    add(0., sign * (d + gap + 2.315));
                    auto nose = scan();
                    int b = (sign > 0 ? S::Nose : S::Tail) + 1;
                    expect(std::abs(nose.gap[b] - gap) < 1.e-6, "bumper distance");
                    fleet.rest.clear();
                    add(0., sign * (d + gap + 1.025), pi / 2.);
                    expect(std::abs(scan().gap[b] - gap) < 1.e-6, "cross traffic distance");
                    checks += 3;
                }
                fleet.rest.clear();
                add(sign * (w + .49 + 1.025), d - 1.);
                auto turn = scan(-sign * .16);
                expect(turn.swing == (model == MotorSkin::Plant ? 0 : sign), "swing missed");
                expect(scan(sign * .16).swing == 0 && scan().swing == 0, "swing persisted");
                checks += 2;
            }
            fleet.rest.clear();
            add(0., -d - 2.4, 0., -5.);
            add(w + 1.25, 0., 0., 6.);
            expect(scan().closest() < 0, "false alarm on another deck");
            ++checks;
        }
    }
    // Place the bumper one metre south of the actual suburban rail
    // viaduct support. Verify cache invalidation with no time advance.
    g.traffic = {};
    g.coach = 0;
    g.car = {{-198., 0., -81. + 1.353 + 2.315 + 1.}, 0.};
    auto atPillar = probe.scan(g, 1.025, 2.315, 0.);
    auto gap = atPillar.gap[S::Nose + 1];
    expect(gap > .82 && gap < 1.12, "missing static pier");
    g.car.pos.z += .86;
    auto again = probe.scan(g, 1.025, 2.315, 0.);
    expect(again.gap[S::Nose + 1] > gap + .68, "blocked by stale pier");
    // An approaching car is live even while all fixed probes are reused.
    g.car = home;
    g.traffic.fleet.rest.clear();
    add(0., -5.08);
    auto before = probe.scan(g, 1.025, 2.315, 0.);
    g.traffic.fleet.rest.back().car.pos -= forward(g.car.yaw) * 1.15;
    auto after = probe.scan(g, 1.025, 2.315, 0.);
    expect(std::abs(before.gap[S::Tail + 1] + 1.15 - after.gap[S::Tail + 1]) < 1.e-7, "stale traffic");
    std::cout << checks << " gaps and sweeps, pier " << gap << " m to " << again.gap[S::Nose + 1] << ", live "
              << before.gap[S::Tail + 1] << " to " << after.gap[S::Tail + 1] << " m\n";
}
