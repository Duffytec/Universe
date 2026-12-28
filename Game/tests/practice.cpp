#include "World.h"
#include "Practice.h"
#include <iostream>
#include <chrono>
using namespace tide;
static void check(bool ok, const char* what) {
    if (!ok)
        throw std::runtime_error(what);
}
int main(int argc, char** argv) {
    check(argc > 1, "missing path");
    loadLunarStates(argv[1]);
    std::cout << std::unitbuf;
    for (int i = 0; i < exerciseCount; i++) {
        Exercise e = Exercise(i);
        auto start = std::chrono::steady_clock::now();
        Game g;
        startExercise(g, e);
        double millis =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        std::cout << i << " init " << millis << " ms  ";
        check(!g.autoNav && g.earth >= g.proper && !g.factory && g.stage == 5, "manual exercise");
        Control c;
        auto move = [&](int n) {
            for (int j = 0; j < n; j++)
                g.step(c);
        };
        switch (e) {
        case Exercise::Drive:
            c.move = 1.;
            move(240);
            check(g.mode == Mode::Car && g.velocity > 3., "road");
            break;
        case Exercise::Quad: {
            check(g.chargingQuad() && g.quad.stopped, "roof ready");
            double h = g.drone.pos.y;
            g.switchMotors();
            c.lift = 1.;
            move(300);
            check(g.drone.pos.y > h + 2. && !g.quad.stopped, "roof lift");
            break;
        }
        case Exercise::Ski:
            move(480);
            check(g.ski.on && g.alpine && length(g.ski.v) > 3., "ski");
            break;
        case Exercise::Skiff:
            check(g.sailing() && g.helmPod()->drive.energy > 0., "skiff ready");
            c.move = 1.;
            move(240);
            check(g.sailing() && g.velocity > 1., "skiff thrust");
            break;
        case Exercise::Print: {
            Order o;
            o.product = Rover;
            check(g.print(o), "rover print");
            break;
        }
        case Exercise::Launch:
            check(g.powered() && !g.launch.armed && !g.launch.guided && !g.launch.program, "launch");
            break;
        case Exercise::Orbit:
            check(g.phase == Phase::Space && g.flight.valid, "orbit");
            break;
        case Exercise::Entry: {
            check(g.entering() && !g.descent.guide, "manual entry");
            g.descent.warp = 3;
            int j = 0;
            for (; g.entering() && j < 16200; j++)
                g.step({});
            std::cout << "end " << int(g.phase) << " after " << j << " ticks, load " << g.descent.peakLoad
                      << " ";
            check(g.outpost(), "entry touchdown");
            break;
        }
        case Exercise::Descent:
            check(g.landingMoon() && g.luna.program == Lander::Hand, "manual descent");
            break;
        case Exercise::Rover:
            check(g.mode == Mode::Car && g.onMoon(), "rover");
            c.move = 1.;
            move(240);
            check(g.velocity > .3, "drive rover");
            break;
        case Exercise::Saturn:
            check(g.deep() && g.drive.gateTarget && g.velocity > 1., "Saturn");
            for (int j = 0; j < 5400 && g.deep(); j++)
                g.step({});
            check(g.transit(), "inertial approach");
            break;
        case Exercise::Passage:
            check(g.transit() && !g.passage.trim, "passage");
            c.move = -1.;
            for (int j = 0; j < 4000 && g.transit(); j++)
                g.step(c);
            check(!g.transit() && !g.system, "turn back");
            break;
        case Exercise::Hole:
            check(g.deep() && g.system == 1 && g.freeLook && g.focus == 9, "hole");
            g.drive.warp = 4;
            move(1163);
            check(std::abs(length(g.cruisePos) - g.orbitTarget()) < 2., "free orbit");
            break;
        case Exercise::Approach:
            check(g.lowFlight() && !g.luna.crash && g.luna.program == Lander::Hand, "hand approach");
            break;
        case Exercise::Swell: {
            double low = 1.e5, high = -low;
            for (int j = 0; j < 2800; j++) {
                g.step({});
                low = std::min(g.body.pos.y, low);
                high = std::max(g.body.pos.y, high);
            }
            std::cout << "swell excursion " << high - low << " m  ";
            check(high - low > 8. && g.system == 1, "swell");
            break;
        }
        default:
            return 2;
        }
        std::cout << "ok\n";
    }
}