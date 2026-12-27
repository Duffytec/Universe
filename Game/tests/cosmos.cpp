#include "World.h"
#include "Spectrum.h"
#include "Scenery.h"
#include "Sound.h"
#include <iostream>
#include <fstream>
#include <cstdlib>
using namespace tide;
#define TEST(a)                                                                                                \
    do {                                                                                                       \
        if (!(a)) {                                                                                            \
            std::cerr << "line " << __LINE__ << " failed: " << #a << "\n";                                     \
            return 1;                                                                                          \
        }                                                                                                      \
    } while (0)
void advance(Game& g, double seconds, Control c = {}) {
    for (int i = 0; i < int(std::round(seconds / tick)); ++i)
        g.step(c);
}
Game shipAt(int id) {
    Game g;
    g.stage = 5;
    g.system = id;
    g.route = id ? id : 1;
    g.boost = true;
    g.focus = central(id);
    g.board();
    g.ship = {landing, 0, asin(unit(gate - landing).y)};
    g.phase = Phase::Space;
    return g;
}
int main(int argc, char** argv) {
    TEST(argc == 2);
    loadLunarStates(argv[1]);
    const V lunarCheck(-244973.854, 30160.2482, -318493.089);
    TEST(length(moonOffset(43200. - epochOffset) - lunarCheck) < .018);
    for (double t : {0., 113.56, 3423., 4018., 4050., 15000.}) {
        auto m = moonOffset(86400. * t);
        TEST(length(m) > 315000. && length(m) < 450000.);
        TEST(length(positionOf(moonId, 86400. * t) - positionOf(3, 86400. * t) - m) < 1.e-5);
        TEST(length(moonOffset(86400. * t + .0001) - moonOffset(86400. * t - .0001)) < .001);
    }
    std::cout << "Earth-Moon at +12h, interpolation error "
              << length(moonOffset(43200. - epochOffset) - lunarCheck) * 1000. << " m\n";
    for (bool alpine : {true, false}) {
        for (double t : {0., 12. * 3600., 175000., 902000., 3900. * 86400.}) {
            auto frame = earthFrame(t, alpine);
            V solar = unit(-positionOf(3, t)), m = moonOffset(t);
            TEST(length(frame.x.Cross(frame.y) - frame.z) < 1.e-10);
            TEST(length(frame.global(frame.local(solar)) - solar) < 1.e-10);
            TEST(std::abs(frame.local(solar).Dot(frame.local(m)) - catalogueRay(solar).Dot(catalogueRay(m))) <
                 1.e-8);
            auto latitude = asin(frame.geographic(frame.y).y) * 180 / pi;
            TEST(std::abs(latitude - (alpine ? 27.26 : 31.)) < 1.e-6);
        }
    }
    Game city;
    auto dayDir = [](Game& game) { return earthFrame(game.earth).local(unit(-positionOf(3, game.earth))); };
    Control fast;
    fast.wait = true;
    TEST(dayDir(city).y > .20);
    advance(city, 12., fast);
    std::cout << "Port, Sun altitude after 12 hours " << asin(dayDir(city).y) * 180. / pi << " degrees\n";
    TEST(catalogueRay(unit(-positionOf(3, 0.))).y < -.38);
    TEST(dayDir(city).y < -.5 && std::abs(city.earth - 43200.) < 1.e-5);
    advance(city, 12., fast);
    TEST(dayDir(city).y > .20);
    auto spectrum = makeSpectrum();
    for (size_t i = 1; i < spectrum.size(); ++i)
        TEST(spectrum[i].logY > spectrum[i - 1].logY);
    int mid = thermalSamples / 2;
    TEST(spectrum[mid].logY == 0. && spectrum[mid].r == 1.f && spectrum[mid].b > .85);
    TEST(spectrum[mid + 57].b == 1.f && spectrum[mid - 57].b < .51f);
    std::cout << "Solar blackbody RGB " << spectrum[mid].r << " " << spectrum[mid].g << " " << spectrum[mid].b
              << "\n";
    // JPL Horizons barycenters relative to Sun, J2000 ecliptic, JD 2466155.0 TDB, AU.
    const V j2000[] = {{-.1727470801769936, -.000085816592460842, -.9680435905953161},
                       {-5.355078071608764, .1161421478671255, -.884211805559076},
                       {25.25531373897815, -.9076430655285203, -15.81449918349905}};
    int index = 0;
    for (int id : {3, 5, 8}) {
        V bary = positionOf(id, -epochOffset);
        if (id == 3)
            bary += moonOffset(-epochOffset) * lunaFraction;
        double rel = length(bary / au - j2000[index]) / length(j2000[index]);
        std::cout << "JPL body " << id << " relative vector error " << rel << "\n";
        TEST(rel < (id == 3 ? .00015 : .0025));
        ++index;
    }
    for (double b : {0., .01, .3, .65, .95}) {
        TEST(std::abs(doppler(b, 1) * doppler(b, -1) - 1) < 1.e-10);
        TEST(std::abs(doppler(b, 1) - sqrt((1 + b) / (1 - b))) < 1.e-10);
        for (int j = 0; j < 21; ++j) {
            V v = forward(j * .16), beta = forward(1.23) * b;
            TEST(length(sourceRay(sourceRay(v, beta), -beta) - v) < 1e-10);
            for (double e : {.02, .51, .995, .9999999}) {
                V src = forward(.57 + .37 * j, .67 * cos(j));
                auto cone = observedCone(src, e, beta);
                for (int n = 0; n < 65; ++n) {
                    V ray = forward(.47 * n, .57 * sin(n));
                    TEST((sourceRay(ray, beta).Dot(src) >= e) == (ray.Dot(cone.axis) >= cone.cosine));
                }
            }
        }
    }
    auto a = tideAt(0), b = tideAt(a.period * .5), c = tideAt(a.period);
    std::cout << "Local period " << a.period / 3600. << " h, range " << a.height - b.height << " m, crest "
              << a.amplitude << " m, speed " << a.speed << " m/s\n";
    TEST(a.period > 100000 && a.period < 120000 && a.height > b.height + 12 && a.amplitude > b.amplitude * 10);
    TEST(std::abs(c.height - a.height) < 1.e-8);
    for (double t : {0., 47., 43200., 992345.}) {
        double delay = nextBreaker(t);
        TEST(delay >= 0 && delay < 1.1 * a.period);
        auto wave = tideAt(t + delay);
        TEST(std::abs(wave.until - 12.) < 1.e-7 && wave.amplitude > 29.);
        TEST(wave.level(0., -6.) < 0 && wave.level(0, wave.centre) > 15.);
    }
    Game testSea = shipAt(1);
    testSea.dock();
    testSea.waitOnShore(a.period / 4.);
    TEST(testSea.proper == 0 && testSea.earth == 0.);
    testSea.satellites[1] = scanTime;
    testSea.waitOnShore(a.period / 2.);
    TEST(std::abs(testSea.ocean().height - b.height) < 1e-7);
    TEST(std::abs(testSea.earth - testSea.proper * testSea.ratio()) < 1e-7);
    Game g = shipAt(0);
    g.command(Command::Pilot);
    g.drive.warp = 4;
    for (int i = 0; i < 5000 && !g.transit(); i++)
        g.step({});
    advance(g, .5);
    TEST(g.transit() && g.system == 0 && g.trips == 0 && g.duration > 0.);
    std::filesystem::path path = "cosmos-roundtrip.sav";
    TEST(g.save(path));
    Game old;
    TEST(old.load(path) && old.transit() && old.duration == g.duration);
    g.command(Command::Drive);
    TEST(g.transit());
    TEST(!g.selectRoute(1));
    for (int i = 0; i < 5000 && g.transit(); i++)
        g.step({});
    TEST(!g.transit() && g.system == 1 && g.trips == 1 && !g.mapped());
    g.command(Command::Satellite);
    advance(g, 4.);
    TEST(!g.mapped());
    TEST(g.save(path));
    TEST(old.load(path));
    advance(old, 14.2);
    TEST(old.mapped() && old.satellites[2] < 0.);
    g.dock();
    g.proper = 48;
    g.earth = 48. * g.ratio();
    g.body.pos = {2, 0, 32};
    g.body.pos.y = g.floorAt(g.body.pos);
    g.step({});
    TEST(g.body.pos.z > 28. && g.swim.wet > .5 && g.swim.v.z < 0.);
    double initialZ = g.body.pos.z;
    advance(g, .75);
    TEST(g.body.pos.z < initialZ - .6 && g.body.pos.z > 0. && g.swim.air < 36.);
    Game droneAtSea = g;
    droneAtSea.body.pos = {2, 0, 32};
    droneAtSea.body.pos.y = droneAtSea.floorAt(droneAtSea.body.pos);
    droneAtSea.command(Command::Drone);
    TEST(droneAtSea.mode == Mode::Drone);
    droneAtSea.step({});
    TEST(droneAtSea.mode == Mode::Drone && droneAtSea.body.pos.z > 0. && droneAtSea.swim.wet > .5);
    droneAtSea.command(Command::Drone);
    droneAtSea.body.pos.z = 32.;
    droneAtSea.step(fast);
    TEST(droneAtSea.body.pos.z < 0.);
    g.command(Command::TideWait);
    TEST(std::abs(g.ocean().until - 12.) < .01);
    Game visitor = g;
    visitor.proper *= .5;
    TEST(std::abs(visitor.ocean().centre - g.ocean().centre) < 1.e-9);
    for (double phase = 0.; phase < a.period; phase += 92.) {
        double restart = 66. + std::round(phase / 92.) * 92.;
        auto left = tideAt(restart - .00001), right = tideAt(restart + .00001);
        for (double z : {0., 50., 420., 1200., 1535.})
            TEST(std::abs(left.level(0., z) - right.level(0., z)) < .002);
    }
    Game snowy;
    snowy.command(Command::Peaks);
    TEST(snowy.site() == 3);
    TEST(snowy.save(path) && old.load(path) && old.alpine);
    const auto& valley = siteScenery(3);
    bool tested = false;
    for (const auto& tree : valley.fir) {
        V p = tree.p;
        if (std::abs(p.x) > 35. || std::abs(p.z) > 60.)
            continue;
        TEST(snowy.floorAt(p) >= p.y + tree.height - .0001);
        V start = p - V(1.2, 0., 0.);
        start.y = snowy.floorAt(start);
        if (std::abs(start.y - p.y) > .27)
            continue;
        snowy.body = {start, pi * .5, 0.};
        Control walk;
        walk.move = 1.;
        advance(snowy, .51, walk);
        TEST(snowy.body.pos.x > start.x + .23);
        TEST(snowy.body.pos.x <= p.x - .24 - .021 * tree.height + .0001);
        double stopped = snowy.bob;
        advance(snowy, .23, walk);
        TEST(snowy.bob == stopped);
        snowy.mode = Mode::Drone;
        snowy.drone = {start + V(0., tree.height + 6., 0.), pi * .5, 0.};
        // A hover start has to spool the motors and pitch over first.
        advance(snowy, .375, walk);
        TEST(snowy.drone.pos.x > start.x && snowy.drone.pos.x < p.x);
        advance(snowy, 1.05, walk);
        TEST(snowy.drone.pos.x > p.x + 1.);
        snowy.mode = Mode::Foot;
        tested = true;
        break;
    }
    TEST(tested);
    int boulders = 0;
    const auto& outcrops = siteScenery(2);
    for (const auto& rock : outcrops.rock)
        if (rock.size.y > 3.) {
            TEST(outcrops.support(rock.p.x, rock.p.z, -100.) > rock.p.y + .48 * rock.size.y);
            ++boulders;
        }
    TEST(boulders > 10);
    std::cout << "Obstacle walk, overflight and " << boulders << " rock centres passed\n";
    snowy.command(Command::Peaks);
    TEST(snowy.site() == 0);
    for (int id = 0; id <= 2; ++id) {
        Game q = shipAt(id);
        q.command(Command::Drive);
        TEST(q.deep());
        Control power;
        power.move = 1.;
        advance(q, .5, power);
        TEST(q.beta() > .04 && q.earth > q.proper);
        TEST(q.save(path) && old.load(path) && old.deep() && old.cruisePos.x == q.cruisePos.x);
    }
    for (int id : {0, 1, 2, 4, 5, 6, 7, 8, moonId}) {
        Game q = shipAt(0);
        TEST(q.targetBody(id));
        q.command(Command::Drive);
        q.command(Command::Pilot);
        Control w;
        w.wait = true;
        for (int j = 0; j < 50000 && q.autoNav; ++j)
            q.step(w);
        double range = length(q.cruisePos - positionOf(id, q.earth)) / bodies[id].radiusKm;
        std::cout << "target " << id << " approach " << range << " radii" << " t " << q.proper << " s\n";
        TEST(q.deep() && !q.autoNav && range >= 1. && range < 5.);
        TEST(q.save(path) && old.load(path) && old.focus == id);
        q.command(Command::Recall);
        for (int j = 0; j < 50000 && q.deep() && q.autoNav; ++j)
            q.step(w);
        if (q.deep())
            std::cout << "return stopped " << length(q.cruisePos - positionOf(3, q.earth)) << " km beta "
                      << q.beta() << " nav " << q.autoNav << " focus " << q.focus << "\n";
        TEST(q.phase == Phase::Space && !q.toGate);
    }
    for (int id : {1, 2}) {
        for (double date : {0., 15043., 543210., 1134444.}) {
            Game q = shipAt(id);
            q.earth = date;
            q.proper = date / q.ratio();
            q.command(Command::Drive);
            q.command(Command::Pilot);
            Control warp;
            warp.wait = true;
            for (int j = 0; j < (id == 1 ? 26000 : 3800) && q.autoNav; ++j)
                q.step(warp);
            double d = length(q.cruisePos);
            double target = id == 1 ? 6.25 * massKm : bodies[11].radiusKm * 3.8;
            std::cout << "System " << id << " epoch " << date << " range / standoff " << d / target << "\n";
            TEST(q.deep() && !q.autoNav && std::abs(d / target - 1.) < .002);
            if (id == 1)
                TEST(std::abs(d - target) < 3. && q.velocity < .125);
            q.command(Command::Recall);
            for (int j = 0; j < (id == 1 ? 26000 : 3800) && q.deep() && q.autoNav; ++j)
                q.step(warp);
            TEST(q.phase == Phase::Space && !q.toGate);
        }
    }
    std::filesystem::remove(path);
    std::cout << "Ephemeris, Doppler, ocean, transit, mapping, cruise and recovery passed\n";
}
