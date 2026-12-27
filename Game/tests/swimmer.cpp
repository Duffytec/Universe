#include "World.h"
#include <iostream>
#include <cstdlib>
using namespace tide;
#define TEST(c)                                                                                                \
    do {                                                                                                       \
        if (!(c)) {                                                                                            \
            std::cerr << __LINE__ << " failed " << #c << "\n";                                                 \
            std::exit(1);                                                                                      \
        }                                                                                                      \
    } while (0)
int main() {
    for (double z : {31., 71., 104., 151., 211.}) {
        Game g;
        g.stage = 5;
        g.system = 1;
        g.dock();
        g.earth = 39. * g.ratio();
        g.proper = 39.;
        g.body = {{1., 0., z}, pi, 0.};
        g.body.pos.y = std::max(g.waterAt(g.body.pos) - 1.38, g.floorAt(g.body.pos));
        g.work.store = components(3000., 880.);
        g.body.pos.x += 6.;
        Order a;
        a.feed = Feed::Foam;
        TEST(g.print(a));
        g.body.pos.x -= 6.;
        auto& buoy = *g.work.find(1);
        double initialZ = buoy.p.z, lowestZ = initialZ, returnZ = 0.;
        double low = g.body.pos.z, high = g.body.pos.y, back = 0., rise = 0., drop = 0., peak = 0.,
               peakOut = 0.;
        double start = g.body.pos.y;
        for (int k = 0; k < 29 * 120; ++k) {
            g.step({});
            lowestZ = std::min(lowestZ, buoy.p.z);
            returnZ = std::max(returnZ, buoy.p.z - lowestZ);

            low = std::min(low, g.body.pos.z);
            high = std::max(high, g.body.pos.y);
            back = std::max(back, g.body.pos.z - low);
            peak = std::max(peak, -g.swim.v.z);
            peakOut = std::max(peakOut, g.swim.v.z);
            rise = std::max(rise, g.body.pos.y - start);
            drop = std::max(drop, high - g.body.pos.y);
            TEST(std::isfinite(g.body.pos.y) && g.swim.air > 0.);
        }
        std::cout << "z=" << z << " lift " << rise << " fall " << drop << " surge " << z - low << " pullback "
                  << back << " velocities " << -peak << " " << peakOut << " buoy in " << initialZ - lowestZ
                  << " out " << returnZ << "\n";
        TEST(rise > 7. && drop > 6. && z - low > 6. && back > 3. && peak > 3. && peakOut > 1.5);
        TEST(initialZ - lowestZ > 4.);
        TEST(returnZ > 2.);
        if (z > 80.)
            TEST(returnZ > 12.);
    }
    Game land;
    land.body.yaw = -pi * .5;
    Control c;
    c.move = 1.;
    for (int i = 0; i < 17 * 120; ++i) {
        land.step(c);
        if (!(i % 360))
            std::cout << i / 120 << "s port " << land.body.pos.x << " y " << land.body.pos.y << " air "
                      << land.swim.air << " wet " << land.swim.wet << "\n";
    }
    TEST(land.body.pos.x < -25. && land.swim.wet > .5 && land.ripples.active());
    double v = land.swim.v.x;
    land.step({});
    TEST(v < -.74 && land.swim.v.x < -.5);
    c.move = 0.;
    c.lift = -1.;
    for (int i = 0; i < 308; i++)
        land.step(c);
    std::cout << "Dive " << land.swim.depth << " m air " << land.swim.air << "\n";
    TEST(land.swim.depth > 4. && land.swim.air < 35.);
    c.lift = 1.;
    for (int i = 0; i < 548; i++)
        land.step(c);
    std::cout << "Surface " << land.swim.depth << " m\n";
    TEST(land.swim.depth < 1.69 && land.swim.air > 34.);
    land.body.yaw = pi * .5;
    c = {};
    c.move = 1.;
    for (int i = 0; i < 120 * 25 && land.body.pos.x < -4.; i++)
        land.step(c);
    std::cout << "Return " << land.body.pos.x << " z " << land.body.pos.z << " wet " << land.swim.wet << "\n";
    TEST(land.swim.wet == 0. && land.body.pos.x >= -4. && land.body.pos.y > -.001);
    // Angular frequencies must yield the exact vertical derivative at z=0.
    for (int i = 0; i < 360; i++) {
        WindSea sea({}, i * .1);
        double x = i * .04, z = -i * .048;
        TEST(fabs(sea.flow(x, z, 0.).y - sea.speed(x, z)) < 1e-9 && length(sea.flow(x, z, 35.)) < .001);
    }
}