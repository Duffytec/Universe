#include "Hud.h"
#include "Dashboard.h"
#include "Windscreen.h"
#include "RearLens.h"
#include "Kerr.h"
#include "RoadRequest.h"
#include "ShoreRequest.h"
#include "Coast.h"
#include "Wharf.h"
#include "Promenade.h"
#include "Forecourt.h"
#include "Viaduct.h"
#include "Suburbs.h"
#include "Sound.h"
#include "Blueprint.h"
#include <chrono>
#include <thread>
#include <cstdlib>
#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#endif
#include <fstream>
#include <iostream>
#include <iomanip>
#include <sstream>

using namespace tide;
namespace {
constexpr int lastScene = 2242;
void capture(const std::string& name, int w, int h) {
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    std::vector<unsigned char> rgb(w * h * 3);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    std::ofstream out(name + ".ppm", std::ios::binary);
    out << "P6\n" << w << " " << h << "\n255\n";
    for (int y = h - 1; y >= 0; --y)
        out.write((char*)rgb.data() + y * w * 3, w * 3);
    if (!out)
        throw std::runtime_error("Cannot write screenshot");
}
// Frame the actual shoreline, moving water, local optics and the same
// articulated suit as play. The presentation has no access to the save.
Pilot shoreView(Game& g, double seconds, double aspect) {
    double t = seconds;
    g.stage = 1;
    g.proper = 40.6 + t * .37;
    g.earth = g.proper * g.ratio();
    g.thirdPerson = true;
    g.body.pos = {6., 0., -7.};
    g.body.pos.y = g.floorAt(g.body.pos);
    g.body.yaw = pi + .36 + .021 * sin(t * .335);
    double yaw = pi - .252 + .032 * sin(t * .051);
    double pitch = .336 + .013 * cos(.089 * t);
    V z = forward(yaw, pitch), x = right(yaw), y = x.Cross(z);
    // Hold the figure below and slightly to one side of the ring, across
    // 4:3 and ultrawide windows. The optical axis stays above the horizon.
    double distance = 5.25 + .47 * sin(t * .079);
    double offset = std::clamp(.242 * aspect, .406, .581);
    V eye = g.body.pos + V(0., .99, 0.) - (z + x * offset - y * .405) * distance;
    return {eye, yaw, pitch};
}
// Compare close maps to the existing outdoor views at the same positions.
constexpr int firstStreetMap = 1285;
static constexpr struct {
    int view;
    double zoom;
} planViews[] = {{1279, 1.24}, {1280, 3.82}, {1281, 2.69}, {1263, 1.52}, {1263, 6.32}, {1249, 1.399},
                 {1249, 3.59}, {1249, 8.92}, {1255, 1.2},  {1258, 2.09}, {1260, 1.36}, {1262, 1.28}};
constexpr int endStreetMap = firstStreetMap + int(std::size(planViews));
static_assert(endStreetMap <= lastScene + 1);
constexpr bool isStreetMap(int n) {
    return (n >= firstStreetMap && n < endStreetMap) || n == 1370 || n == 1371;
}
void streetMapView(Display& ui, const Game& g, int n) {
    ui.title = ui.practiceOpen = false;
    ui.keyFocus = ui.trial = ui.map = true;
    ui.exercise = int(Exercise::Backstreet);
    ui.resetView(g);
    ui.alternate = true;
    ui.flatMap = false;
    ui.zoom = n == 1370 ? 1.55 : n == 1371 ? 3.5 : planViews[n - firstStreetMap].zoom;
}
constexpr int firstTour = endStreetMap;
constexpr struct {
    const char* city;
    unsigned seed;
    StreetTour::Ride mode;
    int light;
    double yaw = 0., pitch = 0.;
    bool overhead = false;
} tourScenes[] = {{"Shanghai", 27, StreetTour::Walk, 0},
                  {"Shanghai", 27, StreetTour::Drive, 0},
                  {"Shanghai", 27, StreetTour::Fly, 0, 0., 0., true},
                  {"Shanghai", 27, StreetTour::Fly, 4, 0., 0., true},
                  {"Paris", 66, StreetTour::Walk, 0},
                  {"Lima", 393, StreetTour::Fly, 2},
                  {"Nairobi", 245, StreetTour::Drive, 0},
                  {"Cairo", 151, StreetTour::Walk, 3},
                  {"Suzhou", 159, StreetTour::Fly, 1},
                  {"New York", 354, StreetTour::Walk, 0},
                  {"Quito", 27, StreetTour::Fly, 2},
                  {"Lisbon", 668, StreetTour::Walk, 1},
                  {"Dispur", 15, StreetTour::Fly, 0},
                  {"Tokyo", 55, StreetTour::Drive, 4},
                  {"Bangkok", 101, StreetTour::Fly, 3},
                  {"London", 331, StreetTour::Walk, 0},
                  {"Shanghai", 27, StreetTour::Fly, 0, 0.62, 0.633},
                  {"Shanghai", 27, StreetTour::Fly, 3, 1.83, 0.699},
                  {"Shanghai", 27, StreetTour::Fly, 4, 0.62, 0.633},
                  {"Tokyo", 55, StreetTour::Fly, 2, -0.64, 0.692},
                  {"New York", 354, StreetTour::Fly, 2, 0.347, 0.615},
                  {"Chicago", 38, StreetTour::Fly, 1, -2.19, 0.621},
                  {"London", 331, StreetTour::Fly, 0, 0.537, 0.551},
                  {"Bangkok", 101, StreetTour::Fly, 0, 1.2, 0.707},
                  {"Hong Kong", 54, StreetTour::Fly, 0, 0.38, 0.71},
                  {"Chongqing", 224, StreetTour::Fly, 2, -0.68, 0.51},
                  {"Cairo", 151, StreetTour::Fly, 0, 0.577, 0.559},
                  {"Paris", 66, StreetTour::Fly, 2, -0.42, 0.619},
                  {"Shanghai", 27, StreetTour::Walk, 0, 0.733, 0.285},
                  {"Shanghai", 27, StreetTour::Walk, 4, 0.733, 0.285},
                  {"New York", 354, StreetTour::Walk, 0, 0.89, 0.361},
                  {"Tokyo", 55, StreetTour::Walk, 1, -0.375, 0.299},
                  {"Shanghai", 25, StreetTour::Walk, 0, -.30, .213},
                  {"Shanghai", 25, StreetTour::Walk, 4, -.30, .213},
                  {"Chongqing", 86, StreetTour::Walk, 0, -.25, .19},
                  {"Hong Kong", 9, StreetTour::Walk, 0, -.23, .391},
                  {"Hong Kong", 19, StreetTour::Walk, 0, -.18, .213},
                  {"New York", 1, StreetTour::Walk, 0, -.48, .13},
                  {"New York", 45, StreetTour::Walk, 3, -.21, .241},
                  {"Paris", 69, StreetTour::Walk, 0, .35, .158},
                  {"Shanghai", 27, StreetTour::Fly, 0},
                  {"Shanghai", 27, StreetTour::Fly, 4},
                  {"New York", 354, StreetTour::Fly, 2},
                  {"Chongqing", 224, StreetTour::Fly, 2},
                  {"Tokyo", 55, StreetTour::Fly, 2},
                  {"Paris", 66, StreetTour::Fly, 2},
                  {"Cairo", 151, StreetTour::Fly, 0},
                  {"Hong Kong", 54, StreetTour::Fly, 0},
                  {"Chicago", 38, StreetTour::Fly, 1},
                  {"London", 331, StreetTour::Fly, 0},
                  {"Shanghai", 25, StreetTour::Fly, 0},
                  {"Suzhou", 159, StreetTour::Fly, 1},
                  {"Bangkok", 101, StreetTour::Fly, 0},
                  {"Lisbon", 668, StreetTour::Fly, 0},
                  {"Shanghai", 28, StreetTour::Fly, 0},
                  {"Hong Kong", 19, StreetTour::Fly, 0}};
constexpr int endTour = firstTour + int(std::size(tourScenes));
static_assert(endTour <= lastScene + 1);
void tourScene(Display& ui, Game& g, int n) {
    if (n >= 1378 && n <= 1385) {
        static constexpr const char* pairs[][2] = {
            {"Shanghai", ""},   {"Shanghai", "Suzhou"},  {"Stans", "Altdorf"},    {"Bozeman", "Cody"},
            {"Tokyo", "Osaka"}, {"Hong Kong", "London"}, {"Shanghai", "Beijing"}, {"Rotterdam", "Amsterdam"}};
        int i = n - 1378;
        g = Game{};
        ui.title = ui.roaming = ui.keyFocus = true;
        ui.trial = ui.practiceOpen = ui.map = false;
        ui.tour = {};
        ui.journey = {};
        if (!ui.tour.select(matchPlace(pairs[i][0]).at(0), 27))
            throw std::runtime_error("Missing departure city");
        ui.tour.ride = StreetTour::Drive;
        ui.tour.start(g);
        auto& trip = ui.journey;
        ui.search = i == 0;
        if (ui.search) {
            ui.query.clear();
            trip.choose = true;
            trip.nearby = ui.tour.nearbyGoals(&trip.estimate);
        } else {
            trip.target = matchPlace(pairs[i][1]).at(0);
            trip.plan = planRoad(g.car.pos, forward(g.car.yaw), townSites().at(trip.target).pos, false);
            trip.chart = RouteChart::survey(trip.plan);
        }
        return;
    }
    if (n >= 1372 && n <= 1377) {
        int id = n - 1372;
        g = Game{};
        ui.title = ui.roaming = ui.keyFocus = true;
        ui.trial = ui.practiceOpen = ui.map = false;
        ui.tour = {};
        if (!ui.tour.select(matchPlace(id < 4 ? "Shanghai" : "Chongqing").at(0), 27) ||
            !ui.tour.selectPark(id < 4 ? 112u : 55u))
            throw std::runtime_error("No park destination");
        ui.tour.ride = id == 1 ? StreetTour::Drive : id == 2 || id == 5 ? StreetTour::Fly : StreetTour::Walk;
        ui.tour.light = id == 3 ? 4 : 0;
        ui.tour.start(g);
        return;
    }
    if (n < firstTour || n >= endTour)
        return;
    const auto& scene = tourScenes[n - firstTour];
    g = Game{};
    ui.title = ui.roaming = ui.keyFocus = true;
    ui.trial = ui.practiceOpen = ui.map = false;
    if (!ui.tour.select(matchPlace(scene.city).at(0), scene.seed))
        throw std::runtime_error("No tour destination");
    ui.tour.ride = scene.mode;
    ui.tour.light = scene.light;
    // Earlier capture directions are offsets from the intersection view.
    ui.tour.overhead = scene.mode == StreetTour::Fly && (scene.pitch != 0. || scene.overhead);
    ui.tour.start(g);
    if (scene.yaw != 0. || scene.pitch != 0.)
        ui.tour.turn(g, scene.yaw, scene.pitch);
    if (n == firstTour + 4 || n == firstTour + 15) {
        ui.search = true;
        ui.query = n == firstTour + 4 ? "Shang" : "Lon";
    }
}
RoadPlan projectedTrip(const Game& g, int n) {
    V start = g.car.pos, axis = forward(g.car.yaw);
    if (n == 1987 || n == 1988 || n == 1992)
        return localRoad({start, start + axis * 83.}, false);
    if (n == 1989 || n == 1990 || n == 1993) {
        V p = start + axis * (n == 1993 ? 14.9 : 34.9);
        return pinnedRoad({start, p}, p, true);
    }
    if (n == 1991)
        return garageCruise(g);
    V target = start + axis * (n == 1983 || n == 1985 ? 52. : 51.) + right(g.car.yaw) * (n % 2 ? 106. : -99.);
    auto planned = pinStreet(start, axis, target);
    if (planned.active())
        return planned;
    return planRoad(start, axis, {}, true);
}
Game scene(int n) {
    if (isStreetMap(n))
        n = n >= 1370 ? 1362 : planViews[n - firstStreetMap].view;
    Game g;
    g.proper = 23;
    g.earth = 23;
    g.toastTime = 0;
    if (n >= 2233 && n <= 2242) {
        int i = n - 2233;
        g = scene(i == 3 ? 1976 : i == 4 ? 1978 : i == 6 ? 1974 : i == 7 ? 1975 : i == 8 ? 1982 : 1967);
        RearLens lens(g);
        int sign = (i == 1 || i == 4 || i == 6 || i == 8) ? 1 : -1;
        double gap = i == 2 ? 1.773 : i == 5 ? .91 : i == 8 ? .241 : .49;
        auto place = [&](double x, double z, double yaw = 0.) {
            V p = g.car.pos + forward(g.car.yaw) * z + right(g.car.yaw) * x;
            auto car = bayMotor(p, g.car.yaw + yaw, {0., 1., 0.}, 3);
            g.traffic.fleet.rest.push_back({car, {}});
        };
        g.wheelAngle = sign * (i == 2 ? .11 : -.465);
        if (i == 9)
            place(.24, lens.length + 3., .117);
        else
            place(sign * (lens.halfWidth + gap + 1.025), i == 5 ? -1.831 : lens.length - 1.41,
                  i == 4 ? .061 : .0);
        return g;
    }
    if (n >= 2221 && n <= 2232) {
        int angle = n - 2221;
        g = scene(angle >= 9 ? 925 : 919);
        g.earth = g.proper = std::fmod(g.earth + 86400. + 3600. * (-7.22 + 4.6 * (angle % 3)), 86400.);
        if (angle < 9) {
            g.drone.pos.y += angle < 3 ? 0. : angle < 6 ? 240. : -120.;
            g.drone.yaw += angle < 3 ? 0. : angle < 6 ? 2.4 : 4.7;
            g.drone.pitch = angle < 3 ? -.386 : angle < 6 ? -.244 : -.152;
            g.quad.start(g.drone);
        } else
            g.body.pitch = .016;
        return g;
    }
    if (n >= 2218 && n <= 2220) {
        g = scene(2204);
        auto& car = g.traffic.fleet.rest.back().car;
        car.pos = g.car.pos + forward(g.car.yaw) * (n == 2220 ? 9.5 : 16.);
        car.pos.y = g.floorAt(car.pos);
        if (n == 2219)
            car.yaw += pi;
        g.lamps = n == 2220 ? Game::Lamps::Dipped : Game::Lamps::Main;
        return g;
    }
    if (n >= 2198 && n <= 2217) {
        int i = n - 2198;
        if (i < 12) {
            startExercise(g, i == 11 ? Exercise::Pass : Exercise::Lakes);
            g.earth = g.proper =
                std::fmod(86400. + (22.69 - 7.5 - geography(g.car.pos).lon * 12. / pi) * 3600., 86400.);
            g.traffic = {};
            g.velocity = 21.;
            g.lamps = i == 0                         ? Game::Lamps::Marker
                      : i == 1 || i == 7             ? Game::Lamps::Dipped
                      : (i >= 2 && i <= 4) || i == 8 ? Game::Lamps::Main
                                                     : Game::Lamps::Adaptive;
            if (i == 3 || i == 4)
                g.wheelAngle = i == 3 ? .27 : -.27;
            if (i == 6 || i == 9) {
                V p = g.car.pos + forward(g.car.yaw) * 25.;
                p.y = g.floorAt(p);
                g.traffic.fleet.rest.push_back({bayMotor(p, g.car.yaw, {0., 1., 0.}, 3), {}});
            }
            if (i == 10)
                g.rain.set(Rain::Shower, true);
            g.thirdPerson = i < 7 || i == 10;
            g.tiltSurface = g.thirdPerson ? -.127 : -.03;
        } else {
            g = scene(i >= 18 ? 1564 : 1566);
            if (i == 13 || i == 14 || i == 16)
                g.lamps = Game::Lamps::Main;
            if (i == 15 || i == 16 || i == 19)
                g.rain.set(Rain::Shower, true);
            if (i == 17)
                g.lamps = Game::Lamps::Marker;
            g.thirdPerson = i != 14 && i != 16;
            if (!g.thirdPerson)
                g.tiltSurface = -.038;
            g.velocity = 18.;
        }
        g.toastTime = 0.;
        return g;
    }
    if (n >= 2189 && n <= 2197)
        return scene(1796);
    if (n >= 2181 && n <= 2188) {
        g = scene(n == 2184 ? 1648 : 1564);
        g.kit.close();
        g.setFreeDrive(true);
        if (n == 2184 && g.mode != Mode::Drone)
            g.switchSeat(false, false, nullptr);
        if (n == 2185)
            g.switchSeat(false, true, nullptr);
        return g;
    }
    if (n >= 2165 && n <= 2180) {
        constexpr int drives[] = {1564, 1566, 1867, 1868, 1987, 1988, 1983, 1984,
                                  1893, 1899, 1903, 1935, 1836, 1837, 1987, 1987};
        g = scene(drives[n - 2165]);
        g.kit.close();
        if (n == 2179 || n == 2180)
            g.wheelAngle = (n == 2179 ? .238 : -.234);
        if (n == 2178)
            g.thirdPerson = true;
        g.toastTime = 0.;
        return g;
    }
    if (n >= 2000 && n <= 2012) {
        const int kind = n - 2000;
        g = scene(1891 + kind);
        // An overtaking car just behind the rear quarter, often outside
        // even the wide rear camera. Exclude other test traffic.
        auto skin = g.traffic.fleet.current;
        g.traffic = {};
        g.traffic.fleet.current = skin;
        V f = forward(g.car.yaw);
        for (int side : {-1, 1}) {
            auto p = g.car.pos - f * (side < 0 ? 3.2 : 14.21) + right(g.car.yaw) * (3.28 * side);
            g.traffic.fleet.rest.push_back(
                {bayMotor(p, g.car.yaw, {0., 1., 0.}, 3), {}, f * (g.velocity + 8.5)});
        }
        g.motion.signals.toggle(kind % 2 ? 1 : -1);
        g.panSurface = .44;
        g.tiltSurface = .119;
        g.proper += 1. + .11 * kind;
        return g;
    }
    if (n >= 1994 && n <= 1999) {
        g = scene(n == 1994   ? 1987
                  : n == 1995 ? 1988
                  : n == 1996 ? 1984
                  : n == 1997 ? 1986
                  : n == 1998 ? 1983
                              : 1988);
        g.velocity = n == 1996 ? 18.8 : n == 1997 ? 0. : 4.;
        if (n == 1997)
            g.earth = std::floor(g.earth / 48.) * 48. + 31.;
        if (n == 1999)
            g.kit.mode = FieldKit::Colour;
        return g;
    }
    if (n >= 1983 && n <= 1993) {
        g = scene(n == 1985 || n == 1986 ? 1566 : n == 1991 ? 1893 : 1564);
        g.thirdPerson = n != 1984 && n != 1986 && n != 1988 && n != 1990 && n != 1991;
        if (!g.thirdPerson)
            g.tiltSurface = -.04;
        if (n == 1985 || n == 1986 || n == 1990 || n == 1992)
            g.rain.set(Rain::Shower, true);
        if (n == 1987 || n == 1988) {
            V p = g.car.pos + forward(g.car.yaw) * 10.42;
            g.traffic.fleet.rest.push_back({bayMotor(p, g.car.yaw, {0., 1., 0.}, 3), {}});
        }
        if (n == 1993)
            g.tiltSurface = -.47;
        g.toastTime = 0.;
        return g;
    }
    if (n >= 1967 && n <= 1982) {
        int i = n - 1967;
        g = scene(i == 9    ? 1903
                  : i == 10 ? 1901
                  : i == 11 ? 1902
                  : i == 12 ? 1891
                  : i == 13 ? 1892
                  : i == 14 ? 1897
                            : 1893);
        g.kit.park();
        g.velocity = -1.75;
        g.wheelAngle = i == 1 ? .394 : i == 2 ? -.394 : i == 9 || i == 11 ? .473 : 0.;
        if (i == 6 || i == 7)
            g.earth = scene(1566).earth;
        if (i == 7)
            g.kit.mode = FieldKit::LowLight;
        if (i == 8)
            g.kit.mode = FieldKit::Depth;
        if ((i >= 3 && i <= 8) || i == 15) {
            double gap = i == 4 ? .66 : i == 5 ? 4.16 : i == 15 ? .293 : 1.69;
            V p = g.car.pos - forward(g.car.yaw) * (RearLens(g).length + gap + 2.384) +
                  right(g.car.yaw) * (i == 4 ? -.79 : .322);
            auto test = bayMotor(p, g.car.yaw, {0., 1., 0.}, 3);
            test.skin.finish = {.685, .831, .789};
            g.traffic.fleet.rest.push_back({test, {}});
        }
        return g;
    }
    if (n >= 1959 && n <= 1966) {
        int i = n - 1959;
        g = scene(i == 5 ? 1918 : 1904);
        g.wheelAngle = (i == 1 || i == 3 ? 1 : i == 2 || i == 4 ? -1 : 0) * (i >= 3 ? .445 : .142);
        g.motion.roll = -g.wheelAngle * .47;
        g.velocity = i == 6 ? 0. : 9.;
        if (i == 6)
            g.panSurface = .328;
        if (i == 7)
            g.tiltSurface = -.362;
        return g;
    }
    if (n >= 2156 && n <= 2164) {
        static constexpr int rigs[] = {1831, 1832, 1833, 1834, 1835, 1836, 1837, 1831, 1832};
        g = scene(rigs[n - 2156]);
        g.kit.spin(82000 + n);
        if (g.mode == Mode::Drone) {
            g.kit.distance = 157.;
            g.kit.tilt = 1.17;
        }
        if (n == 2158) {
            g.kit.tilt = .37;
            g.kit.yaw = 1.81;
        }
        if (n >= 2163)
            g.rain.set(Rain::Shower, true);
        return g;
    }
    if (n >= 2078 && n < 2156) {
        const int i = n - 2078, pose = i / 13;
        g = scene(1891 + i % 13);
        g.rain.set(Rain::Shower, true);
        auto& b = g.rain.blades;
        static constexpr double position[] = {.121, .227, .382, .747, .335, .249};
        b.elapsed = b.span * position[pose];
        if (pose == 4)
            g.panSurface = -1.18;
        if (pose == 5)
            g.panSurface = .718;
        return g;
    }
    if (n >= 2013 && n < 2078) {
        int i = n - 2013;
        g = scene(1891 + i % 13);
        static constexpr double steering[] = {0., .039, -.054, .247, -.61};
        g.wheelAngle = steering[i / 13];
        return g;
    }
    if (n >= 1933 && n <= 1958) {
        int k = (n - 1933) % MotorSkin::Bike;
        g = scene(1891 + k);
        double s = n < 1946 ? -1. : 1.;
        V p =
            g.car.pos - forward(g.car.yaw) * (g.roadSkin().size().z * .5 + 6.7) + right(g.car.yaw) * (s * 2.62);
        auto test = bayMotor(p, g.car.yaw, {0., 1., 0.}, 3);
        test.skin.finish = {.985, .054, .028};
        g.traffic.fleet.rest.push_back({test, {}});
        return g;
    }
    if (n >= 1919 && n <= 1932) {
        g = scene(1893 + (n - 1919) % 7);
        g.wheelAngle = n < 1926 ? .119 : -.191;
        g.velocity = n < 1926 ? 73. / 3.6 : -19. / 3.6;
        g.motion.lateral = 0.;
        return g;
    }
    if (n >= 1891 && n <= 1918) {
        int k = (n - 1891) % MotorSkin::Count;
        startExercise(g, n > 1904 ? Exercise::AvenueNight : Exercise::AvenueDay);
        g.setFreeDrive(true);
        if (auto problem = g.chooseRide(k))
            throw std::runtime_error(problem);
        g.thirdPerson = false;
        RoadPilot pilot;
        auto road = garageCruise(g);
        if (!road.active())
            road = planRoad(g.car.pos, forward(g.car.yaw), g.car.pos, true);
        if (pilot.engage(g, road))
            for (int i = 0; i < 431; ++i)
                g.step(pilot.update(g, road));
        g.toastTime = 0.;
        return g;
    }
    if (n >= 1879 && n <= 1890) {
        int i = (n - 1879) % 5;
        startExercise(g, Exercise(int(Exercise::RainDrive) + i));
        if (n == 1883) {
            ScoutPilot camera;
            if (auto problem = camera.film(g))
                throw std::runtime_error(problem);
            for (int k = 0; k < 490; ++k)
                camera.alongside(g, {});
        }
        if (n == 1889 || n == 1890) {
            g.rain.set(Rain::Shower, true);
            g.thirdPerson = n == 1889;
            auto road = garageCruise(g);
            if (!road.active())
                road = planRoad(g.car.pos, forward(g.car.yaw), g.car.pos, true);
            RoadPilot pilot;
            pilot.engage(g, road);
            for (int k = 0; k < (n == 1889 ? 575 : 503); ++k)
                g.step(pilot.update(g, road));
        }
        g.toastTime = 0.;
        return g;
    }
    if (n >= 1867 && n <= 1878) {
        const int index = n - 1867;
        constexpr int views[] = {1564, 1566, 1564, 1566, 1579, 1407, 0, 1419, 1564, 1566, 1865, 1668};
        g = scene(views[index]);
        g.rain.set(index == 4 || index == 8   ? Rain::Clearing
                   : index == 5 || index == 9 ? Rain::Drizzle
                                              : Rain::Shower,
                   true);
        if (index == 2 || index == 3)
            g.thirdPerson = false;
        g.toastTime = 0.;
        return g;
    }
    if (n >= 1859 && n <= 1866) {
        startExercise(g, n == 1860   ? Exercise::Lakes
                         : n == 1861 ? Exercise::AvenueDay
                         : n == 1862 ? Exercise::AvenueNight
                         : n == 1865 ? Exercise::AvenueWest
                         : n == 1866 ? Exercise::Pass
                                     : Exercise::Drive);
        g.setFreeDrive(true);
        auto road = garageCruise(g);
        if (!road.active())
            road = planRoad(g.car.pos, forward(g.car.yaw), g.car.pos, true);
        RoadPilot pilot;
        ScoutPilot camera;
        if (!pilot.engage(g, road))
            throw std::runtime_error("camera road");
        if (auto message = camera.film(g))
            throw std::runtime_error(message);
        if (n == 1861 || n == 1865)
            camera.orbit(.66, .031);
        if (n == 1866)
            camera.orbit(-1.56, .28);
        for (int i = 0; i < (n == 1859 ? 69 : 1240); ++i)
            camera.alongside(g, pilot.update(g, road));
        if (!g.paired())
            throw std::runtime_error(g.message);
        if (n == 1862)
            g.kit.mode = FieldKit::LowLight;
        if (n == 1863)
            g.kit.mode = FieldKit::Depth;
        if (n == 1864)
            g.kit.trail(94938, 3, g.drone.pos.y - g.car.pos.y);
        g.toastTime = 0.;
        return g;
    }
    if (n >= 1850 && n <= 1858) {
        startExercise(g, Exercise(int(Exercise::CourierYard) + std::max(0, n - 1854)));
        g.toastTime = 0.;
        auto& a = g.relay;
        if (n == 1851)
            a.set(Relay::Route);
        if (n >= 1852 && n <= 1854) {
            a.set(Relay::Learn);
            a.chase = n == 1853;
            for (int i = 0; i < 1376; ++i)
                a.step(.25);
            if (n == 1854)
                a.set(Relay::Evaluate);
        }
        if (n == 1855 || n == 1856)
            g.kit.trail(98701 + n, n == 1856 ? 3 : 1,
                        g.mode == Mode::Drone ? g.drone.pos.y - g.body.pos.y : 0.);
        if (n < 1855)
            for (int i = 0; i < 139; ++i)
                g.step({});
        return g;
    }
    if (n >= 1845 && n <= 1849) {
        startSurvey(g, n == 1845 ? 0 : n == 1849 ? 5 : 1, true);
        g.freeDrive = true;
        if (auto* error = g.chooseRide(3, {.73, .372, .095}))
            throw std::runtime_error(error);
        g.toastTime = 0.;
        return g;
    }
    if (n >= 1839 && n <= 1844) {
        if (n <= 1840) {
            equipTrial(g);
            for (double x : {-3., 3.}) {
                g.body = {{x, 0., 20.}, 0., -.14};
                Order a;
                a.product = Rover;
                if (!g.print(a))
                    throw std::runtime_error(g.message);
                if (x > 0.)
                    continue;
                a.product = Collector;
                a.socket = Roof;
                a.parent = 1;
                if (!g.print(a))
                    throw std::runtime_error(g.message);
            }
            g.body = {{0., 0., 23.}, 0., -.107};
            g.thirdPerson = false;
        } else if (n == 1844) {
            equipTrial(g);
            g.enterPeaks();
            V look = unit(g.car.pos + V{0., .98, 0.} - g.eye());
            g.body.yaw = azimuth(look);
            g.body.pitch = asin(look.y);
            g.thirdPerson = false;
        } else {
            startExercise(g, Exercise::RedRover);
            g.command(Command::Car);
            g.thirdPerson = false;
            V look = unit(g.work.pieces.front().p - g.eye());
            g.body.yaw = azimuth(look);
            g.body.pitch = asin(look.y);
            g.setFreeDrive(true);
            if (n == 1843)
                g.kit.survey(87003);
        }
        g.toastTime = 0.;
        return g;
    }
    if (n == 1838) {
        g = scene(1831);
        g.kit.cycle(false);
        g.kit.zoom = .75;
        return g;
    }
    if (n >= 1831 && n <= 1837) {
        bool drone = n == 1834 || n == 1835;
        if (n == 1836)
            startExercise(g, Exercise::RedRover);
        else if (n == 1837)
            startExercise(g, Exercise::Rover);
        else
            startExercise(g, drone ? Exercise::AvenueFlight : Exercise::AvenueDay);
        g.setFreeDrive(true);
        if (n <= 1833)
            if (auto note = g.chooseRide(MotorSkin::Inspection))
                throw std::runtime_error(note);
        g.kit.trail(71000 + n, drone ? 3 : 1);
        g.kit.trueColour = n == 1832 || n == 1835 || n == 1837;
        if (n == 1833) {
            g.kit.yaw = 1.137;
            g.kit.tilt = .35;
            g.kit.distance = 31.;
        }
        if (drone) {
            g.kit.distance = 168.;
            g.kit.tilt = n == 1834 ? 1.43 : .81;
        }
        g.toastTime = 0.;
        return g;
    }
    if (n >= 1828 && n <= 1830) {
        if (n == 1828)
            startExercise(g, Exercise::AvenueDay);
        else
            g.enterPeaks();
        g.setFreeDrive(true);
        if (auto note = g.chooseRide(MotorSkin::Plant))
            throw std::runtime_error(note);
        Control keys;
        keys.direct = true;
        keys.strafe = 1.;
        keys.lowRange = true;
        for (int i = 0; i < 620; ++i) {
            if (i >= 270) {
                keys.strafe = .03;
                keys.move = 1.;
            }
            g.step(keys);
        }
        g.tiltSurface = n == 1829 ? -.483 : -.293;
        g.distanceFactor = n == 1830 ? 1.45 : .964;
        g.panSurface = n == 1829 ? -.21 : .279;
        g.thirdPerson = true;
        g.toastTime = 0.;
        return g;
    }
    if (n >= 1824 && n <= 1827) {
        startExercise(g, Exercise::AvenueDay);
        g.setFreeDrive(true);
        if (auto note = g.chooseRide(MotorSkin::Plant))
            throw std::runtime_error(note);
        Control cmd;
        cmd.direct = true;
        cmd.strafe = n == 1825 ? 1. : n == 1826 ? -.61 : 0.;
        cmd.move = n == 1827 ? 1. : 0.;
        for (int k = 0; k < (n == 1824 ? 0 : 169); ++k)
            g.step(cmd);
        g.panSurface = n == 1824 ? 1.47 : n == 1825 ? 2.22 : n == 1826 ? -1.27 : .65;
        g.tiltSurface = .134;
        g.distanceFactor = .651;
        g.toastTime = 0.;
        g.thirdPerson = true;
        return g;
    }
    if (n >= 1814 && n <= 1823) {
        startExercise(g, n >= 1822 ? Exercise::AvenueNight : Exercise::AvenueDay);
        g.setFreeDrive(true);
        int type = n < 1816 ? MotorSkin::Shuttle : n < 1818 ? MotorSkin::Flatbed : MotorSkin::Inspection;
        if (auto reason = g.chooseRide(type))
            throw std::runtime_error(reason);
        g.thirdPerson = true;
        g.panSurface = type == MotorSkin::Shuttle ? 2.04 : 2.247;
        g.tiltSurface = .159;
        g.distanceFactor = type == MotorSkin::Shuttle ? .846 : .673;
        g.toastTime = 0.;
        if (n == 1815 || n == 1817) {
            g.motion.initialized = true;
            g.wheelAngle = .377;
            for (int i = 0; i < 4; ++i) {
                g.motion.tyres[i].steer = i == 0 ? .343 : i == 1 ? .413 : 0.;
                g.motion.tyres[i].spin = .91 + i * .15;
            }
        }
        if (n == 1819) {
            g.thirdPerson = false;
            g.panSurface = g.tiltSurface = 0.;
        }
        if (n >= 1820 && n != 1822) {
            g.kit.mount = 1;
            g.kit.mode = n == 1820 ? FieldKit::Sweep : n == 1821 ? FieldKit::Colour : FieldKit::LowLight;
        }
        if (n == 1822)
            g.panSurface = -.627;
        return g;
    }
    if (n >= 1796 && n <= 1813) {
        if (n == 1813)
            return g;
        equipTrial(g);
        g.setFreeDrive(true);
        return g;
    }
    if (n >= 1787 && n <= 1795) {
        const int views[] = {1635, 1637, 1662, 1730, 1735, 1564, 1566, 1407, 0};
        return scene(views[n - 1787]);
    }
    if (n >= 1776 && n <= 1786) {
        g = scene(n == 1785 ? 1763 : (n <= 1779 || n == 1786) ? 1762 : 1765);
        g.marsSurvey = n == 1776 ? -1. : n == 1777 ? scanTime * .35 : scanTime;
        if (n == 1785) {
            g.external = false;
            g.lookDown = true;
        }
        return g;
    }
    if (n >= 1762 && n <= 1775) {
        int slot = n < 1767 ? n - 1762 : n <= 1771 ? 3 : n == 1772 ? 4 : n == 1773 ? 0 : 1;
        startExercise(g, Exercise(int(Exercise::MarsOrbit) + slot));
        if (n == 1767) {
            g.thirdPerson = false;
            g.tiltSurface = 0.;
            g.panSurface = 0.;
        }
        if (n == 1768 || n == 1769 || n == 1770 || n == 1771) {
            g.command(Command::Car);
            g.earth = g.proper = n == 1768 ? 35800. : n == 1769 ? 87100. : n == 1770 ? 55500. : 15000.;
            g.body.yaw = n == 1770 ? azimuth(g.localLight()) : 1.8326;
            g.body.pitch = .12;
        }
        if (n == 1772) {
            g.earth = g.proper = 14800.;
            g.body.yaw = azimuth(g.localLight()) - .16;
        }
        if (n == 1773)
            g.descendRock();
        if (n == 1774)
            g.external = false;
        if (n == 1775) {
            g.luna.skirt = 0.;
            g.luna.inflate = false;
            g.zoomShip = 1.;
        }
        g.toastTime = 0.;
        return g;
    }
    if (n >= 1756 && n <= 1761) {
        g = scene(n == 1756 ? 651 : n == 1757 ? 676 : n == 1758 ? 647 : 654);
        if (n >= 1759) {
            double lat = n == 1759 ? .829 : n == 1760 ? -.524 : pi * .5;
            g.cruisePos = V(cos(lat), sin(lat), 0.) * (9. * massKm);
            g.centreShadow();
        }
        g.drive.warp = 4;
        g.toastTime = 0.;
        return g;
    }
    if (n >= 1749 && n <= 1755) {
        startExercise(g, Exercise(int(Exercise::RelayDrive) + (n - 1749) % 5));
        g.toastTime = 0.;
        if (n == 1753)
            g.kit.survey(90215);
        return g;
    }
    if (n >= 1740 && n <= 1748) {
        const int poses[] = {1635, 1564, 1730, 1652, 1657, 1643, 1661, 1566, 1659};
        return scene(poses[n - 1740]);
    }
    if (n >= 1730 && n <= 1739) {
        if (n < 1735)
            g = scene(1635);
        else
            g = scene(n == 1739 ? 1566 : 1564);
        g.setFreeDrive(true);
        g.mode = Mode::Drone;
        auto& t = g.traffic;
        g.drone.pos = g.body.pos;
        t.neighbourhood(0., g.earth, g.drone.pos, g.body.pos, g.car.pos, {}, g.car.yaw, {});
        int id = 3;
        if (n >= 1735) {
            double best = 315.;
            for (int k = Traffic::count; k < t.localEnd(); ++k) {
                double d = flat(g.car.pos, t.pose(k).pos);
                if (d < best && t.available(k)) {
                    best = d;
                    id = k;
                }
            }
            if (id == 3)
                throw std::runtime_error("no street flight");
        }
        auto a = t.vehicle(id);
        auto p = a.centre();
        auto eye = p - forward(a.yaw) * 18. + V(0., n < 1735 ? 12. : 34., 0.);
        g.drone = {eye, a.yaw, atan2(p.y - eye.y, 18.)};
        g.quad.start(g.drone);
        g.thirdPerson = false;
        g.toastTime = 0.;
        return g;
    }
    if (n >= 1725 && n <= 1729) {
        g = scene(n < 1727 ? 1657 : n < 1729 ? 1659 : 1635);
        g.kit.survey(9000 + n);
        g.kit.yaw = 0.;
        g.kit.tilt = .94;
        g.kit.distance = n == 1729 ? 28. : 49.;
        if (n == 1726 || n == 1728) {
            g.kit.close();
            g.kit.mode = FieldKit::Depth;
            g.kit.mount = 1;
        }
        return g;
    }
    if (n >= 1719 && n <= 1724) {
        g = scene(n == 1723 ? 1566 : 1564);
        g.velocity = 21.;
        for (int i = 0; i < (n == 1719 ? 53 : n == 1720 ? 93 : 139); ++i) {
            Control c;
            c.direct = true;
            c.strafe = i < 42 ? .94 : i < 80 && n != 1722 ? -1. : 0.;
            c.handbrake = i >= 14 && i < 42;
            g.step(c);
        }
        g.tiltSurface = n == 1719 ? -.12 : -.45;
        g.panSurface = n == 1720 ? -.86 : n == 1722 ? .69 : -.13;
        g.distanceFactor = n == 1719 ? 1.04 : 1.73;
        if (n == 1724)
            g.snowField.clear();
        return g;
    }
    if (n >= 1705 && n <= 1718) {
        int k = n - 1705;
        g = scene(k < 4 ? 1566 : k < 6 ? 1579 : 1638 + (k - 6) / 2);
        if (k >= 4)
            g.earth = scene(1566).earth;
        if (k >= 2 && k < 4)
            g.coach = 1;
        if (k >= 2) {
            g.panSurface = k & 1 ? pi - .14 : -.11;
            g.tiltSurface = .04;
            g.distanceFactor = .68;
        }
        g.motion.pedalBrake = k != 1 && !(k & 1);
        if (!k)
            g.panSurface = -.32;
        if (k == 1)
            g.motion.signals.toggle(1);
        return g;
    }
    if (n >= 1700 && n <= 1704) {
        g = scene(n == 1703 ? 1392 : n == 1704 ? 1401 : 1394);
        g.body = {{-6., 0., -12.}, pi - .14, .084};
        if (n == 1701)
            g.body = {{3.9, 0., -.4}, pi - .28, -.145};
        if (n == 1702)
            g.body = {{0., 0., -4.}, 1.52, .021};
        if (n == 1703 || n == 1704)
            g.body = {{-10., 0., -18.}, 2.21, -.271};
        g.body.pos.y = g.floorAt(g.body.pos);
        return g;
    }
    if (n == 1699)
        return scene(1694);
    if (n >= 1694 && n <= 1698) {
        g = scene(n == 1694 ? 1564 : n == 1695 ? 1648 : n == 1696 ? 1652 : n == 1697 ? 1566 : 1661);
        g.kit.survey(20000 + n);
        if (n == 1695) {
            g.kit.tilt = 1.21;
            g.kit.distance = 165.;
        }
        if (n == 1696)
            g.kit.distance = 51.;
        if (n == 1697) {
            g.kit.yaw = 1.18;
            g.kit.tilt = .64;
        }
        g.toastTime = 0.;
        return g;
    }
    if (n == 1693)
        return scene(1564);
    if (n >= 1687 && n <= 1692) {
        if (n == 1691)
            startExercise(g, Exercise::Drive);
        else
            g = scene(1564 + (n - 1687) % 3);
        g.toastTime = 0.;
        return g;
    }
    if (n >= 1682 && n <= 1686)
        return scene(352);
    if (n >= 1678 && n <= 1681) {
        g = scene(n == 1678 ? 481 : n == 1679 ? 480 : n == 1680 ? 1661 : 479);
        g.earth = g.proper = n == 1678 ? 94650. : n == 1679 ? 107500. : n == 1680 ? 93000. : 51600.;
        return g;
    }
    if (n >= 1668 && n <= 1677) {
        int k = (n - 1668) % 5;
        g = scene(1638 + k);
        g.panSurface = 0.;
        g.tiltSurface = 0.;
        if (n <= 1672)
            g.thirdPerson = false;
        else {
            g.panSurface = pi - .55;
            g.panels[g.coach].strike(20., -.25, 1., -.36, 1.);
        }
        if (n == 1670)
            g.wheelAngle = .18;
        return g;
    }
    if (n >= 1662 && n <= 1667) {
        g.stage = 2;
        g.freeDrive = true;
        V start{166.094, 0., 33.};
        auto unit = cycleMotor(start, 0.);
        g.body = {start + V{2.61, 0., 1.885}, azimuth(V{-2.61, 0., -1.885}), -.27};
        if (n != 1662) {
            if (!g.takeWheel({unit}))
                throw std::runtime_error("Cycle pickup");
            if (n == 1663)
                g.panSurface = pi * .419;
            if (n >= 1664) {
                g.car.pos = {161.5, 0., 36.0};
                g.car.yaw = 0.;
                Control c;
                c.direct = true;
                c.move = 1.;
                for (int f = 0; f < 361; ++f) {
                    c.strafe = f >= 309 && n != 1667 ? .387 : 0.;
                    g.step(c);
                }
                if (n == 1665)
                    g.panSurface = -1.92;
                if (n == 1666)
                    g.panSurface = pi;
                if (n == 1667) {
                    g.thirdPerson = false;
                    g.tiltSurface = -.413;
                }
            }
        }
        g.toastTime = 0.;
        return g;
    }
    if (n >= 1657 && n <= 1661) {
        startExercise(g, n < 1659 ? Exercise::Rover : n < 1661 ? Exercise::RedRover : Exercise::Ski);
        if (n == 1661) {
            g.changeSkis(false);
            g.command(Command::Car);
        }
        if (g.onRock())
            g.lunarSurvey = scanTime;
        else
            g.satellites[g.system] = scanTime;
        return g;
    }
    if (n >= 1643 && n <= 1656) {
        static constexpr int base[] = {1564, 1564, 1564, 1566, 1564, 1419, 1419,
                                       1419, 0,    1421, 1484, 1635, 1566, 0};
        using K = FieldKit;
        static constexpr K::Channel optics[] = {K::Sweep, K::Cloud, K::Colour, K::LowLight, K::Depth,
                                                K::Cloud, K::Depth, K::Colour, K::Sweep,    K::Sweep,
                                                K::Cloud, K::Depth, K::Colour, K::Cloud};
        if ((n >= 1648 && n <= 1650) || n == 1652) {
            bool boat = n == 1652;
            if (boat)
                startExercise(g, Exercise::Skiff);
            else {
                StreetTour t;
                t.select(matchPlace("Shanghai").at(0), 24);
                t.start(g);
                g.command(Command::Drone);
                g.thirdPerson = true;
            }
            ScoutPilot shuttle;
            const auto& a = g.active();
            if (auto err = shuttle.engage(g, a.pos + forward(a.yaw + (boat ? .55 : 0.)) * (boat ? 140. : 368.)))
                throw std::runtime_error(err);
            for (int j = 0; j < (boat ? 1232 : 2175); ++j)
                g.step(shuttle.update(g));
            if (!boat)
                g.tiltSurface = -.29;
        } else
            g = scene(base[n - 1643]);
        g.kit.mode = optics[n - 1643];
        if (n == 1645 || n == 1646 || n == 1647 || n == 1655)
            g.kit.mount = 1;
        if (n == 1649)
            g.kit.mount = 3;
        if (n == 1648) {
            g.kit.distance = 52.;
            g.kit.yaw = .58;
        }
        if (n == 1653) {
            g.kit.distance = 24.;
        }
        if (n == 1650)
            g.kit.zoom = 2.;
        g.toastTime = 0.;
        return g;
    }
    if (n >= 1635 && n <= 1642) {
        g.stage = 2;
        g.touring = true;
        int k = n == 1635 || n == 1636 ? 3 : 9;
        auto a = g.traffic.vehicle(k);
        if (n == 1637 || n == 1638)
            a = busMotor(homeBerth());
        if (n >= 1639)
            a = salvageMotor(n == 1639 ? 2 : n == 1640 ? 7 : n == 1641 ? 11 : 9);
        g.body = {a.pos - forward(a.yaw) * 9. + right(a.yaw) * 3., wrap(a.yaw - .32), -.095};
        g.body.pos.y = g.floorAt(g.body.pos);
        if (n != 1635 && n != 1637) {
            if (!g.takeWheel({a}))
                throw std::runtime_error("Transfer setup");
            g.panSurface = -.72;
            g.tiltSurface = -.11;
            g.toastTime = 0.;
        }
        return g;
    }
    if (n >= 1624 && n <= 1627) {
        g = Game{};
        startExercise(g, Exercise::Drive);
        g.toastTime = 0.;
        if (n == 1624 || n == 1625) {
            // Real contact, from the same setup as the traffic test.
            auto lead = g.traffic.pose(3);
            g.car = {lead.pos - forward(lead.yaw) * 8.72, lead.yaw};
            g.velocity = 23.;
            Control c;
            c.move = 1.;
            for (int i = 0; i < (n == 1624 ? 19 : 135); ++i)
                g.step(c);
            g.panSurface = -1.69;
            g.tiltSurface = .101;
            g.distanceFactor = .77;
        } else {
            g.car.pos.z = 27.;
            g.panSurface = 2.46;
            g.tiltSurface = .101;
            g.distanceFactor = .64;
        }
        return g;
    }
    if (n >= 1579 && n < 1624) {
        g = Game{};
        startExercise(g, Exercise::Drive);
        g.car.pos.z = 27.;
        int hit = (n - 1579) / Game::coachCount;
        g.coach = (n - 1579) % Game::coachCount;
        auto& shell = g.panels[g.coach];
        if (hit == 1)
            shell.strike(20., 0., 1., 0., 1.);
        if (hit == 2)
            shell.strike(21., -1., 0., -1., .07);
        if (hit == 3)
            shell.strike(19.5, 0., -1., .41, -1.);
        if (hit == 4)
            shell.strike(21., .624, .781, .63, .79);
        g.panSurface = hit == 2 ? 1.56 : hit == 3 ? -.55 : hit == 4 ? -2.194 : 2.46;
        g.tiltSurface = .101;
        g.distanceFactor = .64;
        g.toastTime = 0.;
        return g;
    }
    if (n >= 1564 && n <= 1578) {
        g = Game{};
        startExercise(g, Exercise(int(Exercise::AvenueDay) + (n - 1564) % 5));
        return g;
    }
    if (n >= 1532 && n <= 1563) {
        const char* cities[] = {"Shanghai", "Berlin", "New Delhi", "New York"};
        int h = (n - 1532) % 8;
        auto id = matchPlace(cities[(n - 1532) / 8]).at(0);
        auto p = townSites()[id].pos;
        Town t = district(int(std::floor(p.x / townPitch + .5)),
                          int(std::floor((p.z - townOffset) / townPitch + .5)));
        if (!t.exists() || t.place != id)
            throw std::runtime_error("No arterial district");
        auto width = t.intersection(0);
        auto apron = t.zStreet(t.avenue.core);
        auto lane = Avenue::offset(std::max(0, int(t.avenue.pairs) - 2));
        struct View {
            double x, y, z, dx, dz, hour;
        };
        const View v[] = {{lane, 2.614, 62., 0., -14., 14.5},
                          {18., 52., 68., -6., -8., 14.5},
                          {0., 88., -1., 0., -2., 14.5},
                          {width + 2., 1.76, 33., 2., 5., 14.5},
                          {-lane, 3.6, apron - 35., -6., apron + 2., 10.4},
                          {-31., 96., apron - 57., 0., apron, 10.4},
                          {lane, 2.613, 56., 0., -22., 21.35},
                          {28., 39., 49., 0., 0., 21.35}};
        auto a = v[h];
        V eye = t.point(a.x, a.z) + V(0., a.y, 0.);
        V aim = unit(t.point(a.dx, a.dz) + V(0., 1., 0.) - eye);
        equipTrial(g);
        g.mode = Mode::Drone;
        g.drone = {eye, azimuth(aim), asin(aim.y)};
        g.car.pos = g.body.pos = t.point(347., 256.);
        g.earth = g.proper = std::fmod(86400. + (a.hour - 7.5 - geography(t.p).lon * 12. / pi) * 3600., 86400.);
        g.traffic.neighbourhood(0., g.earth, eye, g.body.pos, g.car.pos, {}, 0., {});
        return g;
    }
    if (n >= 1482 && n <= 1491) {
        g = Game{};
        startExercise(g, Exercise(int(Exercise::RangeWalk) + (n - 1482) % 5));
        return g;
    }
    if (n >= 1386 && n <= 1403) {
        const int j = n - 1386;
        shoreTrial(g, j >= 9);
        constexpr double times[] = {45., 48., 50., 51.3, 52.66, 53.72, 54.6, 55.86, 61.};
        const int frames = int(std::round((times[j % 9] - g.proper) / tick));
        for (int k = 0; k < frames; ++k)
            g.step({});
        g.toastTime = 0.;
        return g;
    }
    if (n == 1) {
        g.body = {{-4., 0, 12}, -.96, .07};
    }
    if (n == 2) {
        g.stage = 5;
        g.body = {{-3., 0, -22.}, .26, .035};
        g.taken = allDonors;
    }
    if (n == 3) {
        g.stage = 5;
        g.command(Command::Drone);
        g.drone = {{-41, 29, 42}, .53, -.35};
    }
    if (n == 4 || n == 5 || n == 6) {
        g.stage = 5;
        g.board();
        g.phase = Phase::Space;
        g.ship = {n == 4 ? landing : gate * .625 + landing * .375, 0, .268};
        g.toastTime = 0;
        if (n == 6) {
            g.cross(gate + unit(landing - gate) * throat, unit(gate - landing));
            g.through(40.);
            g.flash = 0;
            g.toastTime = 0;
        }
    }
    if (n == 11) {
        g.returned = true;
        g.sampled = true;
        g.stage = 5;
        g.route = 2;
    }
    if (n == 17 || n == 18 || n == 19) {
        g.stage = 5;
        g.board();
        g.duration = n == 17 ? 1.7 : n == 18 ? 3.35 : 5.48;
        g.step({});
        g.toastTime = 0;
    }
    if (n == 20 || n == 21) {
        g.stage = 5;
        g.board();
        g.phase = Phase::Space;
        g.ship = {gate + unit(landing - gate) * (n == 20 ? 65. : 45.), 0, .268};
        g.toastTime = 0;
    }
    if (n == 16) {
        g.stage = 5;
        g.board();
        g.phase = Phase::Space;
        g.system = 0;
        g.trips = 2;
        g.toGate = false;
        g.ship = {{0, 210, -677}, pi, -.67};
        g.toastTime = 0;
    }
    if (n == 14 || n == 15) {
        g.stage = 5;
        g.system = 2;
        g.route = 2;
        g.trips = 3;
        g.returned = g.sampled = true;
        g.dock();
        g.toastTime = 0;
        if (n == 15) {
            g.mode = Mode::Drone;
            g.drone = {{-16, 16, 20}, 2.81, -.21};
        }
    }
    if (n == 9) {
        g.work.store = components(72., 15.);
        g.factory = true;
    }
    if (n == 12) {
        g.stage = 2;
        g.mode = Mode::Car;
        g.car.pos = {15, 0, -5};
    }
    if (n == 13) {
        g.body = {{-3, 0, -5.9}, -1.3, 0};
        g.stage = 4;
        g.work.store = components(750., 240.);
        g.factory = true;
    }
    if (n == 7 || n == 8) {
        g.stage = 5;
        g.system = 1;
        g.trips = 1;
        g.dock();
        g.toastTime = 0;
        if (n == 8)
            g.body = {{6.7, 0, 15}, pi - .02, .23};
    }
    if (n == 22 || n == 23) {
        g.enterPeaks();
        g.toastTime = 0;
        if (n == 23) {
            g.stage = 5;
            g.command(Command::Drone);
            g.drone = {{-7, 84, 144}, -.15, -.26};
            g.toastTime = 0;
        }
    }
    if (n >= 24 && n <= 27) {
        g.system = 1;
        g.stage = 5;
        g.focus = 9;
        g.dock();
        g.toastTime = 0;
        double local[] = {37., 44.8, 48., tideAt(0).period * .5};
        g.proper = local[n - 24];
        g.earth = g.proper * g.ratio();
        g.body = {{2, 0, 8}, pi - .1, .18};
        g.body.pos.y = g.floorAt(g.body.pos);
    }
    if (n >= 28 && n <= 32) {
        g = scene(4);
        g.cross(gate + unit(landing - gate) * throat, unit(gate - landing));
        g.through(17.91 * (.11 + .195 * (n - 28)));
        g.toastTime = 0;
    }
    if ((n >= 33 && n <= 38) || n == 56 || n == 57 || n == 58) {
        g = scene(4);
        int target = n == 34 ? 5 : n == 35 ? 6 : n == 36 ? 3 : 0;
        g.focus = target;
        g.startCruise();
        V p = positionOf(target, g.earth);
        V normal = target == 0 ? V(0, 0, 1) : unit(unit(-p) + V(-.1, .25, .32));
        g.cruisePos = p + normal * (bodies[target].radiusKm * (target == 6 ? 4.1 : target == 0 ? 2.82 : 2.42));
        g.ship.yaw = azimuth(-normal);
        g.ship.pitch = asin(-normal.y);
        g.velocity = n == 37 ? .62 * lightSpeed : n == 38 ? .91 * lightSpeed : 0.;
        g.toastTime = 0;
    }
    if (n == 56 || n == 57 || n == 58) {
        g.ship.yaw = pi;
        g.observe(true, true);
        g.velocity = (n == 56 ? .62 : n == 57 ? .91 : 0.) * lightSpeed;
        if (n == 57)
            g.cruisePos = g.cruisePos * 4.;
    }
    if (n >= 142 && n <= 155) {
        g.stage = 5;
        const Geo locales[] = {{-105.27, 39.8}, {20.3, 24.1}, {86.925, 27.989},
                               {-61., -6.},     {123., -24.}, {24., -80.}};
        const auto p = locales[(n - 142) % 6];
        if (n < 154 && !g.expedition({p.lon * pi / 180., p.lat * pi / 180.}))
            throw std::runtime_error("Expedition failure");
        if (n < 154) {
            g.earth = g.proper = std::fmod(86400. + (4.5 - p.lon / 15.) * 3600., 86400.);
            g.body.pitch = -.14;
            if (n < 148) {
                g.command(Command::Drone);
                g.drone.pos.y += 92.;
                g.drone.pitch = -.41;
            }
        }
        g.toastTime = 0.;
    }
    if (n >= 124 && n <= 141) {
        g.stage = 5;
        const double distances[] = {-105., -315., -520.,  -717.,  -1130., -2340.,  -4000., 358.,   800.,
                                    1774., 3831., 16282., -1839., -924.,  -12300., 2580.,  -2260., -1666.};
        double z = distances[n - 124];
        double x = highway(z);
        V p(x, 0., z);
        p.y = g.floorAt(p);
        double heading = azimuth(V(highway(z - 15.) - x, 0., -15.));
        g.body = {p, heading, -.025};
        if (n == 127 || n == 130 || n == 132 || n == 133 || n == 135 || n == 137 || n == 138 || n == 139) {
            g.mode = Mode::Drone;
            g.drone = {p + V(43, 52, 32), -.54, -.47};
        }
        if (n == 126 || n == 131 || n == 134) {
            g.mode = Mode::Car;
            g.car = g.body;
            g.body = {initial};
        }
        if (n == 136) {
            g.body.pos.x -= 86;
            g.body.pos.y = g.floorAt(g.body.pos);
        }
        if (n == 128 || n == 133)
            g.earth = g.proper = 4237.;
    }
    if (n >= 108 && n <= 123) {
        g.stage = 5;
        g.boost = true;
        g.taken = 31;
        g.work.store = components(5400., 1200.);
        g.body = {{.4, 0., 21.}, 0., -.19};
        if (n == 110 || n == 111 || n == 114 || n == 115 || n == 121) {
            if (n == 114 || n == 115 || n == 121) {
                g.system = 2;
                g.route = 2;
                g.dock();
                g.body.yaw = pi;
            }
            Order o;
            o.product = Rover;
            g.print(o);
            if (n != 110) {
                o.product = Collector;
                o.parent = 1;
                o.socket = Roof;
                g.print(o);
            }
            if (n == 114 || n == 111 || n == 121) {
                g.body.pos += V(3.3, 0., g.system ? .05 : -.05);
                g.body.yaw = g.system ? -2.371 : -.791;
                g.body.pitch = -.142;
            }
            if (n == 115)
                g.command(Command::Car);
        }
        if (n >= 116 && n <= 120) {
            g.system = 1;
            g.dock();
            g.proper = 46.;
            g.earth = 46. * g.ratio();
            g.body = {{1., 0., 31.}, pi};
            g.body.pos.y = g.floorAt(g.body.pos);
            Order o;
            o.feed = Feed::Foam;
            g.print(o);
            g.body.pos.x = 4.;
            g.print(o);
            g.body.pos.x = -2.;
            o.feed = Feed::Steel;
            g.print(o);
            g.body.pos.x = 1.;
            int frames[] = {126, 293, 507, 352, 86};
            for (int j = 0; j < frames[n - 116]; j++)
                g.step({});
            if (n <= 118) {
                g.mode = Mode::Drone;
                g.drone = {{-9., 9., 13.}, pi - .415, -.348};
            } else
                g.body.pitch = .066;
        }
        if (n == 113) {
            g.body.pos = {14., 0., 15.};
            g.body.pitch = -.16;
        }
        if (n == 112)
            g.body = {{2.7, 0, -24.}, -.39, -.025};
        if (n == 122) {
            g.taken = 0;
            g.stage = 0;
            g.body = {{1.35, 0, -16.}, .46, -.18};
        }
        g.toastTime = 0.;
    }
    if (n >= 98 && n <= 107) {
        g = scene(n <= 101 ? 7 : n == 102 ? 14 : n <= 105 ? 0 : n == 106 ? 7 : 22);
        if (g.system)
            g.satellites[g.system] = n == 98    ? .01
                                     : n == 99  ? 4.3
                                     : n == 100 ? 8.8
                                     : n == 101 ? 14.
                                     : n == 102 ? 10.3
                                                : scanTime;
        g.toastTime = 0;
    }
    if (n >= 93 && n <= 97) {
        g = scene(4);
        g.ship.pitch = asin(unit(gate - g.ship.pos).y);
        g.setParking();
        if (n == 97) {
            g.flight.plan.transfer(g.orbitState(), gravityKm(0), 10371.);
            g.armPlan();
            for (int i = 0; i < 155; i++)
                g.step({});
            g.toastTime = 0.;
        }
    }
    if (n >= 89 && n <= 92) {
        g = scene(4);
        g.focus = n == 89 ? 4 : n == 90 ? 6 : n == 91 ? 5 : 0;
        if (n == 92) {
            g.startCruise();
            g.cruisePos = positionOf(3, g.earth) * .57;
            g.toastTime = 0.;
        }
    }
    if (n >= 81 && n <= 88) {
        int spot[] = {0, 1, 0, 3, 22, 23, 1, 0};
        double hour[] = {1.33, 1.54, 5.13, 7.4, 8., 2.86, 15.32, 20.37};
        g = scene(spot[n - 81]);
        g.earth = g.proper = hour[n - 81] * 3600.;
    }
    if (n == 79 || n == 80) {
        g = scene(26);
        g.satellites[1] = scanTime;
    }
    if (n >= 68 && n <= 78) {
        g = scene(4);
        int ids[] = {moonId, moonId, moonId, 1, 2, 4, 7, 8, 9, 6, 0};
        g.focus = ids[n - 68];
        if (n == 70) {
            g.startCruise();
            V axis = unit(-moonOffset(g.earth));
            g.cruisePos = positionOf(moonId, g.earth) + axis * (bodies[moonId].radiusKm * 2.55);
            g.ship.yaw = azimuth(-axis);
            g.ship.pitch = asin(-axis.y);
            g.toastTime = 0.;
        } else if (n == 76) {
            g.system = 1;
            g.trips = 1;
        }
    }
    if (n >= 60 && n <= 64) {
        g = scene(n == 64 ? 7 : 26);
        g.proper = n == 60 ? 47.38 : n == 61 ? 49.24 : n == 62 ? 50.54 : n == 63 ? 53.9 : 48.5;
        g.earth = g.proper * g.ratio();
        g.toastTime = 0;
        g.body.pitch = .295;
    }
    if (n == 65) {
        g = scene(7);
        g.satellites[1] = 1.55;
        g.body = {{6.2, .2, 9.5}, -.28, .316};
        g.body.pos.y = g.floorAt(g.body.pos);
    }
    if (n == 55) {
        g = scene(42);
    }
    if (n == 54) {
        g = scene(44);
        g.satellites[1] = 12.;
    }
    if (n == 39 || n == 40 || n == 43 || n == 53) {
        g = scene(n == 43 ? 22 : 0);
        g.toastTime = 0.;
    }
    if (n == 41 || n == 42 || n == 44 || n == 45 || n == 46 || n == 47 || n == 48 || n == 49 || n == 50 ||
        n == 51 || n == 52) {
        g = scene(n == 44 || n == 45 || n == 46 ? 7 : n == 47 ? 14 : 4);
        if (n == 44 || n == 45 || n == 46)
            g.focus = 9;
        if (n == 47)
            g.focus = 11;
        if (n == 45 || n == 46 || n == 47)
            g.satellites[g.system] = scanTime;
        if (n == 48 || n == 49 || n == 50 || n == 51) {
            g.focus = n == 48 ? 0 : n == 49 ? 3 : n == 50 ? 5 : 6;
            g.returned = true;
            g.sampled = true;
        }
        if (n == 52) {
            g.system = 1;
            g.trips = 1;
            g.focus = 9;
        }
    }
    if (n >= 280 && n <= 287) {
        g = scene(273);
        if (n > 280) {
            MoonPass route;
            if (!departMoon(g, g.flight, true, 62., route) || !g.armPlan())
                throw std::runtime_error("TEI");
            int t = 0;
            while (++t < 70000 && g.phase == Phase::Space) {
                if (n == 281 && g.flight.transferWarp < 35000.)
                    break;
                if (n == 282 && !g.flight.lunar && g.flight.transferWarp < 210000.)
                    break;
                if (n == 283 && !g.flight.lunar && g.flight.transferWarp < 1300.)
                    break;
                g.step({});
            }
            if (n < 284) {
                V aim = unit(core - g.ship.pos);
                g.flight.attitude = Quaternion::view(azimuth(aim), asin(aim.y));
                g.syncAttitude();
            } else {
                g.descent.warp = 3;
                while (++t < 92000 && g.entering()) {
                    if (n == 284 && g.descent.altitude < 67000.)
                        break;
                    if (n == 285 && g.descent.load > 5.)
                        break;
                    if (n == 286 && g.descent.altitude < 2400.)
                        break;
                    g.step({});
                }
            }
        }
        g.toastTime = 0.;
    }
    if (n >= 266 && n <= 279) {
        g = scene(167);
        g.external = false;
        if (n >= 268) {
            MoonPass forecast;
            if (!targetMoon(g, g.flight, true, 140., forecast) || !g.armPlan())
                throw std::runtime_error("Lunar preview");
            int check = 0;
            while (!g.flight.lunar && ++check < 30000) {
                if (n == 268 && g.flight.transferWarp < forecast.event() * .47)
                    break;
                if (n == 269 && g.flight.transferWarp < 18000.)
                    break;
                g.step({});
            }
            if (n == 269 || n == 270) {
                V toMoon = lunarState(g.earth, g.flight.epoch).r - (g.ship.pos - core) * orbitalScale(0);
                g.flight.attitude = Quaternion::view(azimuth(toMoon), asin(unit(toMoon).y));
                g.syncAttitude();
            }
            if (n >= 273) {
                if (!brakeMoon(g, g.flight, true) || !g.armPlan())
                    throw std::runtime_error("Lunar capture");
                while (g.flight.plan.armed && ++check < 65000)
                    g.step({});
                auto orbit = elements(g.orbitState(), lunarMu);
                double phase[] = {0., .115, .35, .66, .813, .939, .52};
                double remaining = phase[n - 273] * orbit.period;
                g.flight.warp = 4;
                while (remaining > 5.) {
                    g.step({});
                    remaining -= 5.;
                }
                g.flight.warp = 0;
                V v = unit(g.orbitState().v), down = -unit(g.orbitState().r);
                V ray = unit(v + down * (n == 275 ? .8 : .134));
                g.flight.attitude = Quaternion::view(azimuth(ray), asin(ray.y));
                g.syncAttitude();
                if (n == 276 || n == 277 || n == 278) {
                    g.external = true;
                    g.panShip = 1.27 * (n - 277);
                    g.tiltShip = .11 * n - 30.21;
                }
                if (n == 279)
                    g.lookDown = true;
            }
        }
        g.toastTime = 0.;
    }
    if (n >= 253 && n <= 265) {
        int id[] = {167, 167, 167, 156, 160, 165, 199, 204, 38, 191, 167, 167, 167};
        g = scene(id[n - 253]);
        g.lookDown = true;
        g.external = false;
        g.observe(false);
        if (n == 254) {
            g.flight.hold = 2;
            g.flight.throttle = .62;
        }
        if (n == 263 || n == 264) {
            g.flight.hold = n == 264 ? 3 : 4;
            for (int j = 0; j < 528; j++)
                g.step({});
        }
        g.toastTime = 0.;
    }
    if (n >= 240 && n <= 252) {
        if (n <= 247) {
            g = scene(126);
            g.thirdPerson = n != 246 && n != 247;
            g.body = {initial};
            double pan[] = {.45, 1.81, 2.68, -2.93, -.92, .05, 0., .44};
            g.panSurface = pan[n - 240];
            g.tiltSurface = (n == 241 || n == 242 || n == 243) ? .135 : 0.;
            g.distanceFactor = n == 245 ? .99 : .79;
            if (n >= 243) {
                Control c;
                c.move = 1.;
                c.sprint = true;
                for (int it = 0; it < 343; it++) {
                    c.strafe = it < 295 ? 0. : .64;
                    g.step(c);
                }
            }
        } else {
            g = scene(167);
            g.external = true;
            g.zoomShip = .87;
            g.panShip = 1.24 + (n - 248) * .59;
            g.tiltShip = (n - 248) * .27 - .49;
        }
        g.toastTime = 0.;
    }
    if (n >= 227 && n <= 239) {
        g = scene(n == 227   ? 0
                  : n == 228 ? 127
                  : n == 229 ? 126
                  : n == 230 ? 115
                  : n == 231 ? 114
                  : n == 232 ? 142
                  : n == 233 ? 223
                  : n == 234 ? 116
                  : n == 235 ? 119
                  : n == 236 ? 122
                  : n == 237 ? 7
                  : n == 238 ? 22
                             : 220);
        g.thirdPerson = true;
        if (n == 234 || n == 239)
            g.mode = Mode::Foot;
        if (n == 228)
            g.distanceFactor = 2.;
        if (n == 229 || n == 230)
            g.panSurface = -.47;
        if (n == 231 || n == 236 || n == 239)
            g.panSurface = 2.65;
        if (n == 233 || n == 235)
            g.body.pitch = -.07;
        if (n == 236)
            g.distanceFactor = .68;
        g.toastTime = 0.;
    }
    if (n >= 219 && n <= 226) {
        g = scene(207);
        g.work.store = components(3840., 740.);
        g.body = {g.pad() + V(8., 0., 10.), .13, -.15};
        g.body.pos.y = g.waterAt(g.body.pos) - 1.32;
        Order a;
        a.feed = Feed::Foam;
        g.print(a);
        g.body.pos.x += 3.14;
        a.product = Plate;
        g.print(a);
        g.body.pos.x -= 1.625;
        Control control;
        control.move = .94;
        control.sprint = true;
        int seconds[] = {3, 18, 85, 134, 234, 305, 381, 514};
        for (int i = 0; i < seconds[n - 219]; ++i)
            g.step(control);
        if (n != 223 && n != 224) {
            g.mode = Mode::Drone;
            g.drone = {g.body.pos + V(1.84, 4.25, 4.61), -.35, -.53};
        }
        g.toastTime = 0.;
    }
    if (n >= 196 && n <= 218) {
        const bool land = n >= 209;
        g = scene(167);
        if (!land && n != 208) {
            // Start this flight at local dawn to keep the descent inside daylight.
            g = Game{};
            g.stage = 5;
            g.boost = true;
            g.earth = g.proper = 15. * 3600.;
            g.startLaunch(true);
            g.fireStage();
            g.launch.warp = 3;
            while (g.powered())
                g.step({});
        }
        g.flight.plan.insert(land ? 1450. : 15., {land ? -180. : -210., 0., 0.});
        if (!g.armPlan())
            throw std::runtime_error("entry program");
        for (int j = 0; j < 12000 && g.phase == Phase::Space; ++j) {
            if (!g.flight.plan.armed)
                g.flight.warp = 5;
            g.step({});
        }
        if (!g.entering())
            throw std::runtime_error("no entry");
        g.descent.warp = 3;
        double heights[] = {98500., 72000., 54000., 44800., 33000., 24900., 14000., 5600., 3460., 411., 79., 0.,
                            49500., 80500., 45000., 14500., 4500.,  2900.,  750.,   400.,  165.,  44.,  0.};
        for (int j = 0; g.entering() && j < 11000 && g.descent.clearance > heights[n - 196]; ++j)
            g.step({});
        if (n == 200 || n == 205 || n == 214)
            g.external = false;
        if (n == 197 || n == 211)
            g.tiltShip = -.67;
        if (n == 198 || n == 199 || n == 210)
            g.panShip = .56;
        if (n == 203 || n == 204 || n == 213)
            g.panShip = .96;
        if (n == 202 || n == 215)
            g.tiltShip = -.6;
        if (n == 208)
            g.panShip = 1.63;
        g.toastTime = 0.;
    }
    if (n >= 188 && n <= 195) {
        g = scene(n == 194 ? 4 : 167);
        if (n == 191 || n == 192) {
            g.flight.plan.transfer(g.orbitState(), gravityKm(g.system), 10371., 60.);
            g.armPlan();
            for (int i = 0; i < 2000 && g.flight.plan.armed && g.flight.propellant > 9360.; ++i)
                g.step({});
            g.external = n == 191;
        }
        g.toastTime = 0.;
    }
    if (n >= 178 && n <= 187) {
        double seconds[] = {3., 8., 11., 13., 16., 18., 22., 29., 35., 68.};
        g.stage = 5;
        g.startLaunch(true);
        g.fireStage();
        g.launch.warp = 2;
        while (g.powered() && g.launch.age < seconds[n - 178])
            g.step({});
        g.tiltShip = -.67;
        g.toastTime = 0.;
    }
    if (n >= 170 && n <= 177) {
        double hours[] = {0., .86, 3., 5., 8., 10., 11., 15.};
        g.earth = g.proper = hours[n - 170] * 3600.;
        g.stage = 5;
        g.startLaunch(true);
        g.fireStage();
        g.launch.warp = 3;
        while (g.powered() && g.launch.age < 215.)
            g.step({});
        g.panShip = .96;
        g.tiltShip = -.53;
        g.toastTime = 0.;
    }
    if (n >= 156 && n <= 169) {
        g.stage = 5;
        g.boost = true;
        g.startLaunch(true);
        double sec[] = {0., 3., 12., 27., 54., 82., 123., 134., 150., 206., 373., 440., 242., 451.};
        if (n > 156) {
            g.fireStage();
            g.launch.warp = 3;
            while (g.powered() && g.launch.age < sec[n - 156])
                g.step({});
        }
        if (n == 168 || n == 169)
            g.external = false;
        g.toastTime = 0.;
    }
    if (n >= 288 && n <= 293) {
        g = scene(n < 292 ? 127 : 0);
        g.stage = 5;
        g.mode = Mode::Drone;
        if (n >= 292)
            g.drone = {{14., 17., 67.}, 0., -.15};
        g.quad.start(g.drone);
        if (n == 289 || n == 291)
            g.quad.select(Quad::Rates, g.drone);
        Control c;
        c.move = n == 291 ? .13 : n == 289 ? .18 : 1.;
        c.strafe = n == 291 || n == 289 ? -.53 : .49;
        c.lift = n == 291 || n == 289 ? .23 : 0.;
        c.sprint = n == 293 || n == 290;
        int ticks = n == 291 || n == 289 ? 52 : n == 292 ? 318 : 226;
        for (int k = 0; k < ticks; k++)
            g.step(c);
        g.thirdPerson = n == 290 || n == 291 || n == 292;
        g.distanceFactor = .776;
        g.toastTime = 0.;
    }
    if (n >= 294 && n <= 302) {
        g = Game();
        g.stage = 5;
        g.earth = g.proper = 73160.;
        g.lastDelivery = 20;
        g.enterPeaks();
        Control c;
        if (n == 294 || n == 295) {
            c.move = 1.;
            for (int i = 0; i < 440; i++)
                g.step(c);
            g.body.yaw = pi;
            g.body.pitch = n == 294 ? -.74 : -.61;
            g.thirdPerson = n == 295;
        } else if (n >= 300) {
            g.command(Command::Car);
            c.move = 1.;
            for (int i = 0; i < 438; i++) {
                c.strafe = i > 225 && i < 303 ? .19 : 0.;
                g.step(c);
            }
            g.thirdPerson = n != 302;
            g.tiltSurface = -.289;
            g.panSurface = n == 301 ? 2.7 : .07;
        } else {
            g.command(Command::TideWait);
            int steps = n == 296 ? 251 : n == 297 ? 1387 : n == 298 ? 1584 : 908;
            for (int i = 0; i < steps; i++) {
                c.strafe = n == 296 ? 0. : cos(i * .0118) * .19;
                c.jump = n == 299 && i == steps - 54;
                g.step(c);
            }
            if (n == 298)
                g.panSurface = -2.85;
            if (n == 299)
                g.panSurface = 1.83;
            g.tiltSurface = n == 296 ? -.22 : n == 298 ? -.39 : 0.;
        }
        g.toastTime = 0.;
    }
    if (n >= 303 && n <= 316) {
        g = Game();
        g.stage = 5;
        g.taken = 31;
        Control c;
        c.move = 1.;
        if (n <= 309) {
            g.body.yaw = -.5 * pi;
            g.earth = g.proper = 76241.;
            g.lastDelivery = 21;
            for (int i = 0; i < (n == 303 ? 88 : n == 304 ? 414 : 1252); ++i)
                g.step(c);
            if (n >= 307 && n != 309) {
                c.lift = -1.;
                c.move = .5;
                for (int j = 0; j < 248; j++)
                    g.step(c);
                g.body.pitch = n == 307 ? 1.31 : -.12;
            } else
                g.body.pitch = n == 303 ? -.24 : n == 304 ? -.26 : n == 305 ? -.22 : -.38;
            g.thirdPerson = n == 306 || n == 309;
            if (n == 309) {
                g.panSurface = 1.77;
                g.tiltSurface = .37;
            }
            if (n == 305 || n == 306)
                g.body.yaw = .5 * pi;
        } else {
            g.system = 1;
            g.dock();
            g.earth = 39. * g.ratio();
            g.proper = 39.;
            g.body = {{1., 0., 104.}, pi, .11};
            g.body.pos.y = g.waterAt(g.body.pos) - 1.42;
            g.work.store = components(2600., 1220.);
            g.body.pos.x += 3.;
            Order a;
            a.feed = Feed::Foam;
            g.print(a);
            g.body.pos.x -= 3.;
            double at[] = {44.12, 46.45, 47.65, 48.46, 50.74, 53.84, 56.48};
            for (int k = 0; k < int((at[n - 310] - 39.) * 120.); k++)
                g.step({});
            g.thirdPerson = n != 310;
            g.distanceFactor = 1.94;
            g.panSurface = n == 311 ? -.316 : 1.318;
            g.tiltSurface = -.061;
        }
        g.toastTime = 0.;
    }
    if (n >= 317 && n <= 325) {
        g = Game();
        g.stage = 5;
        g.boost = true;
        g.taken = 31;
        g.startLaunch();
        if (n >= 318 && n != 319)
            g.launch.manual(true);
        if (n == 318 || n == 319) {
            g.fireStage();
            g.launch.throttle = .51;
        }
        if (n == 319) {
            g.external = false;
            g.lookDown = true;
        }
        if (n >= 321) {
            g.launch.setPower(1.);
            g.fireStage();
            Control fast;
            fast.wait = true;
            double target = n == 321 ? 22. : n == 322 ? 118. : n == 323 ? 211. : n == 324 ? 427.6 : 429.;
            for (int i = 0; i < 23000 && g.powered() && g.launch.age < target; i++) {
                if (!g.launch.level && g.launch.fuel < 1.e-7) {
                    g.fireStage();
                    g.launch.setPower(1.);
                }
                if (g.launch.level && g.launch.cutoff() < 0.) {
                    g.launch.setPower(0.);
                    g.fireStage();
                    break;
                }
                g.step(fast);
            }
        }
        g.toastTime = 0.;
    }
    if (n >= 326 && n <= 337) {
        g = Game();
        g.stage = 5;
        g.boost = g.work.turbo = true;
        g.work.store = components(5400., 1200.);
        g.body.pos = g.pad();
        bool tug = n == 327 || n == 329 || n == 331 || n == 333 || n == 335 || n == 337;
        if (n == 330)
            g.work.store = {};
        if (n >= 331) {
            g.refit(tug ? Loadout{{2, 2, 2, 2, 2}} : Loadout{{1, 1, 1, 1, 1}});
            if (n == 332 || n == 333) {
                g.body.pos = g.pad() + V(4.2, 0., -8.6);
                g.body.yaw = azimuth(g.pad() - g.body.pos);
                g.body.pitch = -.026;
            } else if (n == 334 || n == 335) {
                g.board();
                g.phase = Phase::Space;
                g.ship.pos = landing;
                g.setParking();
                g.external = true;
                g.flight.burn = .842;
                g.panShip = tug ? -.831 : .467;
                g.zoomShip = .812;
            } else {
                g.startLaunch(true);
                g.fireStage();
                g.launch.warp = 3;
                while (g.powered() && g.launch.age < (n == 331 ? 209. : 31.))
                    g.step({});
                g.zoomShip = .854;
                g.tiltShip = .26;
            }
        } else
            g.startLaunch();
        g.toastTime = 0.;
    }
    if (n >= 338 && n <= 351) {
        g = scene(4);
        g.boost = g.work.turbo = true;
        g.setParking();
        g.pursueGate(true);
        g.drive.warp = 4;
        int count = 0;
        double stop = n == 338   ? au * 4.
                      : n == 339 ? 20200.
                      : n == 340 ? 2550.
                      : n == 341 ? 895.
                      : n == 342 ? 552.
                                 : 0.;
        while (g.deep() && length(g.cruisePos - saturnMouth(g.earth)) > stop && ++count < 13000)
            g.step({});
        if (n >= 343 && n != 351) {
            Control manual;
            if (n == 349) {
                manual.turn = .163;
                manual.strafe = -1.;
            }
            if (n == 350) {
                manual.roll = .658;
                manual.lift = .631;
            }
            double progress = n == 349 || n == 350 ? .51 : .027 + .183 * (n - 343);
            while (g.transit() && g.pathPhase() < progress && ++count < 19500) {
                g.step(manual);
                if (g.duration > 1.21)
                    manual = {};
            }
        }
        if (n == 351) {
            while (g.transit() && ++count < 19500)
                g.step({});
        }
        g.toastTime = 0.;
    }
    if (n == 352 || n == 353) {
        g = scene(4);
        g.focus = 6;
        g.setParking();
    }
    if (g.deep() && n < 338) {
        g.cruiseVector = forward(g.ship.yaw, g.ship.pitch) * g.velocity;
        g.flight.attitude = Quaternion::view(g.ship.yaw, g.ship.pitch);
    }
    if (n >= 354 && n <= 366) {
        g = scene(33);
        g.cruisePos = {0., 0., au};
        g.velocity = 0.;
        g.cruiseVector = {};
        g.autoNav = false;
        g.flight.valid = true;
        auto gal = [](double ra, double dec) {
            double a = ra * pi / 180., b = dec * pi / 180.;
            return catalogueRay({cos(a) * cos(b), sin(b), sin(a) * cos(b)});
        };
        V d = gal(266.4, -28.94);
        if (n == 354)
            d = {0., 0., -1.};
        if (n == 355)
            d = unit({.79, .56, -1.});
        if (n == 356)
            d = {0., 0., 1.};
        if (n == 358)
            d = gal(305., 41.);
        if (n == 359)
            d = gal(10.6848, 41.2691);
        if (n == 360)
            d = gal(81., -69.);
        if (n == 361) {
            d = gal(83.822, -5.39);
            g.cruisePos = d * au;
        }
        if (n == 362)
            d = gal(192.858, 27.128);
        if (n == 363 || n == 364) {
            g.cruisePos = positionOf(3, g.earth) +
                          unit(positionOf(3, g.earth) + V(n == 364 ? .062 * au : 0., 0., 0.)) * 120000.;
            d = unit(-g.cruisePos);
        }
        if (n == 365)
            g.cruisePos = -d * au;
        g.flight.attitude = Quaternion::view(azimuth(d), asin(std::clamp(d.y, -1., 1.)));
        g.observe(true);
        if (n == 366)
            g.nextField(1);
        if (n == 359)
            g.magnification = 5.;
        g.toastTime = 0.;
    }
    if (n == 400) {
        g = scene(4);
        g.setParking();
        g.startCruise();
        g.focus = 3;
        g.toastTime = 0.;
    }
    if (n >= 401 && n <= 403) {
        g = scene(n == 403 ? 338 : 340);
        g.autoNav = false;
        g.drive.warp = 0;
        g.drive.active = 1.;
        g.flight.hold = n == 401 ? 1 : 6;
        g.toastTime = 0.;
        if (n == 402) {
            auto normal = unit(g.cruisePos - saturnMouth(g.earth));
            g.cruiseVector = unit(-normal + V(.15, -.1, .22)) * 19500.;
            g.velocity = length(g.cruiseVector);
        }
    }
    if (n == 404 || n == 405) {
        g = Game();
        g.stage = 5;
        g.boost = true;
        g.board();
        g.phase = Phase::Space;
        V aim = unit(g.aimingPoint() - landing);
        g.ship = {landing, azimuth(aim), asin(std::clamp(aim.y, -1., 1.))};
        g.setParking();
        g.pursueGate(false);
        if (n == 405) {
            g.flight.hold = 6;
            for (int k = 0; k < 450; ++k)
                g.step({});
        }
        g.toastTime = 0.;
    }
    if (n >= 406 && n <= 420) {
        g = Game();
        g.moonTrial();
        if (n != 406) {
            g.command(Command::Pilot);
            Control c;
            c.wait = true;
            double goal = n == 407 ? 30000. : n == 408 ? 1300. : n == 409 ? 38. : n == 410 ? 8. : -1.;
            for (int i = 0; i < 18000 && g.landingRock() && !g.luna.crash && g.luna.radar.clearance > goal; i++)
                g.step(c);
        }
        if (n == 412 || n == 413) {
            g.thirdPerson = true;
            if (n == 413) {
                Control c;
                c.move = -1.;
                for (int i = 0; i < 402; i++)
                    g.step(c);
                g.tiltSurface = -.31;
            }
        }
        if (n == 414 || n == 415) {
            g.command(Command::Car);
            g.thirdPerson = n == 414;
            Control c;
            c.move = 1.;
            for (int i = 0; i < 658; i++)
                g.step(c);
        }
        if (n == 416) {
            g.body.pitch = 1.38;
            V t = moonTangent(g.luna.anchor).local(V(1., 0., 0.));
            g.body.yaw = azimuth(t);
            g.body.pitch = asin(t.y);
        }
        if (n >= 417 && n <= 419) {
            g.command(Command::Use);
            g.command(Command::Pilot);
            Control c;
            c.wait = true;
            for (int i = 0; i < 3000 && g.landingRock() &&
                            g.luna.time < (n == 417   ? 8.
                                           : n == 418 ? 42.
                                                      : 173.);
                 i++)
                g.step(c);
        }
        if (n == 420) {
            g.thirdPerson = true;
            g.earth += 13.5 * 86400.;
        }
        g.toastTime = 0.;
    }
    if (n >= 421 && n <= 430) {
        g = scene(412);
        g.earth += 86400. * (n - 421) * 2.75;
        g.body.yaw = -1.22;
        g.body.pitch = .05;
        g.thirdPerson = n != 430;
        if (n == 430) {
            g.body.yaw = azimuth(moonTangent(g.luna.anchor).local({1., 0., 0.}));
            g.body.pitch = 1.486;
        }
    }
    if (n >= 431 && n <= 438) {
        g = scene(n == 438 ? 414 : 412);
        g.lunarSurvey = n == 431 ? -1. : n == 432 ? 3.4 : n == 433 ? 10.38 : scanTime;
    }
    if (n >= 439 && n <= 444) {
        g.moonPractice(n == 439 || n == 444 ? 0 : n == 440 || n == 441 ? 1 : 2);
        if (n == 439 || n == 441 || n == 443) {
            g.external = false;
            g.lookDown = true;
        }
        g.toastTime = 0.;
    }
    if (n >= 445 && n <= 452) {
        g = scene(n == 445 || n == 446   ? 442
                  : n == 447 || n == 448 ? 410
                  : n == 449 || n == 450 ? 412
                  : n == 451             ? 414
                                         : 415);
        if (n != 445 && n != 447)
            g.earth += 13.5 * 86400.;
        if (n == 450)
            g.moonBeacon = false;
        if (n <= 448)
            g.tiltShip = -.31;
        g.toastTime = 0.;
    }
    if (n >= 453 && n <= 460) {
        g = scene(9);
        g.stage = std::min(4, n - 453);
        g.work.store = n == 453   ? Matter{}
                       : n == 454 ? components(.5, .25)
                       : n == 460 ? components(34., 10.)
                                  : components(1600., 430.);
        if (n == 460)
            g.stage = 1;
    }
    if (n >= 464 && n <= 469) {
        g = Game();
        g.stage = 5;
        if (n < 468) {
            g.earth = g.proper = 73160.;
            g.enterPeaks();
        }
        g.command(Command::Car);
        g.motion.assist = (n % 2) == 0;
        Control c;
        c.move = 1.;
        c.sprint = true;
        int steps = n < 468 ? 257 : 313;
        for (int t = 0; t < steps; t++) {
            c.strafe = t > steps - 44 ? (n < 468 ? .31 : -.5) : 0.;
            g.step(c);
        }
        g.thirdPerson = n == 464 || n == 465 || n == 469;
        g.tiltSurface = g.thirdPerson ? -.116 : 0.;
        g.panSurface = g.thirdPerson ? (n == 469 ? -.2 : 2.43) : 0.;
        g.distanceFactor = .71;
        g.toastTime = 0.;
    }
    if (n >= 470 && n <= 477) {
        g = Game();
        g.stage = 5;
        g.earth = g.proper = 521.;
        g.command(Command::Drone);
        g.drone = {{14., n == 474 ? 22. : 9., n == 471 ? 90. : 65.}, .0, -.046};
        if (n >= 475) {
            g.drone = {{-25., 0., 19.}, -.884, -1.15};
            g.drone.pos.y = g.waterAt(g.drone.pos) + (n == 477 ? 1.22 : .45);
        }
        g.quad.start(g.drone);
        g.quad.fpv = n <= 473;
        g.quad.uptilt = n == 470 ? 21 : 29;
        g.thirdPerson = n == 476 || n == 477;
        g.distanceFactor = n == 476 ? .875 : 1.34;
        g.tiltSurface = n == 476 ? .235 : .28;
        Control c;
        if (n <= 474) {
            c.move = .91;
            c.sprint = n >= 471 && n <= 473;
        }
        for (int i = 0; i < (n == 473 ? 411 : n >= 475 ? 159 : 260); i++) {
            if ((n == 472 || n == 473) && i > 199)
                c.strafe = .62;
            if (n == 471 && i > 183)
                c.strafe = -.3;
            g.step(c);
        }
        g.toastTime = 0.;
    }
    if (n >= 478 && n <= 495) {
        g = Game();
        g.stage = 5;
        g.earth = g.proper = 73050.;
        g.lastDelivery = 20;
        if (n < 484 || (n >= 488 && n <= 491)) {
            g.enterPeaks();
            g.changeSkis(true, n == 481 || n == 482 ? 1 : 2);
            int ticks = n == 478   ? 72
                        : n == 479 ? 1863
                        : n == 480 ? 7203
                        : n == 481 ? 460
                        : n == 482 ? 5251
                        : n == 483 ? 12833
                                   : 4191;
            for (int i = 0; i < ticks; i++) {
                Control c;
                if (n == 479 || n == 481 || n == 483)
                    c.strafe = .173 * sin(i * .01134);
                g.step(c);
            }
            g.tiltSurface = 0.;
            if (n == 480) {
                g.thirdPerson = false;
                g.body.pitch = -.23;
            }
            if (n == 481)
                g.panSurface = -2.71;
            if (n == 483)
                g.panSurface = .894;
        } else {
            g.system = 2;
            g.trips = 3;
            g.dock();
            g.satellites[2] = scanTime;
            g.body = {{n == 485   ? 661.
                       : n == 486 ? -1582.
                                  : 2057.,
                       0.,
                       n == 486   ? 725.
                       : n == 485 ? -1032.
                                  : -3081.},
                      n == 485   ? 1.2
                      : n == 486 ? 1.94
                                 : -.79,
                      -.095};
            g.body.pos.y = g.floorAt(g.body.pos);
            if (n == 487) {
                g.command(Command::Drone);
                g.drone = {{-1561., 230., -1973.}, 2.61, -.4};
            }
        }
        g.toastTime = 0.;
    }
    if (n >= 496 && n <= 510) {
        g = Game();
        g.stage = 5;
        g.earth = g.proper = n == 497 || n == 499 || n == 501 || n == 503 || n == 505 ? 21840.
                             : n == 506                                               ? 10800.
                                                                                      : 220.;
        g.lastDelivery = int(g.proper / 3600.);
        if (n == 496 || n == 497 || n == 506)
            g.body = {{12.3, 0., 38.}, .432, .035};
        if (n == 498 || n == 499)
            g.body = {{22.7, 0., -31.}, .96, .067};
        if (n == 500 || n == 501)
            g.body = {{21.2, 0., -58.6}, .44, .414};
        if (n == 502 || n == 503)
            g.body = {{57., 0., -14.}, -1.868, .032};
        if (n == 504 || n == 505 || n >= 507) {
            g.command(Command::Drone);
            g.drone = n >= 507 ? Pilot{{n == 507 ? 10. : 120., n == 509 ? 93. : 52., -118.},
                                       n == 507 ? 2.835 : -2.56,
                                       -.901}
                               : Pilot{{-14., 11.6, 10.}, 1.27, -.087};
        }
        g.toastTime = 0.;
    }
    if (n >= 511 && n <= 516) {
        g = Game();
        g.stage = 5;
        g.earth = g.proper = (n & 1) ? 940. : 21840.;
        g.lastDelivery = int(g.proper / 3600.);
        g.command(Command::Drone);
        const auto lot = harbourLot(0);
        g.drone = {lot.centre + V(0., lot.size.y + 1.952, 0.), -1.12, 0.};
        if (n == 513 || n == 514)
            g.drone = {{31., 21.4, -84.}, -1.43, -.035};
        if (n == 515 || n == 516)
            g.drone = {{31.3, 31.4, -97.}, 2.91, -.065};
        g.thirdPerson = n < 513 || n >= 515;
        g.tiltSurface = n < 513 ? -.35 : -.25;
        g.quad.start(g.drone);
        if (n <= 512) {
            g.switchMotors();
            g.droneCharge = 61.;
            for (int i = 0; i < 96; ++i)
                g.step({});
        }
        g.toastTime = 0.;
    }
    if (n >= 517 && n <= 528) {
        g = Game();
        int id = n < 519    ? 1
                 : n <= 520 ? 0
                 : n == 521 ? 2
                 : n == 522 ? 3
                 : n == 523 ? 4
                 : n == 524 ? 6
                 : n == 525 ? 7
                            : 1;
        const V where = nodes[id].centre();
        const V offset[] = {{3.01, .0, 2.07}, {3.01, .0, 2.07}, {-.78, .0, 3.77}, {-.78, .0, 3.77},
                            {-3.31, 0., 4.1}, {4.7, 0., 6.25},  {3.1, 0., 3.64},  {5.63, 0., 6.03},
                            {-4.37, 0., 3.9}, {2.51, 0., .98},  {2.51, 0., .98},  {2.51, 0., .98}};
        V pos = nodes[id].pos + offset[n - 517];
        if (n == 518 || n == 520)
            g.taken = 1u << id;
        g.body = {pos, azimuth(where - pos), atan2(where.y - 1.73, flat(pos, where)) - .008};
        g.earth = g.proper = n == 527 ? 22490. : 582.;
        g.toastTime = 0.;
    }
    if (n >= 529 && n <= 537) {
        g = Game();
        int who = std::min(7, n - 529);
        g.body.pos = nodes[who].pos + right(nodes[who].yaw) * (nodes[who].size.x * .5 + 1.21);
        g.toastTime = 0.;
    }
    if (n >= 538 && n <= 548) {
        g = Game();
        g.stage = 5;
        int index = n == 538 || n == 540 || n == 542 ? 2 : n == 544 ? 1 : n == 545 ? 0 : 3;
        g.earth = g.proper = n >= 540 && n < 542 ? 22306. : n >= 546 ? 7710. : 471.;
        g.lastDelivery = int(g.proper / 3600.);
        const auto p = g.traffic.pose(index);
        V pos = p.pos + V(n >= 542 && n <= 545 ? 3.34 : -2.11, 0., (n >= 542 && n <= 545 ? -3.48 : 4.17));
        g.body = {pos, azimuth(p.pos - pos), -.151};
        g.toastTime = 0.;
    }
    if (n >= 549 && n <= 563) {
        g = Game();
        g.stage = 5;
        int k = n <= 552 ? n - 549 + 8 : n <= 555 ? n - 553 + 12 : n <= 562 ? n - 556 + 8 : 12;
        auto p = nodes[k].centre();
        if (k >= 12) {
            g.command(Command::Drone);
            V eye = p + V(-2.64, 1.24, -2.02);
            g.drone = {eye, azimuth(p - eye), atan2(p.y - eye.y, flat(p, eye))};
            g.quad.start(g.drone);
            if (n == 563)
                g.taken = 1u << k;
        } else {
            V a = p + V(-.89, -p.y, 4.47);
            g.body = {a, azimuth(p - a), atan2(p.y - 1.73, flat(a, p))};
            if (n == 549)
                g.body = {{26.2, 0., -51.65}, .972, -.072};
        }
        g.earth = g.proper = (n == 550 || n == 554 ? 21803. : 591.);
        g.lastDelivery = int(g.proper / 3600.);
        g.toastTime = 0.;
    }
    if (n >= 564 && n <= 579) {
        g = Game();
        g.stage = 5;
        g.earth = g.proper = n == 565 || n == 568 || n == 574 ? 21888. : n == 569 ? 19. : 823.;
        g.lastDelivery = int(g.proper / 3600.);
        int id = (n == 573 || n == 574) ? 2 : 0;
        auto v = g.ferries().ships[id];
        if (n <= 569 || n == 573 || n == 574) {
            g.command(Command::Drone);
            V offset[] = {{-5.45, 3.84, -8.1}, {-7.9, 3.7, 8.48}, {7.8, 2.91, -6.28},
                          {-5.06, 16., 12.7},  {0., 8.1, 20.3},   {-7.1, 2.43, 6.03}};
            V camera = v.toWorld(offset[(n - 564) % 6]);
            V toward = v.centre + V(0., 1.05, 0.) - camera;
            g.drone = {camera, azimuth(toward), atan2(toward.y, flat(camera, v.centre))};
            g.quad.start(g.drone);
        } else {
            g.body = {v.toWorld({0., -1.52, 6.22}), v.course, .12};
            if (n >= 571)
                g.boardFerry();
            if (n == 572 || n == 576)
                g.thirdPerson = true;
            if (n >= 575) {
                for (int k = 0; k < 482; k++)
                    g.step({});
                g.body.yaw = wrap(g.body.yaw + pi * (n == 575 ? 1. : .404));
            }
        }
        g.toastTime = 0.;
    }
    if (n >= 580 && n <= 589) {
        g = Game();
        g.stage = 5;
        g.earth = g.proper = n == 580 ? 1. : n == 585 ? 21895. : n == 587 ? 20. : 10.;
        g.lastDelivery = int(g.proper / 3600.);
        g.body = {{-6., 0., 32.}, -pi * .5, -.137};
        if (n == 581 || n == 585)
            g.body = {{-19.26, ShuttleBoat::pierHeight(-19.26), 32.}, -pi * .47, -.088};
        if (n == 582 || n == 583 || n == 588 || n == 589)
            g.body = {{-26.62, ShuttleBoat::pierHeight(-26.62), 32.}, -1.164, -.169};
        if (n == 583 || n == 588 || n == 589)
            g.boardFerry();
        if (n == 588 || n == 589) {
            for (int i = 0; i < 2900; ++i)
                g.step({});
            g.thirdPerson = n == 589;
        }
        if (n == 584 || n == 586 || n == 587) {
            g.command(Command::Drone);
            V camera = n == 584 ? V(-38., 7.31, 40.58) : n == 586 ? V(-16.36, 20.1, 12.63) : V(-23., 2., 46.);
            V dir = V(-28., -.412, 31.) - camera;
            g.drone = {camera, azimuth(dir), atan2(dir.y, flat(dir, {}))};
            g.quad.start(g.drone);
        }
        g.toastTime = 0.;
    }
    if (n >= 590 && n < 610) {
        g = Game();
        int k = (n - 590) % 10;
        g.stage = 5;
        g.system = g.route = n < 600 ? 1 : 2;
        g.phase = Phase::Space;
        g.mode = Mode::Ship;
        g.focus = central(g.system);
        g.ship.pos = gate + unit(landing - gate) * (throat + .24);
        g.toGate = false;
        g.earth = 15.;
        g.proper = 12.;
        g.setParking(true);
        Control fast;
        fast.wait = true;
        if (k == 0)
            g.toastTime = 0.;
        else {
            g.startVertical(false);
            if (k >= 2 && k != 7)
                g.command(Command::Pilot);
            if (k == 7)
                g.luna.throttle = 0.;
            double goal = k == 2 ? 310. : k == 3 ? 65. : k == 4 ? 15. : k == 5 ? 2.7 : -1.;
            for (int i = 0;
                 i < 3400 && k >= 2 && g.lowFlight() && !g.luna.crash && g.luna.radar.clearance > goal; i++)
                g.step(fast);
            if (k == 4 || k == 5)
                g.external = false;
            if (k == 5)
                g.lookDown = true;
            if (k == 8 || k == 9) {
                g.body.pos = g.pad() + V(0., 0., 4.6);
                g.command(Command::Alternate);
                if (k == 9) {
                    g.command(Command::Pilot);
                    for (int j = 0; j < 2400 && g.lowFlight() && g.luna.radar.height < 62.; ++j)
                        g.step(fast);
                    g.panShip = pi;
                }
            }
            if (k != 1 && k != 8)
                g.toastTime = 0.;
        }
    }
    if (n >= 610 && n < 628) {
        // Earth-fixed cloud fronts at nadir, over the limb and at the terminator.
        constexpr double height[] = {1780.,  6520., 21000., 240000., 390.,  224.,  660., 1100., 580.,
                                     11000., 8420., 580.,   3200.,   3200., 3200., 680., 680.,  680.};
        int k = n - 610;
        g = Game();
        g.stage = 5;
        g.board();
        g.phase = Phase::Space;
        g.system = 0;
        g.toGate = false;
        g.earth = g.proper = k == 13 ? 8191.99 : k == 14 ? 8192.01 : k == 12 ? 8191. : 0.;
        auto ref = earthFrame(g.earth);
        V lit = ref.local(unit(-positionOf(3, g.earth)));
        V east = unit(lit.Cross(ref.local(ref.pole)));
        V north = unit(east.Cross(lit));
        double offset = k == 7 || k == 9 ? 1.5 : k == 8 || k == 10 ? 2.85 : k == 5 ? .41 : k == 6 ? -.24 : -.33;
        V radial = k == 11   ? north
                   : k == 15 ? -north
                             : unit(lit * cos(offset) + east * sin(offset) +
                                    north * (k == 16   ? -.65
                                             : k == 17 ? .65
                                                       : .16));
        V side = unit(east - radial * radial.Dot(east));
        double elevation = acos(6371. / (6371. + height[k]));
        V look = (k == 5 || k == 6 || k == 7 || k >= 15)
                     ? unit(side * cos(elevation) - radial * (.125 + sin(elevation)))
                     : -radial;
        g.ship = {core + radial * ((6371. + height[k]) / orbitalScale(0)), azimuth(look),
                  asin(std::clamp(look.y, -1., 1.))};
        g.toastTime = 0;
    }
    if (n >= 628 && n <= 639) {
        g = Game();
        g.stage = 5;
        g.returned = g.sampled = true;
        g.work.store = components(404., 152.);
        g.waterTrial();
        if (n == 628)
            g.body = {{.4, 0., 21.}, 0., -.16};
        if (n >= 630) {
            Order a;
            a.product = JetPod;
            if (!g.print(a))
                throw std::runtime_error("failed to float pod");
            bool rig = n == 637 || n == 638;
            if (rig) {
                for (int side : {-1, 1}) {
                    Order o;
                    o.product = Float;
                    o.parent = 1;
                    o.socket = side < 0 ? Port : Starboard;
                    o.along = -.21;
                    if (!g.print(o))
                        throw std::runtime_error("failed to attach float");
                }
            }
            for (int i = 0; i < 160; i++)
                g.step({});
            if (n >= 631) {
                g.command(Command::Use);
                if (n != 631)
                    g.command(Command::Battery);
                for (int i = 0; i < 150; i++)
                    g.step({});
                int ticks = n == 631   ? 0
                            : n == 632 ? 80
                            : n == 634 ? 448
                            : n == 635 ? 710
                            : n == 637 ? 0
                            : n == 639 ? 350
                                       : 542;
                for (int i = 0; i < ticks; ++i) {
                    Control c;
                    c.move = 1.;
                    c.strafe = (i >= 520 && n == 635) ? 1. : 0.;
                    c.sprint = (n == 636);
                    g.step(c);
                }
                if (n == 639)
                    g.command(Command::Use);
                else if (n == 634 || n == 632)
                    g.thirdPerson = false;
                else {
                    g.panSurface = n == 631   ? .024
                                   : n == 633 ? 2.304
                                   : n == 638 ? 1.54
                                   : n == 637 ? -.77
                                   : n == 635 ? -.34
                                              : .058;
                    g.distanceFactor = n == 637 ? .72 : n == 638 ? .68 : n == 633 ? .72 : .83;
                    g.tiltSurface = n == 637 ? -.117 : n == 633 ? .048 : 0.;
                }
            }
            g.toastTime = 0.;
        }
    }
    if (n >= 640 && n <= 646) {
        g = scene(630);
        if (n == 644) {
            Order o;
            o.socket = Port;
            o.parent = 1;
            if (!g.print(o))
                throw std::runtime_error("port float");
        }
    }
    if (n >= 647 && n <= 677) {
        g = Game();
        g.stage = 5;
        g.system = g.route = 1;
        g.earth = 13487.;
        g.proper = 8754.;
        g.board();
        g.phase = Phase::Space;
        g.ship.pos = landing;
        g.setParking();
        g.startCruise();
        g.targetBody(9);
        int index = (n - 647) % ringCount;
        g.chooseRing(index - g.drive.ring);
        double phase = n < 671 ? .4 : .23 + (n - 671) * .684;
        double r = n < 671 ? rings[index] : 8.;
        g.cruisePos = V(cos(phase), n == 676 ? .279 : 0., -sin(phase)) * (r * massKm);
        g.cruiseVector = {};
        g.velocity = 0.;
        auto axis = g.shadowCone().axis;
        g.flight.attitude = Quaternion::view(azimuth(axis), asin(axis.y));
        g.syncAttitude();
        if (n < 659 || n >= 671)
            g.centreShadow();
    }
    if (n >= 678 && n <= 690) {
        g = scene(n == 680 ? 667 : n == 681 ? 659 : n == 682 ? 670 : 663);
        g.toastTime = 0.;
        if (n == 678) {
            g.leaveCruise();
            g.focus = 9;
        }
        if (n == 679 || n == 685)
            g.chooseRing(2);
        if (n == 680 || n == 683 || n == 684 || n == 686) {
            g.cruiseVector = (n == 683 ? V(36000., 7305., -30560.) : V(0., -20155., 3851.));
            g.velocity = length(g.cruiseVector);
        }
        if (n == 684)
            g.chooseRing(-2);
        if (n == 686)
            g.focus = 10;
        if (n >= 687) {
            g.centreShadow();
            if (n == 687 || n == 689)
                g.drive.ring = 0;
            g.cruisePos = unit(V(.737, 0., -.676)) * ((n == 687 || n == 689 ? 3.25 : 13.5) * massKm);
        }
    }
    if (n >= 721 && n <= 735) {
        // Identical optical train, changing only viewpoint and solar zenith.
        // Keep the horizon horizontal for quantitative limb and sky checks.
        g = scene(4);
        g.setParking();
        g.external = false;
        const auto frame = earthFrame(g.parkingEpoch());
        const V sun = frame.local(unit(-positionOf(3, g.earth)));
        const V across = unit(sun.Cross({.153, 1., -.034}));
        double angle = n == 722   ? pi
                       : n == 723 ? 1.68
                       : n == 724 ? 1.47
                       : n == 725 ? 0.
                       : n == 726 ? pi
                       : n == 727 ? pi / 2.
                       : n == 728 ? 1.31
                       : n == 729 ? 0.
                                  : .56;
        V up = unit(sun * cos(angle) + across * sin(angle));
        V flat = unit(sun.Cross(across));
        double h = n == 730   ? 20.
                   : n == 731 ? 40.
                   : n == 732 ? 65.
                   : n == 733 ? 105.
                   : n == 734 ? 1400.
                   : n == 735 ? 35786.
                              : 408.;
        double pit = -acos(bodies[3].radiusKm / (h + bodies[3].radiusKm));
        if (n == 723 || n == 724)
            flat = unit(sun - up * sun.Dot(up));
        if (n == 725 || n == 726)
            pit = 1.45;
        if (n == 727)
            pit = 1.1;
        if (n == 729 || n == 735)
            pit = -pi * .5;
        double r = bodies[3].radiusKm + h;
        g.ship.pos = core + up * (r / orbitalScale(0));
        g.flight.velocity = flat * sqrt(gravityKm(0) / r);
        V aim = flat * cos(pit) + up * sin(pit);
        auto q = Quaternion::view(azimuth(aim), asin(std::clamp(aim.y, -1., 1.)));
        auto side = q.local(flat.Cross(up));
        g.flight.attitude = q * Quaternion::axis({0., 0., atan2(side.y, side.x)});
        g.syncAttitude();
        g.observe(true);
        g.toastTime = 0.;
    }
    if (n == 736 || n == 737) {
        g = scene(322);
        g.external = false;
        g.lookDown = true;
        g.launch.manual();
        g.launch.axes.gas = true;
        g.launch.selectHold(n == 736 ? Ascent::Axes::Prograde : Ascent::Axes::Off);
        g.step({});
    }
    if (n >= 738 && n <= 755) {
        g = Game();
        startExercise(g, Exercise::Drive);
        g.coach = (n - 738) % Game::coachCount;
        g.thirdPerson = n < 747;
        g.panSurface = g.thirdPerson ? 2.42 : 0.;
        g.tiltSurface = g.thirdPerson ? .106 : -.124;
        g.distanceFactor = .70;
        g.toastTime = 0.;
    }
    if (n >= 756 && n <= 759) {
        g = Game();
        startExercise(g, Exercise::Quad);
        g.panSurface = n == 756 ? 2.58 : n == 757 ? -.76 : n == 758 ? 3.13 : -.29;
        g.tiltSurface = n == 756 ? -.172 : n == 757 ? -.37 : n == 758 ? .105 : -.17;
        g.distanceFactor = n == 758 ? .62 : .81;
        if (n == 759) {
            g.switchMotors();
            Control c;
            c.lift = 1.;
            for (int i = 0; i < 115; ++i)
                g.step(c);
        }
        g.toastTime = 0.;
    }
    if (n >= 760 && n <= 767) {
        if (n < 764) {
            g = Game();
            startExercise(g, Exercise::Rover);
        } else {
            g = scene(n == 767 ? 115 : 110);
            if (g.mode != Mode::Car)
                g.command(Command::Car);
        }
        g.thirdPerson = true;
        g.panSurface = n % 4 == 0 ? 2.42 : n % 4 == 1 ? -.64 : n % 4 == 2 ? 1.59 : -2.69;
        g.tiltSurface = n % 4 == 0 ? -.005 : n % 4 == 1 ? -.11 : n % 4 == 2 ? .124 : -.21;
        g.distanceFactor = n < 764 ? .835 : .536;
        g.toastTime = 0.;
    }
    if (n >= 768 && n <= 777) {
        g = scene(n == 768 ? 317 : n == 769 ? 321 : n < 776 ? 322 : 323);
        if (n >= 772 && n < 776) {
            auto& l = g.launch;
            while (g.powered() && !l.level && l.fuel > 1.e-6 && l.age < 180.)
                g.step({});
            g.fireStage();
            l.setPower(1.);
            for (int j = 0; j < (n == 772 ? 12 : n == 773 ? 97 : n == 774 ? 271 : 756); ++j)
                g.step({});
        }
        if (n == 771) {
            g.launch.program = false;
            Control c;
            c.bodyAxes = true;
            c.tilt = 1.;
            c.roll = .15;
            c.strafe = .2;
            for (int j = 0; j < 25; ++j)
                g.step(c);
        }
        g.zoomShip = n == 769   ? .69
                     : n == 770 ? .89
                     : n == 771 ? .792
                     : n == 776 ? .562
                     : n == 777 ? .762
                                : .924;
        g.tiltShip = n == 769 ? 1.484 : n == 771 ? .934 : n == 776 ? .9 : 0.;
        g.panShip = n == 770 ? pi : n == 771 ? -.936 : n == 777 ? -2.5 : n == 776 ? -.92 : 0.;
    }
    if (n >= 778 && n <= 798) {
        const int j = (n - 778) % 3;
        g = Game();
        g.stage = 5;
        g.boost = g.work.turbo = true;
        g.body.pos = g.pad();
        g.work.store = components(5400., 1200.);
        if (!g.refit({{3 + j, n >= 790 ? 2 : j, n >= 790 ? 2 : 0, 0, 0}}))
            throw std::runtime_error("crew scene");
        if (n < 784)
            g.startLaunch();
        g.hatchOpen = (n == 781 || n == 784 || n == 793);
        g.hatch = g.hatchOpen ? 1. : 0.;
        if (n >= 784 && n < 787) {
            g.body.pos = g.pad() + V(5.8, 0., -10.2);
            g.body.yaw = azimuth(g.pad() - g.body.pos);
            g.body.pitch = .082;
        }
        if (n >= 787 && n < 796) {
            g.board();
            g.phase = Phase::Space;
            g.ship.pos = landing;
            g.setParking();
            g.external = true;
            g.flight.burn = n >= 790 && n < 793 ? .68 : 0.;
            g.panShip = n >= 793 ? .25 : n >= 790 ? -.95 : 2.054;
            g.zoomShip = 1.;
            if (n == 793) {
                g.hatchOpen = true;
                g.hatch = 1.;
                g.tiltShip = -.54;
            }
        }
        if (n >= 796) {
            g.startLaunch(true);
            g.fireStage();
            g.launch.warp = 3;
            for (int step = 0; step < 4000 && g.powered() && g.launch.running && g.launch.age < 24.; ++step)
                g.step({});
            if (g.launch.age < 24.)
                throw std::runtime_error("crew launch scene");
        }
        g.toastTime = 0.;
    }
    if (n >= 799 && n <= 805) {
        g = Game();
        g.stage = 5;
        g.startLaunch(true);
        static constexpr double times[] = {0., 110., 303., 303., 406., 338., 39.};
        if (n != 799) {
            g.fireStage();
            g.launch.warp = 3;
            for (int step = 0; step < 20000 && g.powered() && g.launch.age < times[n - 799]; ++step)
                g.step({});
            if (!g.powered())
                throw std::runtime_error("ascent plot sample");
        }
        if (n == 804) {
            g.launch.manual();
            g.launch.setPower(0.);
            double r = bodies[3].radiusKm + 300.;
            g.launch.p = {{0., r, 0.}, {sqrt(gravityKm(0) / r) * 1.008, 0., 0.}};
            g.syncLaunch();
        }
        g.toastTime = 0.;
    }
    if (n >= 806 && n <= 814) {
        g = Game();
        g.earth = g.proper = n < 808 ? 0. : 18.;
        auto train = RailLine::at(g.earth);
        V target{train.x + 23., 10.52, -81.};
        V offset = n == 806   ? V(13., 3.15, -5.6)
                   : n == 807 ? V(11., -.25, 2.41)
                   : n == 808 ? V(31., 11., 43.)
                              : V(22., 3., 9.);
        if (n >= 810 && n <= 812) {
            int id = n == 810 ? 2 : n == 811 ? 7 : 11;
            target = nodes[id].pos + V(0., 1., 0.) * (nodes[id].size.y * .534);
            offset = right(nodes[id].yaw) * 3.1 + forward(nodes[id].yaw) * 4.33 + V(0., 1., 0.) * 1.11;
        }
        if (n >= 813) {
            g = scene(635);
            g.panSurface = n == 813 ? 1.812 : -.867;
            g.distanceFactor = .56;
            g.tiltSurface = .10;
        } else
            g.body = {target + offset - V(0., 1.7, 0.), azimuth(-offset), asin(-offset.y / length(offset))};
        g.toastTime = 0.;
    }
    if (n >= 815 && n <= 825) {
        g = Game();
        g.stage = 5;
        g.work.store = components(5400., 1200.);
        g.startLaunch();
        if (n >= 820 && !g.refit({{n - 820, 0, 0, (n - 820) % 3, (n - 820) % 3}}))
            throw std::runtime_error("pad test");
        if (n >= 816 && n < 820) {
            g.launch.setPower(1.);
            g.fireStage();
            for (int j = 0; j < (n == 816 ? 46 : n == 817 ? 148 : n == 818 ? 387 : 806); ++j)
                g.step({});
        }
        g.panShip = n == 815   ? -.49
                    : n == 816 ? -1.31
                    : n == 817 ? -2.
                    : n == 818 ? 2.64
                    : n == 819 ? 1.34
                               : .26;
        g.tiltShip = n == 815   ? .458
                     : n == 816 ? .166
                     : n == 817 ? -.24
                     : n == 818 ? .48
                     : n == 819 ? -.35
                                : .18;
        g.zoomShip = n == 815 ? .865 : n < 820 ? .78 : .99;
        g.toastTime = 0.;
    }
    if (n >= 826 && n < 838) {
        g = scene(317);
        g.panShip = (n - 825) * pi / 6.;
        g.tiltShip = .045;
    }
    if (n >= 838 && n <= 849) {
        const int slot = (n - 838) % 4;
        if (n < 842) {
            g = scene(793);
            g.system = g.route = 2;
            g.hatchOpen = false;
            g.hatch = 0.;
            g.setParking();
        } else if (n < 846) {
            g = Game();
            g.moonTrial();
            if (!g.exitLander())
                throw std::runtime_error("lunar imager");
        } else {
            g = scene(14);
            g.body.pos = g.pad() + V(4.81, 0., -6.5);
            g.body.pos.y = g.floorAt(g.body.pos);
            g.body.yaw = azimuth(g.pad() - g.body.pos);
            g.body.pitch = .27 + .177 * slot;
        }
        g.external = true;
        g.panShip = slot == 3 ? 1.55 : .29;
        g.tiltShip = slot == 3 ? -.39 : -.53;
        g.zoomShip = slot < 2 ? .72 : .994;
        g.command(Command::Satellite);
        const int take[] = {247, 448, 820, 1268, 27, 252, 426, 904, 13, 85, 141, 194};
        for (int i = 0; i < take[n - 838]; ++i)
            g.step({});
        if (n < 846 && slot >= 2)
            g.command(Command::Satellite);
        g.toastTime = 0.;
    }
    if (n >= 850 && n < 856) {
        g = scene(564);
        g.earth = g.proper = n == 853 ? 33. : n == 854 ? 39. : 828.;
        auto v = g.ferries().ships[0];
        V view[] = {{-3.079, 1.36, 7.34}, {.18, .84, 8.451},    {-4.71, 1.87, -8.32},
                    {4.78, 1.64, 7.63},   {-6.58, 2.88, 7.685}, {-.85, 1.86, -6.3}};
        V camera = v.toWorld(view[n - 850]);
        V target = n == 850 || n == 851 || n == 853 ? V(-.56, .45, 4.518)
                   : n == 855                       ? V(.22, .366, -3.28)
                                                    : V(0., .98, 0.);
        V toward = v.toWorld(target) - camera;
        g.drone = {camera, azimuth(toward), atan2(toward.y, hypot(toward.x, toward.z))};
        g.quad.start(g.drone);
    }
    if (n >= 856 && n < 871) {
        const int k = (n - 856) / 3, id = (n - 856) % 3;
        g = Game();
        startExercise(g, Exercise::Quad);
        if (id)
            g.changeQuad(id == 1 ? 1 : -1);
        if (int(g.quad.type) != id)
            throw std::runtime_error("unable to select drone on charger");
        g.panSurface = k == 0 ? 2.64 : k == 1 ? -.76 : k == 2 ? 2.359 : .508;
        g.tiltSurface = k == 0 ? .02 : k == 1 ? -.35 : k == 2 ? -.227 : -.219;
        g.distanceFactor = k == 3 ? 1. : .745;
        if (k >= 2) {
            g.switchMotors();
            Control in;
            in.lift = .72;
            in.strafe = k == 3 ? .68 : 0.;
            in.move = k == 3 ? .56 : 0.;
            for (int i = 0; i < 162; ++i)
                g.step(in);
            if (k == 4) {
                g.quad.fpv = true;
                g.thirdPerson = false;
            }
        }
        g.toastTime = 0.;
    }
    if (n >= 916 && n <= 927)
        startSurvey(g, (n - 916) % 6, n >= 922);
    if (n >= 943 && n <= 958) {
        g.stage = 5;
        const int frame = (n - 943) % 8;
        auto pose = [&](V eye, V target) {
            V d = target - eye;
            g.mode = Mode::Drone;
            g.drone = {eye, azimuth(d), asin(unit(d).y)};
        };
        startExercise(g, frame < 4 ? Exercise::Metropolis : Exercise::Boulevard);
        g.thirdPerson = false;
        g.quad.live = false;
        auto towns = nearbyTowns(g.active().pos, 9700.);
        std::sort(towns.begin(), towns.end(), [&](const Town& a, const Town& b) {
            return flat(a.p, g.active().pos) < flat(b.p, g.active().pos);
        });
        bool found = false;
        for (auto& t : towns) {
            if (found)
                break;
            for (int j = -t.nz; j < t.nz && !found; ++j)
                for (int i = -t.nx; i < t.nx && !found; ++i) {
                    auto plan = blockPlan(t, i, j);
                    if (frame == 4 || frame == 5 || frame == 7) {
                        auto decor = furnish(t, i, j, plan);
                        for (int k = 0; k < decor.count; ++k) {
                            auto& f = decor.item[k];
                            if ((frame == 4 && f.kind != FixtureKind::Stop) ||
                                (frame == 5 && f.kind != FixtureKind::Cycle) ||
                                (frame == 7 && f.kind != FixtureKind::Seat))
                                continue;
                            V out = forward(t.yaw + pi * .5 * f.quarter);
                            if (frame == 5)
                                out = -t.u;
                            V p = f.pos;
                            pose(p + out * (frame == 5 ? 3.42 : 6.5) +
                                     out.Cross(V(0., 1., 0.)) * (frame == 5 ? 1.2 : 3.6) + V(0., 1.65, 0.),
                                 p + V(0., frame == 4 ? 1.21 : .86, 0.));
                            found = true;
                            break;
                        }
                    } else
                        for (int k = 0; k < plan.count; ++k) {
                            auto& lot = plan.lots[k];
                            if (frame == 6 ? !parking(lot) : int(lot.shell) != frame + 1)
                                continue;
                            double side = lot.flipped ? 1. : -1.;
                            if (frame == 6)
                                pose(lot.base + t.v * 5. + t.u * 6.6 + V(0., 6.8, 0.), lot.base);
                            else {
                                V street = lot.base + t.v * (side * (lot.size.z * .5 + 9.2));
                                double h = lot.size.y;
                                pose(street + t.u * (lot.size.x * .34) + V(0., .26 * h + 1.7, 0.),
                                     lot.base + V(0., h * .32, 0.));
                            }
                            found = true;
                            break;
                        }
                }
        }
        g.toastTime = 0.;
        g.earth = g.proper = std::fmod(
            86400. + ((n >= 951 ? 20.32 : 15.25) - 7.5 - geography(g.active().pos).lon * 12. / pi) * 3600.,
            86400.);
    }
    if (n >= 1207 && n <= 1226) {
        g = Game{};
        V goal;
        startExercise(g, Exercise(int(Exercise::Lakes) + (n - 1207) % 5), 0, &goal);
        g.toastTime = 0.;
        if (n >= 1222) {
            auto way = planRoad(g.car.pos, forward(g.car.yaw), goal, false);
            V eye = g.car.pos + right(g.car.yaw) * 93. - forward(g.car.yaw) * 86. + V(0., 128., 0.);
            V dir = unit(way.sample(145.) - eye);
            g.mode = Mode::Drone;
            g.thirdPerson = false;
            g.drone = {eye, azimuth(dir), asin(dir.y)};
            g.quad.start(g.drone);
        }
    }
    // Street-height and aerial views of the same three park layouts.
    if (n >= 1362 && n <= 1369) {
        struct Walk {
            double x, z, u, v, clock;
        };
        const Walk lanes[] = {{34642.2, -46536.31, 34609.25, -46541.92, 14.28},
                              {34545.46, -46938.97, 34510.17, -46931.23, 8.84},
                              {33585.9, -46448., 33552., -46448., 15.34},
                              {5143821.18, -6654669.36, 5143824.74, -6654700.89, 11.27}};
        auto s = lanes[(n - 1362) % 4];
        V eye(s.x, earthFloor(s.x, s.z) + 1.71, s.z);
        V aim(s.u, earthFloor(s.u, s.v) + 1.7, s.v);
        if (n >= 1366)
            eye = aim + unit(eye - aim) * 58. + V(18., 62., 22.);
        auto d = unit(aim - eye);
        g = Game{};
        startExercise(g, Exercise::Bends);
        g.mode = Mode::Drone;
        g.thirdPerson = false;
        g.toastTime = 0.;
        g.quad.live = false;
        g.drone = {eye, azimuth(d), asin(d.y)};
        g.earth = g.proper =
            std::fmod(86400. + (s.clock - 7.5 - geography(eye).lon * 12. / pi) * 3600., 86400.);
        g.traffic.neighbourhood(0., g.earth, eye, g.body.pos, g.car.pos, {}, g.car.yaw, {});
    }
    // Low drone passes over service roofs, including a working recharge pad.
    if (n >= 1353 && n <= 1361) {
        struct Deck {
            V centre, offset;
            double hour;
        };
        const Deck decks[] = {{{34585.299, 57.69, -46761.84}, {13.5, 10.8, 17.5}, 14.85},
                              {{5144007., 51.7, -6654484.72}, {17.7, 9., 18.8}, 8.62},
                              {{8500351.78, 83., -3800363.81}, {12., 11.9, -18.75}, 15.32},
                              {{8500062.94, 105.14, -3800161.14}, {-13., 12., 18.1}, 10.4},
                              {{34235.25, 36.07, -46757.69}, {-9.5, 8.7, -17.1}, 13.85},
                              {{341503., 30.29, 1694439.}, {-15., 8.2, 18.1}, 9.8},
                              {{34701., 85.63, -46655.}, {-29., 12.4, 23.}, 14.35},
                              {{8500265., 63.65, -3800650.}, {23., 17.4, 24.}, 10.72},
                              {{8500535., 109.94, -3800357.}, {14.5, 13., 14.5}, 14.35}};
        auto s = decks[n - 1353];
        V eye = s.centre + s.offset;
        V aim = unit(-s.offset + V(0., 1., 0.));
        g = Game{};
        startExercise(g, Exercise::Bends);
        g.mode = Mode::Drone;
        g.thirdPerson = false;
        g.toastTime = 0.;
        g.quad.live = false;
        g.drone = {eye, azimuth(aim), asin(aim.y)};
        g.earth = g.proper = std::fmod(86400. + (s.hour - 7.5 - geography(eye).lon * 12. / pi) * 3600., 86400.);
        g.traffic.neighbourhood(0., g.earth, eye, g.body.pos, g.car.pos, {}, g.car.yaw, {});
    }
    // Raised utility runs over residential streets in different climates.
    if (n >= 1271 && n < 1279) {
        struct Counter {
            V foot, focus;
            double hour;
        };
        const Counter spot[] = {
            {{32173, 3.875, -46189}, {32181, 5.207, -46187}, 14.24},
            {{32333.7, 6.68, -48330}, {32331, 5.332, -48342}, 14.24},
            {{32532, 4, -49067}, {32523, 5.332, -49067}, 14.24},
            {{336888, 30.125, 1689938}, {336885, 29.457, 1689931}, 14.24},
            {{336404.7, 9, 1693014}, {336405, 10.332, 1693003}, 14.24},
            {{-1245491, 3.125, -2634517}, {-1245483, 4.457, -2634515}, 14.24},
            {{5137587, 73.75, -6656684}, {5137587, 75.082, -6656693}, 14.24},
            {{6038090.7, 148.125, -3280266}, {6038091, 149.457, -3280277}, 14.24},
        };
        auto s = spot[n - 1271];
        V eye = s.foot + V(0., 1.68, 0.);
        V aim = unit(s.focus - eye);
        g = Game{};
        startExercise(g, Exercise::Bends);
        g.mode = Mode::Drone;
        g.thirdPerson = false;
        g.toastTime = 0.;
        g.quad.live = false;
        g.drone = {eye, azimuth(aim), asin(aim.y)};
        g.earth = g.proper = std::fmod(86400. + (s.hour - 7.5 - geography(eye).lon * 12. / pi) * 3600., 86400.);
        g.car.pos = g.body.pos = s.foot + V(76., 0., 64.);
        g.traffic.neighbourhood(0., g.earth, eye, g.body.pos, g.car.pos, {}, g.car.yaw, {});
    }
    if (n >= 1279 && n <= 1284) {
        g = Game{};
        startExercise(g, Exercise::Backstreet, 2 + ((n - 1279) % 3) * 8);
        g.toastTime = 0.;
    }
    if (n >= 1263 && n < 1271) {
        struct Counter {
            V foot, focus;
            double hour;
        };
        const Counter spot[] = {
            {{32541.34, 4.1694, -46988.736}, {32553, 7.54, -47019}, 14.52},
            {{337154.66, 12.4898, 1693074.176}, {337139.5, 16.04, 1693091}, 14.52},
            {{337609.888, 18.2737, 1691490.66}, {337585, 21.79, 1691477}, 14.52},
            {{5135120.04, 139.7359, -6656189.34}, {5135094, 143.29, -6656203}, 14.52},
            {{-2435901.34, 45.109, -2856300.112}, {-2435915, 48.54, -2856271}, 14.52},
            {{6038786.66, 119.7612, -3277722.984}, {6038771.5, 123.29, -3277710}, 14.52},
            {{7625666.66, 54.2837, -3629095.656}, {7625653, 58.04, -3629070}, 14.52},
            {{9733679.368, 10.0312, -4593917.34}, {9733666, 12.79, -4593937.5}, 14.52},
        };
        auto s = spot[n - 1263];
        V eye = s.foot + V(0., 1.68, 0.);
        V aim = unit(s.focus - eye);
        g = Game{};
        startExercise(g, Exercise::Bends);
        g.mode = Mode::Drone;
        g.thirdPerson = false;
        g.toastTime = 0.;
        g.quad.live = false;
        g.drone = {eye, azimuth(aim), asin(aim.y)};
        g.earth = g.proper = std::fmod(86400. + (s.hour - 7.5 - geography(eye).lon * 12. / pi) * 3600., 86400.);
        g.car.pos = g.body.pos = s.foot + V(76., 0., 64.);
        g.traffic.neighbourhood(0., g.earth, eye, g.body.pos, g.car.pos, {}, g.car.yaw, {});
    }
    if (n >= 1255 && n < 1263) {
        struct Counter {
            V foot, focus;
            double hour;
        };
        const Counter spot[] = {
            {{32740.11, 3.886, -47266.3}, {32732.54, 9.7021, -47247.56}, 14.52},
            {{-1243300.11, 3.0603, -2637514.3}, {-1243292.54, 8.9205, -2637495.56}, 14.52},
            {{336379.89, 26.4043, 1690165.7}, {336387.46, 32.322, 1690184.44}, 14.52},
            {{-1242532.11, 4.0203, -2635978.3}, {-1242524.54, 9.8586, -2635959.56}, 14.52},
            {{5135997.7, 149.4488, -6655899.89}, {5136016.44, 155.2102, -6655907.46}, 14.52},
            {{6037629.7, 127.7944, -3277659.89}, {6037648.44, 133.5104, -3277667.46}, 14.52},
            {{7625655.7, 53.3656, -3629787.89}, {7625674.44, 59.1312, -3629795.46}, 14.52},
            {{340795.89, 21.6741, 1688917.7}, {340803.46, 27.2175, 1688936.44}, 14.52},
        };
        auto s = spot[n - 1255];
        V eye = s.foot + V(0., 1.68, 0.);
        V aim = unit(s.focus - eye);
        g = Game{};
        startExercise(g, Exercise::Crossroads);
        g.mode = Mode::Drone;
        g.thirdPerson = false;
        g.toastTime = 0.;
        g.quad.live = false;
        g.drone = {eye, azimuth(aim), asin(aim.y)};
        g.earth = g.proper = std::fmod(86400. + (s.hour - 7.5 - geography(eye).lon * 12. / pi) * 3600., 86400.);
        g.car.pos = g.body.pos = s.foot + V(76., 0., 64.);
        g.traffic.neighbourhood(0., g.earth, eye, g.body.pos, g.car.pos, {}, g.car.yaw, {});
    }
    if (n >= 1249 && n <= 1254) {
        g = Game{};
        startExercise(g, Exercise::Rooftops);
        // Replay actual forward and descend commands. Only the viewing
        // angle and follow distance change between the instruments and
        // the close views. No positional correction during touchdown.
        int frames = n == 1249 ? 808 : n == 1250 ? 1083 : n == 1251 ? 1280 : 2484;
        Control input;
        for (int i = 0; i < frames; ++i) {
            input.move = i < 730;
            input.lift = i > 220 && i < 2190 ? -1. : 0.;
            if (i == 2350)
                g.switchMotors();
            g.step(input);
        }
        if (n == 1249 || n == 1250)
            g.drone.pitch = -1.482;
        if (n >= 1251) {
            g.thirdPerson = true;
            g.distanceFactor = n == 1253 ? 1.48 : n == 1254 ? 3.9 : 2.41;
            g.panSurface = n == 1251 ? -.59 : n == 1252 ? -.89 : n == 1253 ? 1.59 : .22;
            g.tiltSurface = n == 1254 ? .487 : n == 1253 ? .552 : .125;
        }
        g.toastTime = 0.;
    }
    // Go through the live visit selector, without placing a separate camera.
    if (n >= 1241 && n < 1249) {
        static constexpr unsigned visits[]{0, 3, 4, 13, 16, 17, 19, 26};
        g = Game{};
        startExercise(g, Exercise::Backstreet, visits[n - 1241]);
        g.toastTime = 0.;
    }
    if ((n >= 1227 && n < 1235) || (n >= 1492 && n <= 1531)) {
        struct Counter {
            V foot, focus;
            double hour;
        };
        const Counter spot[] = {
            {{32356.32, 3.0517, -46568.75}, {32362.5, 5.74, -46554.01}, 11.1},
            {{5135236.32, 189.9574, -6658194.55}, {5135243, 192.99, -6658177.01}, 8.25},
            {{-2437885.15, 70.0717, -2859579.68}, {-2437901.99, 73.24, -2859571}, 16.0875},
            {{6037658.35, 128.1982, -3277755.68}, {6037645.01, 130.74, -3277748}, 12.525},
            {{-1242926, 3.1047, -2637627.68}, {-1242938.99, 5.74, -2637621.5}, 16.0875},
            {{31743.9, 3.068, -45924.32}, {31758.99, 5.99, -45931.5}, 8.25},
            {{9734683.68, 43.9993, -4592913}, {9734677, 46.99, -4592932.99}, 15.375},
            {{336676.32, 15.6837, 1691692.95}, {336682, 18.24, 1691706.99}, 11.8125},
        };
        auto s = spot[n >= 1492 ? (n - 1492) % 8 : n - 1227];
        if (n >= 1508) {
            struct Profile {
                V sign, normal;
            };
            const Profile frontage[] = {{{34376.485, 6.217, -46935.96}, {-1, 0., 0}},
                                        {{34521, 6.648, -46872.393}, {0, 0., -1}},
                                        {{34480.107, 6.398, -46722}, {-1, 0., 0}},
                                        {{34551.393, 5.898, -46628}, {1, 0., 0}},
                                        {{34343.28, 5.967, -46485.515}, {0, 0., -1}},
                                        {{34356.393, 6.398, -46437}, {1, 0., 0}},
                                        {{5138095.515, 38.467, -6651836.29}, {1, 0., 0}},
                                        {{5137870.14, 40.967, -6651960.015}, {0, 0., -1}},
                                        {{-1245879.515, 5.717, -2632717.947}, {-1, 0., 0}},
                                        {{336536, 11.398, 1693511.607}, {0, 0., -1}},
                                        {{336556.46, 12.217, 1693807.985}, {0, 0., -1}},
                                        {{6040791.015, 146.717, -3272784.79}, {1, 0., 0}}};
            auto q = frontage[(n - 1508) % 12];
            s.focus = q.sign - V(0., .568, 0.);
            s.foot = q.sign + q.normal * 8.83 + q.normal.Cross(V(0., 1., 0.)) * 3.67;
            s.foot.y = surfaceHeight(0, s.foot.x, s.foot.z);
            s.hour = n < 1520 ? 21.02 : 14.15;
        } else if (n >= 1492) {
            V direction = unit(s.focus - s.foot);
            s.foot += V(direction.x, 0., direction.z) * 5.27;
            if (n < 1500)
                s.hour = 20.87;
        }
        V eye = s.foot + V(0., 1.68, 0.);
        V aim = unit(s.focus - eye);
        g = Game{};
        startExercise(g, Exercise::Bends);
        g.mode = Mode::Drone;
        g.thirdPerson = false;
        g.toastTime = 0.;
        g.quad.live = false;
        g.drone = {eye, azimuth(aim), asin(aim.y)};
        g.earth = g.proper = std::fmod(86400. + (s.hour - 7.5 - geography(eye).lon * 12. / pi) * 3600., 86400.);
        g.car.pos = g.body.pos = s.foot + V(76., 0., 64.);
        g.traffic.neighbourhood(0., g.earth, eye, g.body.pos, g.car.pos, {}, g.car.yaw, {});
    }
    if (n >= 1186 && n <= 1200) {
        g = Game{};
        startExercise(g, Exercise(int(Exercise::Arcades) + (n - 1186) % 5));
        g.toastTime = 0.;
    }
    if (n >= 1138 && n <= 1185) {
        // Service districts in Shanghai, Cairo, Kuala Lumpur, Moscow, Bangkok,
        // Berlin, Lisbon and Tokyo. Two heights with the same sun and focus.
        struct Overlook {
            V cell;
            double hour;
        };
        const Overlook streets[] = {{{32592., 4., -47120.}, 10.47},      {{5135760., 155., -6656048.}, 15.63},
                                    {{-2435760., 42., -2857136.}, 9.22}, {{6038352., 133., -3277808.}, 12.74},
                                    {{-1243536., 4., -2634704.}, 15.75}, {{7626000., 54., -3628976.}, 9.87},
                                    {{9733968., 35., -4593392.}, 14.56}, {{339792., 24., 1690960.}, 16.23}};
        auto a = streets[(n - 1138) % 8];
        g = Game{};
        startExercise(g, Exercise::Bends);
        V eye = a.cell + (n < 1146 || n >= 1178 ? V(98., 99., 121.) : V(32., 32., 33.));
        V aim = unit(a.cell + V(0., 6., 0.) - eye);
        if (n >= 1154 && n <= 1177) {
            struct Lane {
                V park;
                int edge;
                V road;
            };
            const Lane local[] = {{{32640., 0., -47120.}, 1, {32544., 0., -47168.}},
                                  {{5135760., 0., -6656096.}, 3, {5135424., 0., -6656096.}},
                                  {{-2435760., 0., -2857088.}, 3, {-2435808., 0., -2857184.}},
                                  {{6038352., 0., -3277856.}, 3, {6038400., 0., -3277856.}},
                                  {{-1243536., 0., -2634752.}, 3, {-1243392., 0., -2634848.}},
                                  {{7625904., 0., -3628928.}, 3, {7625952., 0., -3628928.}},
                                  {{9733776., 0., -4593344.}, 3, {9734016., 0., -4593440.}},
                                  {{339840., 0., 1690864.}, 1, {339744., 0., 1691008.}}};
            auto sample = local[(n - 1154) % 8];
            auto target = n < 1162 ? sample.park : sample.road;
            V axis = sample.edge == 1 ? V(0., 0., 1.) : V(1., 0., 0.);
            eye = target + (n < 1162 ? axis * 28.4 : n < 1170 ? V(13.82, 0., -4.248) : V(18.62, 0., -13.6));
            eye.y = earthFloor(eye.x, eye.z) + (n < 1170 ? 1.685 : 14.425);
            target.y = earthFloor(target.x, target.z) + (n < 1162 ? 1.621 : n < 1170 ? .74 : .038);
            aim = unit(target - eye);
        }
        g.mode = Mode::Drone;
        g.thirdPerson = false;
        g.toastTime = 0.;
        g.quad.live = false;
        g.drone = {eye, azimuth(aim), asin(aim.y)};
        g.earth = g.proper =
            std::fmod(86400. + (a.hour - 7.5 - geography(eye).lon * (12. / pi)) * 3600., 86400.);
        g.car.pos = g.body.pos = a.cell + V(192., 0., 144.);
        g.car.pos.y = g.body.pos.y = earthFloor(g.car.pos.x, g.car.pos.z);
        g.traffic.neighbourhood(0., g.earth, eye, g.body.pos, g.car.pos, {}, g.car.yaw, {});
    }
    if (n >= 1124 && n <= 1135) {
        // Inspect both the kerb and the roof line, with the same camera in
        // daylight and at night. All eyes are in the playable space.
        struct View {
            V eye, focus;
        };
        constexpr double h = 1.681;
        const View views[] = {{{-161.51, h + .211, -22.}, {-162.5, 2.13, -62.}},
                              {{-119., 6.57, -105.}, {-92., 4.7, -133.}},
                              {{-46.8, h, -124.2}, {-83., 2.23, -130.5}},
                              {{-36., 74., -17.}, {-108., 2.1, -112.}},
                              {{96., 37., 116.}, {172., 9.4, -61.}},
                              {{14., 2.31, -109.}, {3.4, .296, -128.}}};
        g = Game{};
        const auto& view = views[(n - 1124) % 6];
        V look = unit(view.focus - view.eye);
        g.mode = Mode::Drone;
        g.thirdPerson = false;
        g.toastTime = 0.;
        g.quad.live = false;
        g.drone = {view.eye, azimuth(look), asin(look.y)};
        g.earth = g.proper = (n < 1130 ? 21.816 : 3.112) * 3600.;
    }
    if (n >= 1112 && n <= 1123) {
        // Same eye, multiple cloud fronts. All hours are elapsed Earth
        // time. Include a grazing view, zenith, backlight and night.
        constexpr double times[] = {0., .12, 1.4, 1.95, 2.39, 6., 17., 22., 24., 48., 72., 84.};
        g = Game{};
        g.mode = Mode::Drone;
        g.thirdPerson = false;
        g.toastTime = 0.;
        g.quad.live = false;
        g.drone = {{-36., 38., 82.}, -.19, n == 1113 ? 1.427 : .226};
        g.earth = g.proper = times[n - 1112] * 3600.;
    }
    // Locate the same generated freight and housing plots the player can reach.
    if (n >= 1094 && n <= 1111) {
        struct Address {
            int x, z, k;
            double offset, back, up, hour;
        };
        static constexpr Address tests[] = {
            {30864, -51632, 1, 14., 2., 1.79, 12.5},         {335472, 1689904, 1, -16., 1., 7., 14.09},
            {333648, 1689904, 2, 8., .0, 1.71, 9.92},        {10875696, 4743568, 1, -4.2, 2., 1.73, 12.1},
            {31440, -51920, 1, 11., 1.23, 1.72, 8.76},       {333840, 1689904, 2, 8., -4., 1.71, 19.23},
            {335472, 1690000, 0, 18., 1., 35., 10.37},       {10875888, 4743472, 0, -7., 1., 1.76, 17.42},
            {30960, -51728, 1, -3., -2., 1.8, 19.17},        {30576, -51824, 0, -10., .0, 3.14, 16.06},
            {225648, -1473776, 2, 4., -.34, 1.72, 9.12},     {226512, -1471376, 1, -6., -.81, 2.18, 12.13},
            {643440, 569968, 0, 8., 1., 2.15, 9.91},         {643344, 570832, 1, 3., -2.1, 1.76, 16.1},
            {-771216, -975152, 3, -8., .26, 2.74, 13.83},    {-764592, -974288, 1, 6., 1.1, 2.1, 14.23},
            {11509776, -14228528, 1, 6.2, -.73, 1.82, 9.48}, {223632, -1472816, 2, -8., 6., 57., 13.21}};
        auto a = tests[n - 1094];
        V p{double(a.x), 0., double(a.z)};
        g = Game{};
        startExercise(g, Exercise::Bends);
        bool seen = false;
        for (auto& area : cityPages(p, 100.))
            for (const auto& block : area->blocks) {
                if (area->origin(block.cell) != p || !block.plots[a.k].storeys)
                    continue;
                auto lot = block.lot(p, a.k);
                Forecourt plan(block, a.k, area->edges(block.cell));
                V eye = p + plan.door + plan.outward * (plan.gap + 2.76 + a.back) + plan.side * a.offset;
                eye.y = earthFloor(eye.x, eye.z) + a.up;
                V look = p + plan.door + V{0., lot.base.y + std::min(5.21, lot.size.y * .295 + .93), 0.};
                if (n >= 1104 && n <= 1111)
                    look = p + plan.door + V{0., lot.base.y + 1.2, 0.};
                V aim = unit(look - eye);
                g.mode = Mode::Drone;
                g.thirdPerson = false;
                g.toastTime = 0.;
                g.quad.live = false;
                g.drone = {eye, azimuth(aim), asin(aim.y)};
                g.earth = g.proper =
                    std::fmod(86400. + (a.hour - 7.5 - geography(eye).lon * (12. / pi)) * 3600., 86400.);
                g.car.pos = eye + plan.side * 34.;
                g.body.pos = eye + plan.side * 37.;
                g.traffic.neighbourhood(0., g.earth, eye, g.body.pos, g.car.pos, {}, g.car.yaw, {});
                seen = true;
            }
        if (!seen)
            throw std::runtime_error("Missing street address");
    }
    if (n >= 1073 && n <= 1087) {
        g = Game{};
        startExercise(g, Exercise(int(Exercise::DockFlight) + (n - 1073) % 5));
        g.toastTime = 0.;
    }
    if (n >= 1055 && n <= 1072) {
        g = Game{};
        startExercise(g, Exercise::Bends);
        static const int ports[] = {-1, 972, 952, 1020, 1051, 1074, 523, 977, 1078};
        int id = ports[(n - 1055) / 2];
        const auto* dock = &homeBerth();
        if (id >= 0) {
            auto it =
                std::find_if(berths().begin(), berths().end(), [&](const Berth& b) { return b.port == id; });
            if (it == berths().end())
                throw std::runtime_error("Selected port unavailable");
            dock = &*it;
        }
        auto& b = *dock;
        V eye, look;
        double hour = 15.38;
        if (n % 2) {
            eye = b.point(-145., -143., 77.);
            look = b.point(-5., 4., 9.);
        } else {
            eye = b.point(-102., -38., 4.3);
            look = b.point(-48., -3., 18.);
        }
        if (n == 1055)
            eye = b.point(6., -126., 30.);
        if (n == 1058) {
            eye = b.point(23., -87., 4.3);
            look = b.point(-7., -8., 15.);
            hour = 8.04;
        }
        if (n == 1060) {
            eye = b.point(74., 28., 1.72);
            look = b.point(-11., 17., 10.);
        }
        if (n == 1062) {
            eye = b.point(-102., -97., 31.);
            hour = 17.48;
        }
        if (n == 1064) {
            eye = b.point(98., 40., 3.);
            look = b.point(58., 34., 4.);
        }
        if (n == 1066) {
            eye = b.end + V{0., 14., 0.};
            look = b.point(0., 55., 5.);
        }
        if (n == 1068) {
            eye = b.point(104., -33., 1.27);
            look = b.point(31., -6., 8.);
        }
        if (n == 1070) {
            eye = b.point(103., -121., 38.);
            hour = 19.14;
        }
        if (n == 1072) {
            eye = b.point(-3., -234., 132.);
            look = b.point(0., 40., 5.);
            hour = 9.14;
        }
        g.earth = g.proper =
            std::fmod(86400. + (hour - 7.5 - geography(b.edge).lon * (12. / pi)) * 3600., 86400.);
        g.body = {b.point(71., 72.), b.yaw};
        g.car = {b.point(68., 71.), b.yaw};
        V aim = unit(look - eye);
        g.mode = Mode::Drone;
        g.thirdPerson = false;
        g.toastTime = 0.;
        g.quad.live = false;
        g.drone = {eye, azimuth(aim), asin(aim.y)};
        g.traffic.neighbourhood(0., g.earth, eye, g.body.pos, g.car.pos, {}, g.car.yaw, {});
    }
    // Grade-separated junctions, paired overhead and lower-road views.
    if (n >= 1043 && n <= 1054) {
        g = Game{};
        startExercise(g, Exercise::Bends);
        static const Pilot sites[] = {{{923517.180353, 800.343241, -576503.325143}, -2.64656},
                                      {{4981567.657727, 139.644527, -6202325.781116}, 2.4476},
                                      {{9583746.035038, 265.496924, -4239056.896075}, -1.81266},
                                      {{8077772.783589, 714.193236, -5799909.054667}, 2.09901},
                                      {{9269864.255072, 176.026691, -5225029.210861}, 2.10794},
                                      {{13798092.047338, 564.719004, 6628153.941168}, 2.49952}};
        const auto& low = sites[(n - 1043) / 2];
        auto p = low.pos;
        auto road = forward(low.yaw), side = right(low.yaw);
        auto chart = nearbyBridges(p, 28.);
        if (chart.empty())
            throw std::runtime_error("Lower road is missing an overpass");
        double gap = std::max(10., chart.front().a.y - p.y);
        auto place = geography(p);
        g.earth = g.proper = std::fmod(86400. + (15.35 - 7.5 - place.lon * (12. / pi)) * 3600., 86400.);
        V eye, look;
        if ((n - 1043) % 2) {
            eye = p - road * 27. + side * 1.69;
            eye.y = roadLevel(eye) + 1.71;
            look = p + road * 8. + V(0., std::min(19., gap * .351), 0.);
        } else {
            eye = p - road * (119. + gap) - side * (47. + .35 * gap);
            eye.y = std::max(p.y + gap + 69., g.floorAt(eye) + 46.);
            look = p + V(0., gap * .46, 0.);
        }
        g.body = {p + side * 4., low.yaw};
        g.body.pos.y = g.floorAt(g.body.pos);
        g.car = {p + road * 17. + side * 2., low.yaw};
        g.car.pos.y = g.floorAt(g.car.pos);
        auto aim = unit(look - eye);
        g.mode = Mode::Drone;
        g.thirdPerson = false;
        g.toastTime = 0.;
        g.quad.live = false;
        g.drone = {eye, azimuth(aim), asin(aim.y)};
        g.traffic.neighbourhood(0., g.earth, eye, g.body.pos, g.car.pos, {}, g.car.yaw, {});
    }
    if (n >= 1033 && n < 1038) {
        g = Game{};
        startExercise(g, Exercise(int(Exercise::Causeway) + n - 1033));
        g.toastTime = 0.;
    }
    if (n >= 1026 && n <= 1032) {
        g = Game{};
        startExercise(g, Exercise::Bends);
        for (auto& place : townSites()) {
            if (place.name != "Hong Kong")
                continue;
            V target = place.pos + V(-1050., 0., 446.);
            BridgeSpan s{};
            double closest = 1.e8;
            for (auto& q : nearbyBridges(target, 500.)) {
                if (q.first || q.last || flat(q.a, target) > closest)
                    continue;
                s = q;
                closest = flat(q.a, target);
            }
            if (closest >= 1.e8)
                throw std::runtime_error("Bridge missing at the bay");
            auto side = s.across();
            V along{-side.z, 0., side.x};
            auto centre = (s.a + s.b) * .5;
            g.earth = g.proper = std::fmod(86400. + ((n == 1031   ? 20.21
                                                      : n == 1032 ? 7.38
                                                                  : 14.63) -
                                                     7.5 - place.location.lon * (12. / pi)) *
                                                        3600.,
                                           86400.);
            g.car = {centre + side * 2.21, 0.};
            g.car.yaw = azimuth(-along);
            g.car.pos.y = g.floorAt(g.car.pos);
            g.body = {s.edge(-4., .36), g.car.yaw};
            g.body.pos.y = g.floorAt(g.body.pos);
            g.toastTime = 0.;
            if (n == 1028 || n == 1031) {
                g.thirdPerson = true;
                g.panSurface = 0.;
                g.tiltSurface = .21;
                g.distanceFactor = .66;
            } else {
                V eye, look = centre;
                if (n == 1026) {
                    eye = centre + side * 127. + along * 180. + V(0., 86., 0.);
                    look = look - along * 83.;
                }
                if (n == 1027 || n == 1032) {
                    eye = centre + side * 27.3 + along * 19.4 + V(0., 1.61, 0.);
                    look = look - along * 4.;
                }
                if (n == 1029) {
                    eye = centre + V(0., -3.88, 0.) + side * 3.5;
                    look = s.a - V(0., 3.26, 0.) - side * .55;
                }
                if (n == 1030) {
                    eye = centre + side * 4. + along * 7.4 + V(0., 1.574, 0.);
                    look = look - along * 13.;
                }
                auto aim = unit(look - eye);
                g.mode = Mode::Drone;
                g.thirdPerson = false;
                g.quad.live = false;
                g.drone = {eye, azimuth(aim), asin(aim.y)};
            }
            break;
        }
    }
    if (n >= 1020 && n <= 1025) {
        g = Game{};
        startExercise(g, Exercise::Bends);
        g.thirdPerson = true;
        g.panSurface = n == 1024 ? .53 : n == 1025 ? -1.21 : 0.;
        g.tiltSurface = .321;
        g.distanceFactor = n == 1025 ? .692 : .54;
        g.toastTime = 0.;
        g.motion.pedalBrake = n == 1021 || n == 1023;
        if (n == 1022 || n == 1023)
            g.velocity = -1.;
    }
    if (n >= 1010 && n < 1020) {
        g = Game{};
        g.stage = 5;
        g.earth = g.proper = n == 1019 ? 18790. : 21.;
        g.mode = Mode::Drone;
        bool town = n >= 1017;
        V focus = initial;
        if (town) {
            startExercise(g, Exercise::Metropolis);
            auto towns = nearbyTowns(g.active().pos, 239.);
            for (const auto& t : towns)
                if (t.place >= 0) {
                    focus = t.p;
                    break;
                }
        }
        V away{1.e5, 0., 1.e5};
        g.patrol.update(0., g.earth, focus, away, away);
        if (!g.patrol.count)
            throw std::runtime_error("Missing street patrol");
        auto& q = g.patrol.units[0];
        V eye, centre;
        if (n == 1015 || n == 1016) {
            g.relay.enabled = true;
            for (int j = 0; j < (n == 1015 ? 56 : 1432); ++j)
                g.relay.step(tick);
            auto& d = g.relay;
            double a = smooth(d.fraction);
            centre = V(1.65 + .99 * (d.px + (d.x - d.px) * a), .356, -8. - d.pz - (d.z - d.pz) * a);
            eye = centre + (n == 1015 ? V(.707, .326, .861) : V(1.41, 3.4, 4.61));
        } else {
            q.sign = -1;
            q.pace = q.limit;
            q.along = q.length * (town ? .375 : .429);
            q.stride = .083 + (n - 1010) * .16;
            V front = forward(q.yaw()), side = right(q.yaw());
            centre = q.position() + V(0., .694, 0.);
            eye = centre +
                  front * (n == 1011   ? .24
                           : n == 1012 ? -1.91
                           : n == 1019 ? -.52
                                       : 1.768) +
                  side * (n == 1018   ? 4.83
                          : n == 1011 ? 1.744
                                      : .818) +
                  V(0., n == 1019 ? .053 : .256, 0.);
            if (n == 1013 || n == 1014)
                eye = centre + front * (n == 1013 ? 4.84 : 17.46) - side * 1.5 + V(0., .913, 0.);
        }
        V aim = unit(centre - eye);
        g.mode = Mode::Drone;
        g.thirdPerson = false;
        g.quad.live = false;
        g.drone = {eye, azimuth(aim), asin(aim.y)};
        g.toastTime = 0.;
    }
    if (n >= 990 && n < 1010) {
        // An ordinary, occupied parcel of each new style. No inspection-only
        // geometry or materials. These are just reproducible camera poses.
        int k = (n - 990) % 10;
        const Exterior style = Exterior(int(Exterior::Cottage) + k);
        bool found = false;
        auto pose = [&](const Parcel& lot, V u, V v) {
            double h = lot.size.y, w = lot.size.x;
            V front = lot.flipped ? v : -v;
            V p = lot.base;
            double retreat = std::clamp(w * .934, 6.9, 33.6);
            V eye = p + front * (.5 * lot.size.z + retreat) + u * (w * (k < 6 ? -.133 : .331)) +
                    V(0., 1.69 + .388 * h, 0.);
            V aim = unit(p + V(0., h * .338, 0.) - eye);
            g = Game{};
            g.stage = 5;
            g.mode = Mode::Drone;
            g.body = {p};
            g.drone = {eye, azimuth(aim), asin(aim.y)};
            g.earth = g.proper = std::fmod(
                86400. + ((n >= 1000 ? 20.4 : 14.2) - 7.5 - geography(p).lon * 12. / pi) * 3600., 86400.);
            g.toastTime = 0.;
            found = true;
        };
        for (auto& city : townSites()) {
            if (found)
                break;
            if (city.rank < 11)
                continue;
            auto t = district(int(floor(city.pos.x / townPitch + .5)),
                              int(floor((city.pos.z - townOffset) / townPitch + .5)));
            if (k < 6) {
                auto fringe = suburbs(t);
                for (auto& h : fringe->plots)
                    if (h.lot.shell == style) {
                        pose(h.lot, h.u, h.v);
                        break;
                    }
            } else {
                for (int j = -t.nz; j < t.nz && !found; ++j)
                    for (int i = -t.nx; i < t.nx && !found; ++i) {
                        auto b = blockPlan(t, i, j);
                        for (int m = 0; m < b.count; ++m)
                            if (b.lots[m].shell == style) {
                                pose(b.lots[m], t.u, t.v);
                                break;
                            }
                    }
            }
        }
        if (!found)
            throw std::runtime_error("Missing residential model");
    }
    if (n >= 959 && n < 975) {
        constexpr const char* locations[]{"Havana", "Santo Domingo", "Hong Kong", "New York",
                                          "Tokyo",  "Cotonou",       "Sydney",    "Shanghai"};
        g = Game();
        g.stage = 5;
        int k = (n - 959) % 8;
        for (auto& city : townSites()) {
            if (city.rank < 11 || city.name != locations[k])
                continue;
            V p = city.pos;
            p.y = surfaceHeight(0, p.x, p.z);
            g.body = {p};
            const V reference = p + V(0., 0., 830.);
            V eye = reference;
            double nearest = 1.e8;
            for (int j = -24; j <= 24; ++j)
                for (int i = -24; i <= 24; ++i) {
                    V q = p + V(i * 75., 0., j * 75.);
                    auto depth = coastalSurvey(q.x, q.z);
                    if (depth.mapped * depth.water < .76 || naturalElevation(q.x, q.z) > -3.)
                        continue;
                    double score = std::abs(763. - flat(q, p)) + .087 * flat(q, reference);
                    if (score < nearest) {
                        eye = q;
                        nearest = score;
                    }
                }
            eye.y = std::max(0., p.y) + 294.;
            auto aim = unit(p - eye);
            g.mode = Mode::Drone;
            g.drone = {n >= 967 ? p + V(0., 97., 0.) : eye, azimuth(aim), asin(aim.y)};
            g.earth = g.proper =
                std::fmod(86400. + (15.42 - 7.5 - city.location.lon * 12. / pi) * 3600., 86400.);
            g.toastTime = 0.;
            break;
        }
    }
    if (n >= 870 && n <= 891) {
        g.stage = 5;
        auto town = district(0, n < 876 ? 0 : n < 881 ? 1 : -1);
        if (n >= 881 && n < 889) {
            const char* names[] = {"Shanghai", "New York", "Paris",  "Rome",
                                   "Tokyo",    "Cairo",    "Sydney", "Cape Town"};
            for (const auto& city : townSites())
                if (city.name == names[n - 881]) {
                    auto options = nearbyTowns(city.pos, 150.);
                    for (auto q : options)
                        if (flat(q.p, city.pos) < 1.)
                            town = q;
                }
        }
        V p = town.p;
        g.body = {p, town.yaw, -.031};
        g.earth = g.proper = n == 875 || n == 880 ? 4367. : n == 890 ? 18126. : 871.;
        if (n == 870 || n == 876 || n == 889) {
            g.mode = Mode::Car;
            g.car = g.body;
            g.car.pos += town.v * (town.halfZ() * .82);
            g.body = {initial};
        } else if (n == 871 || n == 877) {
            g.body.pos += town.u * 4. + town.v * 27.;
            g.body.yaw = town.yaw - .43;
        } else {
            g.mode = Mode::Drone;
            V v = n == 872 || n == 878 || n == 875 ? p + town.u * 9. + town.v * 72. + V(0., 24., 0.)
                  : n == 873 || n == 879           ? p - town.u * 233. + town.v * 463. + V(0., 235., 0.)
                  : n >= 881 && n < 889            ? p + town.u * 36. + town.v * 178. + V(0., 98., 0.)
                                                   : p + town.u * 90. + town.v * 151. + V(0., 500., 0.);
            V look = unit(p - v);
            g.drone = {v, azimuth(look), asin(look.y)};
        }
        g.toastTime = 0.;
    }
    return g;
}
} // namespace
namespace {
fs::path saveFolder() {
#ifdef _WIN32
    if (auto p = _wgetenv(L"LOCALAPPDATA"))
        return fs::path(p) / L"Duffytec" / L"Universe";
#else
    if (auto p = getenv("XDG_DATA_HOME"))
        return fs::path(p) / "Duffytec" / "Universe";
    if (auto p = getenv("HOME"))
        return fs::path(p) / ".local" / "share" / "Duffytec" / "Universe";
#endif
    return fs::current_path() / "records";
}
fs::path executable(char* arg) {
#ifdef _WIN32
    wchar_t path[32768];
    if (GetModuleFileNameW(nullptr, path, 32768))
        return fs::path(path).parent_path();
#elif defined(__linux__)
    if (fs::exists("/proc/self/exe"))
        return fs::read_symlink("/proc/self/exe").parent_path();
#endif
    return fs::absolute(arg).parent_path();
}
// A hands-off flight through the normal physics, clock and input paths.
// It issues the same F and Y commands available to the pilot, in a trial slot.
struct FlightDemo {
    enum Stage { None, Ready, Outbound, Orbit, Descent, Ground, Tide };
    Stage stage = None;
    double delay = 0.;
    void start() {
        stage = Ready;
        delay = 1.35;
    }
    bool tickDemo(Game& game) {
        delay -= tick;
        if (delay <= 0.)
            switch (stage) {
            case Ready:
                game.command(Command::Pilot);
                game.drive.warp = 4;
                stage = Outbound;
                break;
            case Outbound:
                if (game.phase == Phase::Space && game.system == 1) {
                    stage = Orbit;
                    delay = 2.2;
                }
                break;
            case Orbit:
                game.command(Command::Pilot);
                stage = Descent;
                break;
            case Descent:
                if (game.phase == Phase::Ground) {
                    stage = Ground;
                    delay = 2.;
                }
                break;
            case Ground:
                game.command(Command::TideWait);
                stage = Tide;
                delay = 19.8;
                break;
            case Tide:
                game.say("演示结束   /   已交还控制   F6 返回");
                stage = None;
                return false;
            default:
                return false;
            }
        game.step({});
        return true;
    }
};
struct Controller {
    GLFWwindow* win;
    fs::path path, assets;
    Importer inputDesign;
    Display ui;
    Game game;
    MotorTarget focusMotor;
    uint64_t fixedReturn = 0;
    V waypoint;
    void readView(Render& r) {
        if (ui.choosing())
            return;
        auto& measured = r.stats.sensor;
        if (menu() || !measured.picked) {
            focusMotor = menu() ? MotorTarget{} : r.stats.vehicle;
            fixedReturn = 0;
            return;
        }
        // A frozen cloud can be rotated at display rate. Resolve the vehicle
        // only once per new 3D point and retain its stable traffic identity.
        if (fixedReturn != measured.picked) {
            fixedReturn = measured.picked;
            waypoint = measured.point;
            V eye = r.sensor.frame.pos;
            focusMotor = game.aimVehicle(r.scenes[0].urban.bays, eye, unit(waypoint - eye), &waypoint);
        }
        r.stats.vehicle = focusMotor;
    }
    ScoutPilot cameraPilot;
    bool cameraWasFree = false, returnToNeutral = false, cameraStickHeld = false;
    void endFlightCamera() {
        if (game.wing == Game::Wing::Off)
            return;
        game.recallCamera();
        cameraPilot.release();
    }
    void flyCamera() {
        if (game.paired()) {
            endFlightCamera();
            game.say("返回车辆    Y 伴飞");
        } else if (auto error = cameraPilot.film(game))
            game.say(error);
        else {
            if (game.kit.path)
                game.kit.close();
            game.say("无人机起飞    保持驾驶");
        }
    }
    void changeFlightCamera() {
        if (game.flyingCamera()) {
            if (auto error = cameraPilot.film(game))
                game.say(error);
            else
                game.say("伴飞    WASD 驾车    V 手飞");
        } else {
            if (game.wing == Game::Wing::Launch) {
                game.say("正在起飞    画面切换后按 V 手飞");
                return;
            }
            if (ui.driver.pacing())
                ui.driver.release();
            game.wing = Game::Wing::Free;
            game.drone.pitch = std::clamp(game.quad.lensTilt, -1.51, 1.32);
            game.quad.heading = game.drone.yaw;
            game.quad.altitude = game.drone.pos.y;
            game.say(ui.driver.engaged() ? "手飞    汽车继续自动驾驶    V 跟拍    Y 收回"
                                         : "手飞    汽车制动    J 自动驾驶    V 跟拍");
        }
    }
    uint64_t shutters = 0;
    RoadPlan inherited;
    MotorID sourceMotor;
    void transfer(bool fromPoint = false) {
        if (!fromPoint && game.sensing() && game.kit.mode == FieldKit::Cloud)
            return;
        auto pick = !fromPoint && ui.scout.current(game) && ui.scout.tracking() ? ui.scout.subject : focusMotor;
        focusMotor = {};
        auto path = convoyRoute(game.traffic, pick.unit.skin.key);
        if (!pick || !game.takeWheel(pick)) {
            game.say("对准车辆    F 接管    C 连接上辆车");
            return;
        }
        game.kit.close();
        inherited = std::move(path);
        sourceMotor = pick.unit.skin.key;
        ui.driver.release();
        roadSearch.cancel();
        ui.streetPick = false;
        ui.road = {};
        ui.scout.release();
        ui.actions.clear();
    }
    std::unique_ptr<Game> suspended, preview;
    V previewGoal;
    RoadPlan suspendedRoad;
    RoadRequest roadSearch;
    ShoreRequest tideJob;
    bool releaseWait = false;
    void waitTide(double delay = 0.) {
        auto action = [delay](Game& g) {
            if (delay > 0.)
                g.waitOnShore(delay);
            else
                g.command(Command::TideWait);
        };
        if (!tideJob.begin(game, glfwGetTime(), action))
            action(game);
    }
    void chase() {
        if (auto error = ui.scout.follow(game, focusMotor)) {
            game.say(error);
            return;
        }
        game.quad.fpv = false;
        game.thirdPerson = false;
        game.kit.close();
        fixedReturn = 0;
        ui.actions.clear();
        game.say("跟车航拍    鼠标环绕    滚轮调跟距    O 接管车辆");
        cursor();
    }
    void pointCommand(bool drive) {
        auto& kit = game.kit;
        if (!fixedReturn || fixedReturn != kit.click || !kit.hold) {
            game.say("请先选中一个有效回波");
            return;
        }
        if (!drive) {
            if (!focusMotor) {
                game.say("请点选车身");
                return;
            }
            transfer(true);
            cursor();
            return;
        }
        if (game.mode == Mode::Foot)
            return;
        if (ScoutPilot::canTrack(game, focusMotor)) {
            chase();
            return;
        }
        const auto& pilot = game.active();
        bool roads = game.roadSeat() && !game.alpine && ui.roadMode(game);
        if (roads) {
            if (flat(pilot.pos, waypoint) < 8.) {
                game.say("请选择 8 米以外的地面");
                return;
            }
            ui.scout.release();
            ui.driver.release();
            ui.road = {};
            ui.streetPick = true;
            ui.roadFailed = -100.;
            ui.roadLimited = false;
            // Explicit points never fall back to a random route ahead.
            roadSearch.submit(pilot.pos, forward(pilot.yaw), waypoint, false, true, false, &game, true);
            ui.driver.queued = true;
            if (ui.drill.kind == Exercise::SpotPark) {
                ui.drill.pinned = false;
                ui.drill.target = waypoint;
                ui.drill.progress = 0.;
            }
            game.say("正在规划至扫描点的路线");
        } else if (ScoutPilot::available(game)) {
            auto& scout = ui.scout;
            if (auto error = scout.engage(game, waypoint)) {
                game.say(error);
                return;
            }
            ui.driver.release();
            roadSearch.cancel();
            ui.road = {};
            ui.streetPick = false;
            game.say(game.mode == Mode::Drone ? "飞向扫描点上空" : "驶向扫描点");
        } else
            return;
        ui.actions.clear();
        kit.close();
        focusMotor = {};
        fixedReturn = 0;
        cursor();
    }
    void toggleScout(bool map) {
        auto& s = ui.scout;
        if (s.current(game)) {
            s.release();
            ui.actions.clear();
            game.say("手动接管");
            return;
        }
        if (!map && ScoutPilot::canTrack(game, focusMotor)) {
            chase();
            return;
        }
        auto& seat = game.active();
        V p = map ? ui.scoutPoint(game) : seat.pos;
        const char* error = nullptr;
        if (map && game.luna.landed &&
            game.surveyClock(game.surveyBody()) / scanTime < Mapper::firstImage({ui.angle, ui.incline}))
            error = "该区域还没有测绘数据";
        else if (map && game.system == 2 &&
                 game.satellites[game.system] / scanTime < Mapper::firstImage(ui.destination(game)))
            error = "该区域还没有测绘数据";
        else if (map && game.luna.landed && !ui.moonWaypoint(game))
            error = "航点在月面地平线外";
        else if (flat(seat.pos, p) < 3.) {
            if (game.mode == Mode::Car) {
                for (double range : {game.alpine ? 53. : 138., 96., 65., 39., 24.}) {
                    error = s.engage(game, seat.pos + forward(seat.yaw) * range);
                    if (!error)
                        break;
                }
            } else if (!game.sailing())
                error = s.engage(game, seat.pos + forward(seat.yaw) * 280.);
            else {
                for (double reach : {140., 103., 72., 44., 26.}) {
                    error = s.engage(game, seat.pos + forward(seat.yaw) * reach);
                    if (!error)
                        break;
                }
            }
        } else
            error = s.engage(game, p);
        ui.actions.clear();
        if (error) {
            ui.refusedAt = ui.uiTime;
            ui.scoutNote = error;
            game.say(error);
        } else {
            if (map)
                closeMap();
            ui.refusedAt = -100.;
            if (game.mode == Mode::Car) {
                ui.driver.release();
                roadSearch.cancel();
                game.say("地形巡航    转向或刹车接管");
            } else
                game.say(game.sailing() ? "航点已设置    操舵或刹车接管" : "航点已设置    推杆接管");
        }
    }
    void startDriver() {
        if (ui.driver.engage(game, ui.road)) {
            if (ui.map)
                closeMap();
            game.say(ui.road.trail ? "地形巡航    WASD 或刹车接管" : "自动驾驶    WASD 或刹车接管");
        } else {
            ui.roadFailed = ui.uiTime;
            ui.roadLimited = false;
            game.say(ui.road.trail ? "无法进入越野路线    M 重新选点" : "请驶回公路或重新选路");
        }
    }
    void toggleDriver(bool onMap) {
        auto& d = ui.driver;
        if (d.pacing())
            d.release();
        if (d.engaged() || d.queued) {
            d.release();
            game.say("手动驾驶    J 恢复");
            ui.actions.clear();
            return;
        }
        if (ui.streetPick && !roadSearch.busy()) {
            game.say("M    请选择可通行的地面");
            return;
        }
        if (!onMap && !roadSearch.busy() && !ui.road.active() && inherited.active() && game.roadSeat() &&
            sourceMotor == game.traffic.fleet.current.key &&
            inherited.cue(game.car.pos, forward(game.car.yaw)).off < 5.7)
            ui.road = std::move(inherited);
        if (!onMap && !roadSearch.busy() && !ui.road.active())
            ui.road = garageCruise(game);
        if (roadSearch.busy() || !ui.road.active()) {
            if (!roadSearch.busy())
                selectRoad(onMap);
            d.queued = true;
            ui.actions.clear();
            game.say("正在规划自动驾驶路线");
            return;
        }
        startDriver();
    }
    void selectRoad(bool onMap, int pin = -1, bool street = false) {
        if (!ui.roadMode(game))
            return;
        ui.driver.release();
        const auto& pilot = game.active();
        V cursor = pin >= 0 ? ui.roadPins[pin] : onMap ? game.mapPoint(ui.destination(game)) : pilot.pos;
        if (!street && onMap && pin < 0 && ui.streetPick) {
            roadSearch.cancel();
            ui.streetPick = false;
            ui.roadFailed = -100.;
            ui.pointAway = false;
            ui.panX = ui.panZ = 0.;
            ui.actions.clear();
            game.say("已取消选点");
            return;
        }
        ui.streetPick = false;
        if (street || (pin < 0 && onMap && !ui.road.active() && ui.streetTap(game))) {
            ui.road = {};
            ui.streetPick = true;
            ui.roadFailed = -100.;
            ui.roadLimited = false;
            roadSearch.submit(pilot.pos, forward(pilot.yaw), cursor, false, true, false, &game, true);
            ui.actions.clear();
            return;
        }
        bool pick = pin < 0 && flat(pilot.pos, cursor) < 260.;
        if (pick && onMap && ui.pointAway && flat(cursor, Esplanade::cargo()) < 3.)
            pick = false;
        if (pick && onMap && ui.pointAway)
            for (const auto& b : berths())
                if (flat(b.start, cursor) < 3.) {
                    pick = false;
                    break;
                }
        ui.roadFailed = -100.;
        if (pin < 0 && (ui.cancelRoad(cursor, pilot.pos) || (pick && roadSearch.busy()))) {
            roadSearch.cancel();
            ui.streetPick = false;
            ui.road = {};
            game.say("已结束导航");
            return;
        }
        roadSearch.submit(pilot.pos, forward(pilot.yaw), cursor, pick, onMap, false, &game);
    }
    void clearJourney() {
        if (ui.journey.pending)
            roadSearch.cancel();
        ui.journey = {};
        ui.actions.clear();
        repaintTour = true;
    }
    void planJourney(int goal) {
        auto& t = ui.tour;
        clearJourney();
        if (t.ride != StreetTour::Drive) {
            t.ride = StreetTour::Drive;
            invalidateView();
        }
        auto& car = tourView().car;
        auto& trip = ui.journey;
        trip.target = goal;
        trip.pending = true;
        bool local = goal == StreetTour::localRoad;
        roadSearch.submit(car.pos, forward(car.yaw), townSites().at(local ? t.place : goal).pos, local, false,
                          true);
    }
    struct MoveResult {
        std::unique_ptr<Game> state;
        const char* issue = nullptr;
    };
    std::future<MoveResult> moveJob;
    void beginMove(bool fly) {
        if (!ui.canRelocate(game) || moveJob.valid())
            return;
        ui.drag = ui.mapTap = false;
        ui.actions.clear();
        ui.moveIssue = nullptr;
        ui.wheel = 0.;
        const auto point = ui.destination(game);
        try {
            auto state = std::make_unique<Game>(game);
            moveJob = std::async(std::launch::async, [copy = std::move(state), point, fly]() mutable {
                const auto issue = MapMove::place(*copy, point, fly);
                return MoveResult{std::move(copy), issue};
            });
            ui.movePending = true;
        } catch (...) {
            ui.moveIssue = "转运暂不可用";
            ui.moveFailed = ui.uiTime;
        }
    }
    void pollMove() {
        if (!moveJob.valid() || moveJob.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;
        const bool accept = ui.movePending && ui.canRelocate(game);
        ui.movePending = false;
        MoveResult result;
        try {
            result = moveJob.get();
        } catch (...) {
            result.issue = "转运暂不可用";
        }
        if (!accept)
            return;
        if (result.issue) {
            ui.moveIssue = result.issue;
            ui.moveFailed = ui.uiTime;
            return;
        }
        clearDrive();
        game = std::move(*result.state);
        ui.roadFocus = {1.e9, 0., 1.e9};
        ui.roadPins.clear();
        ui.refusedAt = -100.;
        closeMap();
        first = true;
    }
    void pollRoad() {
        RoadPlan plan;
        RouteChart chart;
        V origin;
        bool onMap = false;
        if (!roadSearch.poll(plan, origin, onMap, &chart))
            return;
        if (ui.journey.pending) {
            ui.journey.plan = std::move(plan);
            ui.journey.chart = std::move(chart);
            ui.journey.pending = false;
            repaintTour = true;
            return;
        }
        const auto& pilot = game.active();
        bool requested = ui.driver.queued;
        ui.driver.release();
        if (ui.title || !ui.roadMode(game) || flat(origin, pilot.pos) > 82.) {
            ui.streetPick = false;
            return;
        }
        // A distant city may have a valid route, but a vehicle deep in the
        // countryside still needs the terrain controller to reach a road.
        if (requested && !onMap && !ui.streetPick && game.roadSeat() && !roadSample(pilot.pos).paved() &&
            (!plan.active() || (plan.departure.empty() && plan.cue(pilot.pos, forward(pilot.yaw)).off > 26.))) {
            toggleScout(false);
            return;
        }
        if (!plan.active()) {
            ui.roadFailed = ui.uiTime;
            ui.roadLimited = plan.limit;
            ui.roadNote = plan.refusal();
            game.say(ui.streetPick ? ui.roadNote
                     : plan.limit  ? "路线搜索到达上限    M    请分段选点"
                                   : "附近没有连通的公路    M    移动准星选择城镇");
            return;
        }
        ui.streetPick = false;
        ui.road = std::move(plan);
        if (ui.drill.kind == Exercise::SpotPark && ui.road.pinned && flat(ui.road.pin, ui.drill.target) < .02 &&
            ui.drill.target != V{}) {
            ui.drill.target = ui.road.line.back();
            ui.drill.pinned = true;
        }
        if (onMap && ui.map && (ui.layer(game) == 0 || (ui.road.pinned && ui.layer(game) == 1)))
            ui.frameRoute(game);
        if (requested && game.mode == Mode::Car)
            startDriver();
        else
            game.say(ui.road.trail ? "越野航点    J 地形巡航"
                                   : ("公路导航    " + ui.road.destination + "    J 自动驾驶").c_str());
    }
    int prepared = -1, runningExercise = -1;
    unsigned visits = unsigned(std::chrono::steady_clock::now().time_since_epoch().count());
    bool fromPractice = false, fromTour = false;
    // A tour is paused. Leave the presented buffers alone until the
    // viewpoint, text, highlight or drawable changes. No copy of the
    // framebuffer or persistent view of a second city is needed.
    bool repaintTour = true, tourWarning = false;
    int tourWidth = 0, tourHeight = 0;
    bool tourOpen() const { return ui.title && ui.roaming && !ui.paused; }
    bool stillTour(int w, int h) const {
        return tourOpen() && !repaintTour && preview && w == tourWidth && h == tourHeight &&
               (ui.uiTime - ui.tourFail < 3.) == tourWarning;
    }
    void drawTour(Render& r, int w, int h) {
        r.draw(tourView(), w, h, nullptr, true);
        tourWidth = w;
        tourHeight = h;
        tourWarning = ui.uiTime - ui.tourFail < 3.;
        repaintTour = r.land.loading();
    }
    void invalidateView() {
        repaintTour = true;
        ui.drag = false;
        ui.actions.clear();
        previewGoal = {};
        preview.reset();
        prepared = -1;
    }
    void visitStreet(int id, bool park = false) {
        if (!(park ? ui.tour.selectPark(visits++) : ui.tour.select(id, visits++))) {
            ui.parkMiss = park;
            ui.tourFail = ui.uiTime;
            return;
        }
        clearJourney();
        ui.tourFail = -100.;
        ui.roaming = ui.keyFocus = true;
        invalidateView();
    }
    // Like the practice menu, use the selected game for preview and hand
    // that same simulation over to the player without relocating anything.
    const Game& tourView() {
        if (!preview) {
            preview = std::make_unique<Game>();
            ui.tour.start(*preview);
        }
        return *preview;
    }
    // A preview is paused. Keep the presented pixels until the highlighted
    // control, viewport or scene changes. No extra game or screenshot.
    struct Browser {
        int shown = -1, focus = -1, pending = -1;
        int width = 0, height = 0;
        unsigned repaints = 0, strips = 0;
        int detail = 12;
        bool relief = false;
        double since = 0.;
        bool ready = false, keys = false;
    } browser;
    // The static home camera and pause pages are also event-driven. Only
    // reuse the currently presented backplate. Changing scenes or opening
    // the live controller monitor invalidates it immediately.
    struct Held {
        int layer = 0, w = 0, h = 0, hit = 0, sky = 0;
        bool keys = false;
    } held;
    int staticLayer() const {
        if (ui.practiceOpen || ui.roaming || ui.map || ui.choosing() || ui.garage.active || ui.hangar.active ||
            ui.printer.active || ui.curve.active || game.factory)
            return 0;
        if (ui.paused)
            return ui.guide != 7 && !game.sensing() ? 2 : 0;
        return ui.title && ui.menuStill ? 1 : 0;
    }
    static bool completedFrame(const Render& r, int dest) {
        return (!r.stats.tiles || !r.land.loading()) && !r.lunarTiles.stream &&
               (!r.moonMesh.height || r.moonMesh.ready()) && (dest < 1 || dest > 2 || !r.skies[dest].pending());
    }
    bool reuseMenu(int width, int height) const {
        return held.layer && !repaintTour && held.w == width && held.h == height &&
               staticLayer() == held.layer && !ui.actions.empty();
    }
    bool stillMenu(int w, int h) const {
        return reuseMenu(w, h) && held.hit == ui.hit() && held.keys == ui.keyFocus;
    }
    void rememberMenu(const Render& r, const Game& view, int width, int height) {
        held.layer = (ui.title || ui.paused) ? staticLayer() : 0;
        if (!held.layer)
            return;
        held.sky = visibleSky(view);
        if (!completedFrame(r, held.sky)) {
            held.layer = 0;
            return;
        }
        held.w = width;
        held.h = height;
        held.hit = ui.hit();
        held.keys = ui.keyFocus;
        repaintTour = false;
    }
    static int visibleSky(const Game& scene) {
        if (scene.system)
            return scene.system;
        return (scene.orbit() || scene.powered() || scene.mode == Mode::Ship) ? scene.destination() : 0;
    }
    bool browsing() const { return ui.title && ui.practiceOpen && !ui.paused; }
    void pointAtExercise(int hit) {
        int id = hit - practicePick;
        if (id >= 0 && id < exerciseCount)
            ui.keyFocus = false;
        else
            id = -1;
        if (id == ui.exercise)
            id = -1;
        if (browser.pending != id) {
            browser.pending = id;
            browser.since = ui.uiTime;
        }
    }
    void settlePractice() {
        if (browser.pending < 0)
            return;
        if (!browsing() || ui.hit() != practicePick + browser.pending)
            browser.pending = -1;
        else if (ui.uiTime - browser.since >= .115) {
            ui.exercise = browser.pending;
            browser.pending = -1;
        }
    }
    bool unchangedPractice(int w, int h) const {
        return preview && browser.ready && prepared == ui.exercise && browser.shown == prepared &&
               browser.width == w && browser.height == h;
    }
    bool stillPractice(int w, int h) const {
        return browsing() && !repaintTour && unchangedPractice(w, h) && !ui.actions.empty() &&
               browser.keys == ui.keyFocus && browser.focus == ui.hit();
    }
    // A frozen preview consumes a bounded upload on each UI tick. Most
    // packets are incomplete strips of the same mip. Wait to draw again
    // until the sampler can actually see another level or the VBO is ready.
    bool pumpPractice(Render& r, int w, int h) {
        auto& tiles = r.lunarTiles;
        if (!browsing() || !preview || prepared != ui.exercise || browser.shown != prepared || browser.ready ||
            repaintTour || browser.width != w || browser.height != h || browser.keys != ui.keyFocus ||
            browser.focus != ui.hit() || ui.actions.empty() || !tiles.stream || tiles.stream->cancelled() ||
            browser.detail != tiles.level || browser.relief != r.moonMesh.ready())
            return false;
        if (r.moonMesh.height && !r.moonMesh.ready())
            r.moonMesh.prepare(true, false, r.moonMesh.mars);
        tiles.update(true);
        ++browser.strips;
        return true;
    }
    void drawPractice(Render& r, int w, int h) {
        if (unchangedPractice(w, h)) {
            r.repeatSurface(*preview, w, h);
        } else {
            auto& scene = practiceView();
            r.draw(scene, w, h, nullptr, true);
            ++browser.repaints;
            browser.width = w;
            browser.height = h;
            browser.shown = prepared;
            browser.detail = r.lunarTiles.level;
            browser.relief = r.moonMesh.ready();
            browser.ready = completedFrame(r, visibleSky(scene));
        }
        browser.keys = ui.keyFocus;
        browser.focus = ui.hit();
        repaintTour = false;
    }
    const Game& practiceView() {
        if (!preview || prepared != ui.exercise) {
            browser.ready = false;
            preview = std::make_unique<Game>();
            startExercise(*preview, Exercise(ui.exercise), visits, &previewGoal);
            prepared = ui.exercise;
        }
        return *preview;
    }
    void openExercise(int chosen) {
        ui.exercise = chosen;
        practiceView();
        game = std::move(*preview);
        if (chosen == int(Exercise::Roam) || chosen == int(Exercise::WorldPorts) ||
            chosen == int(Exercise::Backstreet) || chosen == int(Exercise::Country))
            ++visits;
        ui.drill.begin(Exercise(chosen), game, ui.road);
        if (chosen == int(Exercise::StreetScan) || chosen == int(Exercise::ValleySurvey)) {
            const bool drone = chosen == int(Exercise::ValleySurvey);
            game.kit.trail(++shutters, drone ? 3 : 1, drone ? game.drone.pos.y - game.body.pos.y : 0.);
        } else if (chosen == int(Exercise::CourierYard)) {
            game.toastTime = 0.;
        } else if (chosen == int(Exercise::BusStop)) {
            ui.streetPick = true;
            ui.roadFailed = -100.;
            roadSearch.submit(game.car.pos, forward(game.car.yaw), ui.drill.target, false, true, false, &game,
                              true);
        } else if (chosen == int(Exercise::CameraRun)) {
            if (auto error = ui.scout.follow(game, {game.traffic.vehicle(3)}))
                game.say(error);
        } else if (chosen == int(Exercise::SpotPark)) {
            game.kit.survey(++shutters);
            game.kit.yaw = 0.;
            game.kit.distance = 53.;
            game.kit.tilt = .94;
        }
        if (chosen == int(Exercise::RainSky))
            flyCamera();
        const bool pick = avenueDrive(Exercise(chosen));
        if ((previewGoal != V{} || pick) && game.roadSeat()) {
            ui.roadFailed = -100.;
            roadSearch.submit(game.car.pos, forward(game.car.yaw), previewGoal, pick, false);
        }
        previewGoal = {};
        preview.reset();
        prepared = -1;
        ui.lunarPractice = chosen == int(Exercise::Descent);
        if (chosen == int(Exercise::Print)) {
            ui.printer.order.product = Rover;
            ui.printer.begin(game);
        }
    }
    FlightDemo demo;
    bool fromTitle = false;
    bool fullscreen = false, first = true, readOnly = false;
    int wx = 0, wy = 0, ww = 0, wh = 0;
    double lastX = 0, lastY = 0;
    const Catalog& catalog;
    Controller(GLFWwindow* w, fs::path file, const Catalog& cat)
        : win(w), path(std::move(file)), catalog(cat) {}
    void character(unsigned code) {
        if ((!ui.map && !ui.roaming) || !ui.search || code < 32 || code == 127 || code == '/' ||
            code > 0xffff || (code >= 0xd800 && code <= 0xdfff) || ui.query.size() >= 30)
            return;
        repaintTour = true;
        ui.tourChoice = 0;
        if (code < 128)
            ui.query += char(code);
        else {
            if (code >= 2048) {
                ui.query += char(0xe0 | (code >> 12));
                ui.query += char(0x80 | ((code >> 6) & 63));
            } else
                ui.query += char(0xc0 | (code >> 6));
            ui.query += char(0x80 | (code & 63));
        }
    }
    bool menu() const {
        return ui.vehicles.active || ui.garage.active || ui.hangar.active || ui.curve.active ||
               ui.printer.active || ui.title || ui.map || ui.paused || game.factory;
    }
    void loadDesign(const fs::path& file) {
        if (game.relay.connected || file.extension() == ".relay") {
            if (!game.relay.connected)
                game.say("在港区按 Q 接管配送机器人后拖入模型");
            else if (file.extension() != ".relay")
                game.say("请拖入 .relay 参数文件");
            else
                game.say(game.relay.importWeights(file) ? "已载入策略    I 测试    L 继续训练"
                                                        : "模型参数无效，已保留当前策略");
            return;
        }
        if (ui.garage.active) {
            ui.garage.active = false;
            cursor();
        }
        if (tideJob.waiting()) {
            tideJob.cancel();
            releaseWait = true;
        }
        if (ui.title) {
            if (ui.search)
                key(GLFW_KEY_ESCAPE);
            key(GLFW_KEY_F12);
        }
        if (game.onRock()) {
            game.say("着陆器未配备打印机");
            return;
        }
        if (game.mode != Mode::Foot || game.phase != Phase::Ground || ui.map || game.factory) {
            game.say("步行时按 I 打开打印机");
            return;
        }
        ui.paused = ui.reset = false;
        if (!ui.printer.active) {
            ui.printer.begin(game);
            ui.actions.clear();
            cursor();
        }
        if (inputDesign.start(file, assets)) {
            ui.printer.stage = 1;
            ui.printer.reveal = true;
            ui.printer.report.clear();
        } else
            ui.printer.report = "已有模型在后台转换";
    }
    void pollDesign() {
        if (inputDesign.busy()) {
            ui.printer.stage = inputDesign.stage;
            Conversion result;
            if (inputDesign.poll(result)) {
                auto& d = ui.printer;
                d.stage = 0;
                if (result.error.empty())
                    d.imported(game, std::move(result.design));
                else
                    d.report = result.error;
                if (!d.active)
                    game.say(d.report.empty() ? "蓝图已就绪    /    I 打开打印机" : d.report.c_str());
            }
        }
    }
    bool flightPointer() const {
        return !menu() && game.powered() && !game.atPanel() &&
               (ui.livePlot(game) || (!ui.hidden && game.tracking()));
    }
    bool measuring() const { return !menu() && game.sensing() && game.kit.hold; }
    bool rotated = false;
    bool pointer() const {
        return game.relay.connected || menu() || game.atPanel() || flightPointer() || measuring();
    }
    void setLever(double amount) {
        if (!flightPointer())
            return;
        if (ui.stick.absolute)
            ui.stick.block();
        auto& l = game.launch;
        if (l.guided)
            l.enableGuide(false);
        l.setPower(amount);
    }
    void turnFlight(double dx, double dy) {
        double factor = .1 * ui.sensitivity;
        if (ui.livePlot(game)) {
            auto& p = ui.plot;
            p.touched = true;
            p.angle = wrap(p.angle - dx * .004 * factor);
            p.tilt = std::clamp(p.tilt - dy * .004 * factor, -1.48, 1.48);
        } else if (game.tracking()) {
            game.panShip = wrap(game.panShip - dx * .0033 * factor);
            game.tiltShip = std::clamp(game.tiltShip - dy * .0033 * factor, -1.33, 1.65);
        }
    }
    void panFlight(int action) { ui.pad.right = flightPointer() && action == GLFW_PRESS && !ui.pad.drag; }
    bool scrollFlight(double delta) {
        if (!flightPointer() || !delta)
            return false;
        int hit = ui.hit();
        if (hit == ascentLever) {
            setLever(game.launch.throttle + delta * (game.launch.axes.fine ? .005 : .025));
            return true;
        }
        if (hit == ascentGoal && !game.launch.running) {
            key(delta > 0. ? GLFW_KEY_UP : GLFW_KEY_DOWN);
            return true;
        }
        if (hit >= ascentWarp && hit < ascentWarp + 4) {
            key(delta > 0. ? GLFW_KEY_PERIOD : GLFW_KEY_COMMA);
            return true;
        }
        return false;
    }
    void seat(bool focus) {
        ui.deck = {};
        ui.actions.clear();
        ui.drag = false;
        game.lookDown = focus;
        if (focus) {
            ui.guided = false;
            game.observe(false);
            game.external = false;
            game.flight.mouse = {};
        }
        cursor();
    }
    void cursor() {
        ui.actions.clear();
        ui.pad = {};
        if (measuring())
            ui.drag = false;
        ui.stick.block();
        if (menu()) {
            game.observe(false);
            holdSince = -1.;
        }
        glfwSetInputMode(win, GLFW_CURSOR, pointer() ? GLFW_CURSOR_NORMAL : GLFW_CURSOR_DISABLED);
        first = true;
    }
    double nextScan = 0.;
    void stickKeys(double dt) {
        auto& s = ui.stick;
        if (menu() || game.atPanel()) {
            if (ui.paused && s.enabled && s.device.mapped && s.pressedOnce(Stick::Start) && s.learn < 0 &&
                s.calibration != Stick::Capture)
                key(GLFW_KEY_ESCAPE);
            s.block();
            return;
        }
        if (!s.latch(game) || !s.device.mapped)
            return;
        auto fire = [&](int button) { return s.pressedOnce(button); };
        int cmd = -1;
        if (fire(Stick::Start))
            cmd = GLFW_KEY_ESCAPE;
        else if (fire(Stick::Y))
            cmd = game.mode == Mode::Ship ? GLFW_KEY_V : GLFW_KEY_TAB;
        else if (game.roadSeat() && fire(Stick::North))
            cmd = GLFW_KEY_Y;
        else if (game.paired() && fire(Stick::South))
            cmd = GLFW_KEY_V;
        else if (game.roadSeat() && fire(Stick::West))
            cmd = GLFW_KEY_J;
        else if (game.flyingCamera()) {
            if (fire(Stick::B))
                cmd = GLFW_KEY_V;
        } else if (game.mode == Mode::Drone) {
            if (fire(Stick::A))
                cmd = GLFW_KEY_X;
            else if (fire(Stick::X))
                cmd = GLFW_KEY_Z;
            else if (fire(Stick::B))
                cmd = GLFW_KEY_V;
            else if (fire(Stick::RB))
                cmd = GLFW_KEY_F;
            else if (fire(Stick::West))
                cmd = GLFW_KEY_G;
            else if (fire(Stick::East))
                cmd = GLFW_KEY_K;
            else if (game.quad.fpv && (fire(Stick::North) || fire(Stick::South)))
                game.quad.tilt(fire(Stick::North) ? 5 : -5);
        } else if (game.mode == Mode::Foot) {
            if (fire(Stick::X))
                cmd = GLFW_KEY_E;
            else if (fire(Stick::North))
                cmd = GLFW_KEY_V;
            else if (fire(Stick::East))
                cmd = GLFW_KEY_C;
            else if (fire(Stick::South))
                cmd = GLFW_KEY_K;
        } else if (game.sailing()) {
            if (fire(Stick::X))
                cmd = GLFW_KEY_E;
            else if (fire(Stick::North))
                cmd = GLFW_KEY_B;
        } else if (game.mode == Mode::Car) {
            if (fire(Stick::X))
                cmd = GLFW_KEY_Z;
            else if (fire(Stick::East))
                cmd = GLFW_KEY_C;
        } else {
            if (fire(Stick::A) && (game.powered() || game.entering()))
                cmd = GLFW_KEY_SPACE;
            else if (fire(Stick::B) && (game.powered() || game.onThrusters()))
                cmd = GLFW_KEY_X;
            else if (fire(Stick::X) && game.deep())
                cmd = GLFW_KEY_Z;
            else if (game.deep() && (fire(Stick::East) || fire(Stick::West)))
                cmd = GLFW_KEY_1 + std::clamp(game.drive.gear + (fire(Stick::East) ? 1 : -1), 0, 3);
        }
        if (cmd >= 0) {
            auto mode = game.mode;
            key(cmd);
            if (game.mode != mode || menu() || game.atPanel())
                s.block();
            return;
        }
        if (game.paired()) {
            if (!game.flyingCamera())
                cameraPilot.orbit(s.value[Stick::Roll] * dt * 2.42, s.value[Stick::Pitch] * dt * 1.25);
        } else if ((game.mode == Mode::Foot || game.mode == Mode::Car) && !ui.guided)
            game.look(s.value[Stick::Roll] * dt * 2.6, s.value[Stick::Pitch] * dt * 1.9);
    }
    void pollStick(double now, double dt) {
        auto& s = ui.stick;
        bool page = ui.paused && ui.guide == 7;
        if (!page && (s.learn >= 0 || s.calibration == Stick::Capture)) {
            s.learn = -1;
            s.calibration = Stick::Off;
            s.block();
        }
        if (!page && !s.enabled)
            return;
        if (!s.present() && now < nextScan)
            return;
        nextScan = now + .65;
        bool live = s.enabled;
        int binding = s.learn;
        if (!s.poll()) {
            if (live && !menu()) {
                if (game.atPanel())
                    seat(false);
                key(GLFW_KEY_ESCAPE);
                game.say("遥控器已断开   /   键盘可继续操作");
            }
            return;
        }
        if (binding >= 0 && s.learn < 0)
            ui.preferencesDirty = true;
        stickKeys(dt);
    }
    fs::path explorationSlot() const {
        auto separate = path;
        separate.replace_extension(".explore.sav");
        return separate;
    }
    void clearDrive() {
        endFlightCamera();
        roadSearch.cancel();
        ui.driver.release();
        ui.scout.release();
        ui.streetPick = false;
        ui.road = {};
        inherited = {};
        sourceMotor = {};
        focusMotor = {};
        ui.roadFailed = -100.;
        ui.actions.clear();
    }
    void store(bool manual) {
        if (ui.title)
            return;
        if (suspended && ui.exploring) {
            if (!manual)
                return;
            auto file = explorationSlot();
            std::error_code ec;
            if ((fs::exists(file, ec) && !std::make_unique<Game>()->load(file)) || ec) {
                game.say("自由存档无法读取，已保留原文件");
                return;
            }
            if (game.save(file, true)) {
                ui.hasExploration = true;
                game.say("已保存自由探索    F9 读取");
            } else
                game.say("自由探索保存失败，已保留上一份记录");
            return;
        }
        if (suspended) {
            if (manual)
                game.say("练习不写入存档   /   F6 返回");
            return;
        }
        if (readOnly) {
            if (manual)
                game.say("现有记录异常，已保留原文件");
            return;
        }
        if (!game.save(path, manual)) {
            game.say("无法写入存档");
            return;
        }
        if (manual)
            game.say("已保存");
    }
    void resume() {
        if (suspended && ui.exploring) {
            auto file = explorationSlot();
            std::error_code ec;
            if (!fs::exists(file, ec))
                game.say("未找到自由存档    F5 保存");
            else if (!game.load(file))
                game.say("无法读取自由存档，已保留当前进度");
            else {
                ui.hasExploration = true;
                game.touring = true;
                clearDrive();
                game.say("已恢复自由探索    F6 返回");
                cursor();
            }
            return;
        }
        if (suspended) {
            game.say("F6 退出试飞后再读档");
            return;
        }
        if (fs::exists(path)) {
            if (!game.load(path)) {
                readOnly = true;
                game.say("记录无法读取，已暂停自动保存");
            } else {
                readOnly = false;
                clearDrive();
            }
        } else
            game.say("尚无存档");
    }
    void toggleFullscreen() {
        fullscreen = !fullscreen;
        ui.screenFull = fullscreen;
        if (fullscreen) {
            glfwGetWindowPos(win, &wx, &wy);
            glfwGetWindowSize(win, &ww, &wh);
            GLFWmonitor* m = glfwGetPrimaryMonitor();
            auto v = glfwGetVideoMode(m);
            glfwSetWindowMonitor(win, m, 0, 0, v->width, v->height, v->refreshRate);
        } else
            glfwSetWindowMonitor(win, nullptr, wx, wy, ww, wh, 0);
        glfwSwapInterval(1);
        first = true;
    }
    void refreshMap(bool secondary = false) {
        ui.surveying = false;
        ui.gatePlot = game.deep() && game.drive.gateTarget;
        ui.alternate = secondary;
        ui.detail = ui.flatMap = ui.lunar = ui.forecast = false;
        ui.orbitScale = 0;
        ui.resetView(game);
        ui.actions.clear();
    }
    void closeMap() {
        ui.movePending = false;
        ui.moveIssue = nullptr;
        ui.surveying = false;
        ui.planning = false;
        ui.handle = -1;
        ui.mapTap = false;
        ui.map = ui.search = ui.drag = false;
        ui.actions.clear();
        cursor();
    }
    double holdSince = -1.;
    bool wheel(int trigger, bool held) {
        auto& a = ui.wheelMenu;
        if (a.active) {
            if (!held && trigger == wheelSource)
                endWheel(true);
            return true;
        }
        if (!held || ui.guided || pointer() || !game.fieldView() || tideJob.waiting())
            return false;
        a.start(game, ui, focusMotor);
        wheelSource = trigger;
        glfwGetCursorPos(win, &lastX, &lastY);
        first = false;
        return true;
    }
    int wheelSource = -1;
    void endWheel(bool commit) {
        auto& a = ui.wheelMenu;
        int choice = commit && a.index >= 0 ? a.choices[a.index].key : 0;
        focusMotor = a.focus;
        a.close();
        wheelSource = -1;
        first = true;
        if (!choice)
            return;
        // Number 4 also selects a hull in the wave exercise. The dial
        // explicitly names a survey, so use the instrument in this case.
        if (choice == GLFW_KEY_4 && !game.sensing() && ui.trial && runningExercise == int(Exercise::Swell)) {
            game.kit.survey(++shutters);
            cursor();
            focusMotor = {};
        } else
            key(choice);
    }
    // The transfer key uses the original MotorID, even if the angular
    // reticle or a following drone was pointing at a different vehicle.
    void finishPick(int k) {
        auto& pick = ui.vehicles;
        const auto* selected = pick.selected();
        if (k && !selected)
            return;
        if (k == GLFW_KEY_V && !ScoutPilot::canTrack(game, selected->motor))
            return;
        auto target = selected ? selected->motor : MotorTarget{};
        pick.close();
        if (k) {
            focusMotor = target;
            if (k == GLFW_KEY_V)
                chase();
            else {
                transfer(true);
                if (k == GLFW_KEY_J && game.mode == Mode::Car) {
                    const auto id = target.unit.skin.key;
                    if (target.unit.skin.printed() ? uint64_t(game.work.pilot) == id.id
                                                   : game.roadSeat() && game.roadSkin().key == id) {
                        if (ScoutPilot::available(game))
                            toggleScout(false);
                        else
                            toggleDriver(false);
                    }
                }
            }
        }
        cursor();
    }
    bool freshGarage = false;
    int drawnWidth = 0, drawnHeight = 0, garageHover = -1;
    bool stillWheel(int width, int height) const {
        if (ui.garage.active)
            return freshGarage && width == drawnWidth && height == drawnHeight && ui.hit() == garageHover;
        auto& pick = ui.vehicles;
        if (pick.active)
            return !pick.dirty && pick.width == width && pick.height == height;
        const auto& a = ui.wheelMenu;
        return a.active && !a.dirty && width == a.width && height == a.height;
    }
    void drawWheelScene(Render& r, int width, int height) {
        auto& p = ui.vehicles;
        if (p.active) {
            if (p.width == width && p.height == height)
                r.repeatSurface(game, width, height);
            else {
                auto key = p.selected() ? p.selected()->motor.unit.skin.key : focusMotor.unit.skin.key;
                r.draw(game, width, height);
                if (key.source == MotorSource::None)
                    key = r.stats.vehicle.unit.skin.key;
                p.sampleRoad(r, game, width, height, key);
            }
            p.dirty = false;
            return;
        }
        auto& a = ui.wheelMenu;
        if (width == a.width && height == a.height)
            r.repeatSurface(game, width, height);
        else
            r.draw(game, width, height);
        a.width = width;
        a.height = height;
        a.dirty = false;
    }
    void releaseKey(int k, double now) {
        if (k == GLFW_KEY_LEFT_ALT && wheel(k, false))
            return;
        if (k != GLFW_KEY_T || holdSince < 0.)
            return;
        bool toggle = now - holdSince < .23;
        holdSince = -1.;
        if (toggle && game.powered() && !menu() && !game.launch.axes.classic) {
            auto& l = game.launch;
            l.selectHold(l.axes.hold ? Ascent::Axes::Off : Ascent::Axes::Damping);
            game.say(l.axes.hold ? "SAS    稳定" : "SAS    关闭    松杆保留角速度");
        }
    }
    void toggleRelay() {
        auto& a = game.relay;
        // Different players can sample different first rollouts without
        // collecting a device ID or sending a seed in an exported update.
        if (!a.enabled && !a.episodes && a.seed == 5731u)
            a.seed ^= uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
        a.set(a.enabled ? Relay::Manual : Relay::Learn);
    }
    void exportRelay() {
        if (!game.relay.episodes) {
            game.say("尚无完整训练结果    L 开始训练");
            return;
        }
        auto file =
            path.parent_path() /
            ("relay-" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) + ".json");
        game.say(game.relay.write(file) ? "梯度已导出到存档目录" : "导出失败");
    }
    bool yardKey(int k) {
        auto& bot = game.relay;
        if (!bot.connected) {
            if (k != GLFW_KEY_Q || menu() || !game.atYard() || game.sensing() || ui.guided || ui.choosing() ||
                tideJob.waiting())
                return false;
            bot.connected = true;
            bot.chase = false;
            ui.hidden = false;
            game.toastTime = 0.;
            cursor();
            return true;
        }
        if (k >= yardCell && k < yardCell + Relay::cells) {
            if (!bot.destination(k - yardCell))
                game.say("请选择空闲格");
            else
                game.toastTime = 0.;
            return true;
        }
        switch (k) {
        case GLFW_KEY_F6:
        case GLFW_KEY_F11:
        case GLFW_KEY_F4:
        case GLFW_KEY_F8:
        case GLFW_KEY_F2:
            return false;
        case GLFW_KEY_F5:
            store(true);
            break;
        case GLFW_KEY_F9:
            resume();
            cursor();
            break;
        case GLFW_KEY_Q:
        case GLFW_KEY_ESCAPE:
            bot.connected = bot.chase = false;
            bot.queued = -1;
            if (bot.testing)
                bot.set(Relay::Manual);
            if (bot.enabled)
                game.say("本地训练继续    L 停止    Q 查看");
            else if (bot.automatic)
                game.say("自动配送继续    Q 查看");
            else
                game.toastTime = 0.;
            cursor();
            break;
        case GLFW_KEY_W:
        case GLFW_KEY_UP:
            bot.steer(2);
            break;
        case GLFW_KEY_S:
        case GLFW_KEY_DOWN:
            bot.steer(3);
            break;
        case GLFW_KEY_D:
        case GLFW_KEY_RIGHT:
            bot.steer(0);
            break;
        case GLFW_KEY_A:
        case GLFW_KEY_LEFT:
            bot.steer(1);
            break;
        case GLFW_KEY_TAB:
            bot.chase = !bot.chase;
            break;
        case GLFW_KEY_SPACE:
            bot.set(Relay::Manual);
            bot.queued = -1;
            break;
        case GLFW_KEY_J:
            bot.set(bot.automatic ? Relay::Manual : Relay::Route);
            break;
        case GLFW_KEY_L:
            toggleRelay();
            break;
        case GLFW_KEY_I:
            bot.set(bot.testing ? Relay::Manual : Relay::Evaluate);
            break;
        case GLFW_KEY_F7:
            exportRelay();
            break;
        }
        return true;
    }
    void key(int k) {
        if (ui.movePending) {
            if (k == GLFW_KEY_ESCAPE || k == GLFW_KEY_M || k == GLFW_KEY_BACKSPACE) {
                ui.movePending = false;
                ui.actions.clear();
            }
            return;
        }
        if (!ui.title && (game.relay.connected || k == GLFW_KEY_Q) && yardKey(k))
            return;
        if (ui.vehicles.active) {
            if (k == GLFW_KEY_ESCAPE || k == GLFW_KEY_BACKSPACE || k == GLFW_KEY_1)
                finishPick(0);
            else if (k == GLFW_KEY_F || k == GLFW_KEY_O || k == GLFW_KEY_ENTER || k == GLFW_KEY_J ||
                     k == GLFW_KEY_V)
                finishPick(k);
            else if (k == GLFW_KEY_LEFT || k == GLFW_KEY_UP || k == GLFW_KEY_RIGHT || k == GLFW_KEY_DOWN ||
                     k == GLFW_KEY_TAB)
                ui.vehicles.cycle(k == GLFW_KEY_LEFT || k == GLFW_KEY_UP ? -1 : 1);
            return;
        }
        if (k == GLFW_KEY_LEFT_ALT && wheel(k, true))
            return;
        if (ui.wheelMenu.active) {
            auto& a = ui.wheelMenu;
            if (k == GLFW_KEY_ESCAPE || k == GLFW_KEY_BACKSPACE)
                endWheel(false);
            else if (k == GLFW_KEY_ENTER)
                endWheel(true);
            else if (k == GLFW_KEY_LEFT || k == GLFW_KEY_RIGHT || k == GLFW_KEY_UP || k == GLFW_KEY_DOWN) {
                if (a.index < 0)
                    a.select(k == GLFW_KEY_UP ? 0 : k == GLFW_KEY_RIGHT ? 2 : k == GLFW_KEY_DOWN ? 4 : 6);
                else
                    a.select(a.index + ((k == GLFW_KEY_RIGHT || k == GLFW_KEY_DOWN) ? 1 : -1));
            }
            return;
        }
        if (tideJob.waiting()) {
            if (k == GLFW_KEY_ESCAPE) {
                tideJob.cancel();
                releaseWait = true;
                game.say("已取消快进");
            }
            return;
        }
        repaintTour = true;
        if (tourOpen())
            ui.drag = false;
        bool old = pointer();
        bool plot = ui.livePlot(game);
        // A subsequent hand motion must never undo an explicit cutoff.
        if (ui.pad.drag && (k == GLFW_KEY_X || k == GLFW_KEY_Z || k == GLFW_KEY_F || k == GLFW_KEY_SPACE ||
                            k == GLFW_KEY_BACKSPACE || k == GLFW_KEY_ESCAPE))
            ui.pad.drag = 0;
        handleKey(k);
        // Staging, escape and switching between cab and tracking may
        // change the mouse policy even when no menu was opened.
        if (pointer() != old)
            cursor();
        else if (plot != ui.livePlot(game)) {
            ui.actions.clear();
            ui.pad = {};
        }
    }
    void handleKey(int k) {
        if (ui.garage.active) {
            freshGarage = false;
            auto& a = ui.garage;
            if (k == GLFW_KEY_G && !game.freeDrive) {
                game.setFreeDrive(true);
                a.notice.clear();
            } else if (k == GLFW_KEY_ENTER || k == GLFW_KEY_J) {
                const auto former = game.car.pos;
                const bool driving = game.roadSeat();
                const int current = driving                    ? game.roadSkin().body()
                                    : game.mode == Mode::Drone ? int(game.quad.type) + MotorSkin::Count
                                                               : -1;
                bool keep = game.freeDrive && a.edited && a.selected == current && a.paint == a.factoryPaint;
                if (const char* reason = keep ? nullptr : game.chooseRide(a.selected, a.finish())) {
                    a.notice = reason;
                } else {
                    if (a.edited) {
                        game.setups = a.draft;
                        ui.comfort = false;
                        game.say("已应用直控调校    G 切换响应");
                    }
                    a.active = false;
                    if (driving && game.roadSeat() && flat(former, game.car.pos) < .1) {
                        ui.scout.release();
                        ui.driver.release();
                        focusMotor = {};
                    } else
                        clearDrive();
                    if (k == GLFW_KEY_J) {
                        if (ScoutPilot::available(game))
                            toggleScout(false);
                        else if (game.roadSeat() && ui.roadMode(game))
                            toggleDriver(false);
                    }
                }
            } else
                a.action(k);
            ui.actions.clear();
            ui.drag = false;
            return;
        }
        if (ui.hangar.active) {
            ui.hangar.action(game, k);
            ui.actions.clear();
            ui.drag = false;
            if (!ui.hangar.active)
                cursor();
            return;
        }
        if (ui.curve.active) {
            ui.curve.action(game, k);
            if (!ui.curve.active) {
                ui.actions.clear();
                cursor();
            }
            return;
        }
        if (game.atPanel() && !menu()) {
            if (k >= lever && k < cruiseKey + 16) {
                ui.deck.action(game, k, ui.pointerY * ui.canvasY, ui.canvasY);
                return;
            }
            if (k == GLFW_KEY_TAB || k == GLFW_KEY_ESCAPE ||
                (k == GLFW_KEY_X && !game.onThrusters() && !game.powered())) {
                seat(false);
                return;
            }
            if (k == GLFW_KEY_M || k == GLFW_KEY_O || k == GLFW_KEY_V || k == GLFW_KEY_F1 || k == GLFW_KEY_F6 ||
                k == GLFW_KEY_F9 || k == GLFW_KEY_F10 || k == GLFW_KEY_F12 ||
                (k == GLFW_KEY_R && (!game.powered() || game.launch.axes.classic)) ||
                (k == GLFW_KEY_BACKSPACE && game.powered()) || k == GLFW_KEY_U || k == GLFW_KEY_J ||
                (k == GLFW_KEY_H && game.system == 1 && game.deep()) || (k == GLFW_KEY_L && game.onThrusters()))
                seat(false);
        }
        if ((ui.map || ui.roaming) && ui.search) {
            if (k == GLFW_KEY_ESCAPE) {
                ui.search = false;
                ui.actions.clear();
                ui.query.clear();
            } else if (k == GLFW_KEY_BACKSPACE && !ui.query.empty()) {
                size_t i = ui.query.size() - 1;
                while (i && (uint8_t(ui.query[i]) & 0xc0) == 0x80)
                    --i;
                ui.query.resize(i);
                ui.tourChoice = 0;
            } else if (ui.roaming) {
                const auto& cities = ui.tourChoices();
                int count = int(cities.size());
                if (count && (k == GLFW_KEY_UP || k == GLFW_KEY_DOWN)) {
                    ui.tourChoice = (ui.tourChoice + (k == GLFW_KEY_DOWN ? 1 : count - 1)) % count;
                } else if (k == GLFW_KEY_ENTER || (k >= townResult && k < townResult + 5)) {
                    int choice = k == GLFW_KEY_ENTER ? ui.tourChoice : k - townResult;
                    if (choice < count) {
                        int id = cities[choice];
                        if (ui.journey.choose)
                            planJourney(id);
                        else
                            visitStreet(id);
                        ui.search = false;
                        ui.actions.clear();
                    }
                }
            } else if (!game.orbit() && !game.system &&
                       (k == GLFW_KEY_ENTER || (k >= townResult && k < townResult + 5))) {
                const auto& found = matchPlace(ui.query);
                size_t n = k == GLFW_KEY_ENTER ? 0 : size_t(k - townResult);
                if (n < found.size()) {
                    auto place = townSites()[found[n]].location;
                    ui.search = ui.alternate = ui.flatMap = ui.drag = false;
                    ui.pointAway = true;
                    ui.panX = ui.panZ = ui.wheel = 0.;
                    ui.angle = place.lon;
                    ui.incline = place.lat;
                    ui.zoom = 2.39;
                    ui.actions.clear();
                }
            } else if (k == GLFW_KEY_ENTER) {
                // A commit and Enter can arrive in a single poll interval.
                int result = catalog.lookup(ui.query);
                if (result >= 0) {
                    ui.star = result;
                    ui.search = false;
                    ui.zoom = 1.32;
                }
            } else if (game.orbit() && k >= pickStar) {
                ui.star = k - pickStar;
                ui.search = false;
            }
            return;
        }
        if (k == GLFW_KEY_F11) {
            toggleFullscreen();
            return;
        }
        if (inputDesign.busy() &&
            (k == GLFW_KEY_F6 || k == GLFW_KEY_F10 || k == GLFW_KEY_F12 || k == GLFW_KEY_F9 ||
             (k == GLFW_KEY_N && ui.paused) || (k == GLFW_KEY_BACKSPACE && ui.printer.active))) {
            inputDesign.stop = true;
            game.say("正在结束导入");
            return;
        }
        if (ui.printer.active && k != GLFW_KEY_F6 && k != GLFW_KEY_F12 && k != GLFW_KEY_F10) {
            if (k == GLFW_KEY_Y && ui.trial && !ui.printer.subject && ui.printer.order.product == JetPod &&
                ui.printer.order.socket == Loose && !game.site() && !game.outpost() &&
                flat(game.body.pos, initial) < 55. && game.body.pos.x > -11.) {
                game.waterTrial();
                ui.printer.dirty = true;
                ui.printer.report = "已到下水坡    /    Enter 打印";
            } else if (k == GLFW_KEY_B && game.mode == Mode::Foot)
                loadDesign(assets / "data" / "designs" / "Saddle.obj");
            else
                ui.printer.action(game, k);
            ui.actions.clear();
            ui.drag = false;
            if (!ui.printer.active)
                cursor();
            return;
        }
        int chosen = -1;
        if (ui.title && !ui.paused && ui.roaming) {
            if (k == GLFW_KEY_F2 || (ui.hidden && k == GLFW_KEY_ESCAPE)) {
                ui.hidden = !ui.hidden;
                ui.actions.clear();
                return;
            }
            if (k == GLFW_KEY_HOME) {
                ui.tour.views[ui.tour.camera()] = {};
                invalidateView();
                return;
            }
            if (k == GLFW_KEY_ESCAPE || k == GLFW_KEY_BACKSPACE) {
                if (k == GLFW_KEY_BACKSPACE && ui.journey.selected()) {
                    clearJourney();
                    return;
                }
                clearJourney();
                ui.hidden = false;
                ui.roaming = false;
                ui.titleItem = 3;
                ui.keyFocus = true;
                invalidateView();
                return;
            }
            if (k == GLFW_KEY_SLASH || k == GLFW_KEY_TAB) {
                ui.hidden = false;
                ui.search = true;
                ui.journey.choose = k == GLFW_KEY_TAB;
                if (ui.journey.choose)
                    ui.journey.nearby = ui.tour.nearbyGoals(&ui.journey.estimate);
                ui.tourChoice = 0;
                ui.query.clear();
                ui.actions.clear();
                return;
            }
            if (k == GLFW_KEY_R || k == GLFW_KEY_SPACE || k == GLFW_KEY_P) {
                visitStreet(k == GLFW_KEY_R ? -1 : ui.tour.place, k == GLFW_KEY_P);
                return;
            }
            if (k == GLFW_KEY_ENTER || (k == GLFW_KEY_J && ui.journey.plan.active())) {
                if (ui.journey.selected() && !ui.journey.plan.active())
                    return;
                chosen = int(Exercise::Backstreet);
            } else if (k != GLFW_KEY_F12 && k != GLFW_KEY_F4) {
                auto& t = ui.tour;
                if (k == GLFW_KEY_T)
                    t.light = (t.light + 1) % 5;
                else if (k == GLFW_KEY_3 && t.ride == StreetTour::Fly)
                    t.overhead = !t.overhead;
                else if (k >= GLFW_KEY_1 && k <= GLFW_KEY_3)
                    t.ride = StreetTour::Ride(k - GLFW_KEY_1);
                else if (k == GLFW_KEY_LEFT || k == GLFW_KEY_RIGHT)
                    t.ride = StreetTour::Ride((int(t.ride) + (k == GLFW_KEY_LEFT ? 2 : 1)) % 3);
                else
                    return;
                if (t.ride != StreetTour::Drive && ui.journey.selected())
                    clearJourney();
                invalidateView();
                return;
            }
        } else if (ui.title && !ui.paused && ui.practiceOpen) {
            browser.pending = -1;
            if (k == GLFW_KEY_ESCAPE || k == GLFW_KEY_BACKSPACE) {
                ui.practiceOpen = false;
                ui.titleItem = 2;
                ui.keyFocus = true;
                ui.actions.clear();
                preview.reset();
                return;
            }
            if (k >= practiceGroup && k < practiceGroup + exerciseGroups) {
                ui.selectGroup(k - practiceGroup);
                ui.actions.clear();
                return;
            }
            if (k == GLFW_KEY_RIGHT || k == GLFW_KEY_D || k == GLFW_KEY_LEFT || k == GLFW_KEY_A ||
                k == GLFW_KEY_TAB) {
                ui.page(k == GLFW_KEY_LEFT || k == GLFW_KEY_A ? -1 : 1);
                ui.keyFocus = true;
                ui.actions.clear();
                return;
            }
            if (k == GLFW_KEY_UP || k == GLFW_KEY_DOWN || k == GLFW_KEY_W || k == GLFW_KEY_S) {
                ui.selectRow(ui.choice() + (k == GLFW_KEY_UP || k == GLFW_KEY_W ? -1 : 1));
                ui.keyFocus = true;
                return;
            }
            if (k >= practicePick && k < practicePick + exerciseCount)
                chosen = k - practicePick;
            else if (k == GLFW_KEY_ENTER || k == practiceBegin || k == GLFW_KEY_SPACE)
                chosen = ui.exercise;
            else if (k >= GLFW_KEY_1 && k < GLFW_KEY_1 + exercisesPerGroup)
                chosen = ui.group() * exercisesPerGroup + k - GLFW_KEY_1;
        } else if (ui.title && !ui.paused) {
            int n = int(ui.startKeys.size());
            if (k == GLFW_KEY_UP || k == GLFW_KEY_W || k == GLFW_KEY_DOWN || k == GLFW_KEY_S) {
                ui.titleItem = (ui.titleItem + n + ((k == GLFW_KEY_UP || k == GLFW_KEY_W) ? -1 : 1)) % n;
                ui.keyFocus = true;
                return;
            }
            if (k == GLFW_KEY_ENTER && ui.keyFocus)
                k = ui.startKeys[ui.titleItem];
            if (k == GLFW_KEY_R) {
                visitStreet(-1);
                return;
            }
            if (k == GLFW_KEY_TAB) {
                ui.practiceOpen = true;
                ui.keyFocus = true;
                ui.actions.clear();
                return;
            }
        }
        if (ui.paused && ui.reset && k != GLFW_KEY_N && k != GLFW_KEY_ESCAPE && k != GLFW_KEY_F1)
            return;
        if (k == GLFW_KEY_F10 && suspended) {
            if (ui.guided) {
                ui.guided = false;
                game.say("已接管   /   F6 返回");
            }
            return;
        }
        if (chosen >= 0 || k == GLFW_KEY_F6 || k == GLFW_KEY_F10 || k == GLFW_KEY_F12 ||
            (ui.title && !ui.paused && (k == GLFW_KEY_F7 || k == GLFW_KEY_E || k == GLFW_KEY_L))) {
            roadSearch.cancel();
            ui.driver.release();
            ui.scout.release();
            if (ui.journey.pending)
                clearJourney();
            ui.printer = Printer{};
            ui.actions.clear();
            ui.guided = false;
            endFlightCamera();
            if (!suspended) {
                store(false);
                fromTitle = ui.title;
                fromPractice = fromTitle && ui.practiceOpen;
                fromTour = fromTitle && ui.roaming;
                ui.exploring = (fromTitle && k == GLFW_KEY_E && chosen < 0) ||
                               (fromTour && chosen == int(Exercise::Backstreet));
                ui.title = ui.practiceOpen = ui.lunarPractice = ui.roaming = false;
                suspendedRoad = std::move(ui.road);
                ui.streetPick = false;
                ui.road = {};
                suspended = std::make_unique<Game>(std::move(game));
                if (chosen < 0 && k != GLFW_KEY_E && k != GLFW_KEY_F10)
                    chosen = int(k == GLFW_KEY_F7    ? Exercise::Launch
                                 : k == GLFW_KEY_F12 ? Exercise::Print
                                 : k == GLFW_KEY_L   ? Exercise::Descent
                                                     : Exercise::Orbit);
                runningExercise = chosen;
                if (fromTour && chosen == int(Exercise::Backstreet)) {
                    tourView();
                    game = std::move(*preview);
                    game.setFreeDrive(true);
                    invalidateView();
                    if (ui.journey.plan.active()) {
                        // Transfer the original polyline. It can be replaced or cancelled
                        // in the car without changing the suspended expedition.
                        ui.road = std::move(ui.journey.plan);
                        ui.journey.chart = {};
                        ui.roadFailed = -100.;
                        if (k == GLFW_KEY_J)
                            startDriver();
                        else
                            game.say("W 手动起步    J 自动驾驶    M 地图    F6 返回");
                    } else
                        game.say("M 地图    C 车辆    V 无人机    F6 返回漫游");
                } else if (chosen >= 0)
                    openExercise(chosen);
                else {
                    preview.reset();
                    game = Game();
                    if (k == GLFW_KEY_E) {
                        equipTrial(game);
                        game.returned = game.sampled = true;
                        game.setFreeDrive(true);
                        game.say(ui.hasExploration ? "自由探索    F9 恢复自由存档    F6 返回"
                                                   : "自由探索    F 接管车辆    V 无人机    F5 保存");
                    } else
                        startExercise(game, Exercise::Orbit);
                    if (k == GLFW_KEY_F10) {
                        // Choose a trial departure near high tide, so waiting for the
                        // crest changes the local ocean clock by less than a second.
                        game.earth = game.proper = 10.1;
                        demo.start();
                        ui.guided = true;
                    }
                }
            } else {
                ui.road = std::move(suspendedRoad);
                game = std::move(*suspended);
                suspended.reset();
                ui.exploring = false;
                inherited = {};
                sourceMotor = {};
                focusMotor = {};
                ui.title = fromTitle;
                ui.practiceOpen = fromPractice;
                ui.roaming = fromTour;
                ui.search = false;
                if (ui.roaming && ui.journey.selected() && !ui.journey.plan.active())
                    planJourney(ui.journey.target);
                ui.lunarPractice = false;
                runningExercise = -1;
                ui.drill = {};
                ui.titleItem = 0;
                ui.keyFocus = fromPractice || fromTour;
                game.say("已恢复原进度");
            }
            ui.surveying = false;
            ui.planning = false;
            ui.trial = bool(suspended);
            ui.reset = ui.paused = ui.hidden = ui.map = false;
            cursor();
            return;
        }
        if (k == GLFW_KEY_F4) {
            if (ui.automatic) {
                ui.automatic = false;
                ui.quality = 2;
            } else if (ui.quality == 0) {
                ui.automatic = true;
                ui.quality = 2;
            } else
                ui.quality--;
            ui.preferencesDirty = true;
            game.say(ui.automatic      ? "自动画质"
                     : ui.quality == 2 ? "高画质"
                     : ui.quality == 1 ? "均衡画质"
                                       : "节能画质");
            return;
        }
        if (ui.title && !ui.paused) {
            if (k == GLFW_KEY_ENTER) {
                ui.title = false;
                cursor();
            }
            if (k == GLFW_KEY_Q)
                glfwSetWindowShouldClose(win, GLFW_TRUE);
            if (k == GLFW_KEY_F1 || k == GLFW_KEY_ESCAPE) {
                ui.guide = 0;
                ui.paused = true;
                cursor();
            }
            return;
        }
        if (ui.guided) {
            if (k == GLFW_KEY_ENTER) {
                ui.guided = false;
                game.say("已接管   /   F6 返回");
                return;
            }
            if (k == GLFW_KEY_M || k == GLFW_KEY_F || k == GLFW_KEY_R || k == GLFW_KEY_G || k == GLFW_KEY_J ||
                k == GLFW_KEY_P || k == GLFW_KEY_C || k == GLFW_KEY_E || k == GLFW_KEY_V || k == GLFW_KEY_H ||
                k == GLFW_KEY_Y)
                ui.guided = false;
        }
        if (ui.planning) {
            ui.planAction(game, k);
            if (!ui.planning) {
                ui.actions.clear();
                cursor();
            }
            return;
        }
        if (!ui.paused && !game.system && !game.alpine && game.stage == 5 &&
            (game.powered() || (game.phase == Phase::Ground && ui.map)) &&
            (k == GLFW_KEY_PAGE_UP || k == GLFW_KEY_PAGE_DOWN ||
             (k > portMark && k <= portMark + spaceports))) {
            int index = k > portMark
                            ? k - portMark
                            : 1 + (game.selectedRange() - 1 + (k == GLFW_KEY_PAGE_UP ? spaceports - 1 : 1)) %
                                      spaceports;
            if (!game.chooseRange(index) && game.powered() && (game.launch.running || game.launch.armed))
                game.say("点火后不可换场");
            if (ui.map) {
                const auto& p = spaceport(index);
                ui.angle = p.place.lon;
                ui.incline = p.place.lat;
                ui.zoom = 1.27;
                ui.panX = ui.panZ = ui.wheel = 0.;
                ui.pointAway = true;
                ui.actions.clear();
            }
            return;
        }
        if (!ui.paused && game.system == 1 && (game.deep() || (ui.map && ui.layer(game) == 2)) &&
            (k == GLFW_KEY_PAGE_DOWN || k == GLFW_KEY_PAGE_UP)) {
            game.chooseRing(k == GLFW_KEY_PAGE_DOWN ? -1 : 1);
            return;
        }
        if (k == GLFW_KEY_O && !ui.paused && game.deep() && !ui.map) {
            if (!game.resumeOrbit())
                return;
        }
        if (game.phase == Phase::Space && k == GLFW_KEY_O && !ui.paused) {
            ui.guided = false;
            ui.beginPlan(game);
            cursor();
            return;
        }
        if (ui.map) {
            int layer = ui.layer(game);
            if (ui.rockChart(game)) {
                if (ui.surveying && (k == GLFW_KEY_TAB || k == GLFW_KEY_G || k == switchA))
                    refreshMap();
                else if (k == GLFW_KEY_J && ui.scoutMap(game))
                    toggleScout(true);
                else if (k == GLFW_KEY_ESCAPE || k == GLFW_KEY_M)
                    closeMap();
                else if (k == GLFW_KEY_H)
                    game.command(Command::Satellite);
                else if (k == GLFW_KEY_HOME)
                    ui.resetView(game);
                else if (k == GLFW_KEY_EQUAL || k == GLFW_KEY_MINUS)
                    ui.wheel = std::clamp(ui.wheel + (k == GLFW_KEY_EQUAL ? 1. : -1.), -25., 25.);
                return;
            }
            if (k == GLFW_KEY_M || (k == GLFW_KEY_ESCAPE && !ui.detail)) {
                closeMap();
                return;
            }
            if (k == GLFW_KEY_ESCAPE && ui.detail) {
                ui.detail = false;
                ui.resetView(game);
                ui.actions.clear();
                return;
            }
            if (ui.surveying) {
                if (k == switchA || k == GLFW_KEY_TAB || k == GLFW_KEY_H) {
                    refreshMap();
                    return;
                }
                if (k != GLFW_KEY_HOME)
                    return;
            }
            if (k == GLFW_KEY_HOME) {
                ui.orbitScale = 0;
                ui.resetView(game);
                return;
            }
            if (layer == 2) {
                if (ui.epochFraction > 0. && (k == GLFW_KEY_F || k == GLFW_KEY_J || k == GLFW_KEY_ENTER)) {
                    ui.epochFraction = 0.;
                    return;
                }
                if (k == chartTime) {
                    ui.settingEpoch = ui.drag = true;
                    ui.selectEpoch();
                    return;
                }
                if (k == GLFW_KEY_COMMA || k == GLFW_KEY_PERIOD) {
                    ui.epochFraction = saturate(ui.epochFraction + (k == GLFW_KEY_PERIOD ? .01 : -.01));
                    return;
                }
                if (k == chartNow || k == GLFW_KEY_SPACE) {
                    ui.epochFraction = 0.;
                    return;
                }
            }
            if (k == GLFW_KEY_Z && ui.solarChart(game)) {
                ui.orbitScale = (ui.orbitScale + 1) % 3;
                ui.zoom = 1.;
                ui.drag = false;
                return;
            }
            if (!game.orbit() && game.system == 1 && game.mapped() && k == GLFW_KEY_G) {
                bool toggle = !ui.forecast;
                refreshMap();
                ui.forecast = toggle;
                ui.fraction = .0;
                return;
            }
            if (layer == 7 && k == GLFW_KEY_ENTER && game.mode == Mode::Foot && ui.fraction > 0.) {
                waitTide(game.ocean().period * ui.fraction);
                closeMap();
                return;
            }
            if ((game.flight.martian && (k == GLFW_KEY_G || k == GLFW_KEY_H)) ||
                (game.flight.lunar && k == GLFW_KEY_H)) {
                refreshMap();
                ui.surveying = true;
                ui.resetView(game);
                return;
            }
            if (game.orbit() && !game.system && k == GLFW_KEY_G) {
                bool toggle = !ui.lunar;
                refreshMap();
                ui.lunar = toggle;
                ui.resetView(game);
                return;
            }
            if (!game.orbit() && !game.system && k == GLFW_KEY_G) {
                bool toggle = !ui.flatMap;
                refreshMap();
                ui.flatMap = toggle;
                ui.resetView(game);
                return;
            }
            if (k == GLFW_KEY_TAB || k == switchA || k == switchB) {
                if (!game.orbit() && ui.siteKnown(game) && (layer == 0 || layer == 1 || layer == 5)) {
                    bool close = k == switchB || (k == GLFW_KEY_TAB && !ui.alternate);
                    if (k == switchB) {
                        ui.pointAway = false;
                        ui.angle = game.location().lon;
                        ui.incline = game.location().lat;
                    }
                    constexpr double ratio = 2.85 / .85;
                    ui.wheel = log((close ? ratio : 1.) / (ui.zoom * (ui.alternate ? ratio : 1.))) / .126;
                    ui.actions.clear();
                } else if (layer != 5)
                    refreshMap(k == switchB || (k == GLFW_KEY_TAB && !ui.alternate));
                return;
            }
            if (k == GLFW_KEY_H && game.system && !game.deep()) {
                if (game.satellites[game.system] < 0.)
                    game.command(Command::Satellite);
                if (game.orbit()) {
                    ui.surveying = true;
                    ui.detail = ui.alternate = ui.lunar = ui.forecast = false;
                    ui.angle = ui.incline = .0;
                    ui.zoom = 1.;
                    ui.actions.clear();
                }
                return;
            }
            if (k == GLFW_KEY_SLASH && !game.system && !game.orbit()) {
                ui.search = true;
                ui.query.clear();
                ui.wheel = 0.;
                ui.drag = false;
                return;
            }
            if (k >= townPin && k - townPin < int(ui.roadPins.size()) && (layer == 0 || layer == 1) &&
                ui.roadMode(game)) {
                if (game.mode == Mode::Car)
                    selectRoad(true, k - townPin);
                else {
                    Geo p = game.mapGeo(ui.roadPins[k - townPin]);
                    ui.angle = p.lon;
                    ui.incline = p.lat;
                    ui.wheel = ui.panX = ui.panZ = 0.;
                    ui.pointAway = true;
                }
                ui.actions.clear();
                return;
            }
            if (k == GLFW_KEY_J && ui.scoutMap(game)) {
                toggleScout(true);
                return;
            }
            if (k == GLFW_KEY_J && (layer == 0 || layer == 1) && ui.roadMode(game) && game.mode == Mode::Car) {
                toggleDriver(true);
                return;
            }
            if (k == GLFW_KEY_F && (layer == 0 || layer == 1) && ui.roadMode(game) && ui.road.active()) {
                ui.alternate = false;
                ui.frameRoute(game);
                ui.actions.clear();
                return;
            }
            if (k == GLFW_KEY_N && (layer == 0 || layer == 1) && ui.roadMode(game)) {
                selectRoad(true);
                return;
            }
            if (ui.canRelocate(game) && (k == GLFW_KEY_V || (k == GLFW_KEY_L && game.mode != Mode::Foot))) {
                beginMove(k == GLFW_KEY_V || game.mode == Mode::Drone);
                return;
            }
            if (k == GLFW_KEY_L && !game.system && !game.orbit() && game.mode == Mode::Foot &&
                game.stage >= 2) {
                if (game.expedition(ui.destination(game))) {
                    roadSearch.cancel();
                    ui.driver.release();
                    ui.scout.release();
                    ui.streetPick = false;
                    ui.road = {};
                    closeMap();
                } else
                    ui.refusedAt = ui.uiTime;
                return;
            }
            if (k == GLFW_KEY_P && !game.system && !game.orbit() && game.mode == Mode::Foot) {
                game.command(Command::Peaks);
                closeMap();
                return;
            }
            if (k == GLFW_KEY_Y && game.system == 1 && !game.orbit() && game.mode == Mode::Foot) {
                waitTide();
                closeMap();
                return;
            }
            if (layer == 3 && !game.system && k == GLFW_KEY_X) {
                int id = ui.star;
                if (id > 0 && id < int(catalog.stars.size())) {
                    auto& s = catalog.stars[id];
                    std::string label = "HYG " + std::to_string(s.id);
                    for (auto& a : catalog.names)
                        if (int(a.index) == id) {
                            const char* cn = Catalog::localName(a.name);
                            label = cn[0] ? cn : a.name;
                            break;
                        }
                    closeMap();
                    game.pointScope({s.x, s.z, s.y}, label);
                }
                return;
            }
            if (layer == 2 && ui.solarChart(game)) {
                if (k == pickMouth || k == GLFW_KEY_K) {
                    ui.gatePlot = true;
                    if (ui.orbitScale == 1)
                        ui.orbitScale = 2;
                    game.targetBody(6);
                    return;
                }
                if (ui.gatePlot && (k == GLFW_KEY_J || k == GLFW_KEY_F)) {
                    closeMap();
                    game.pursueGate(k == GLFW_KEY_F);
                    return;
                }
            }
            if (layer == 2 && k == GLFW_KEY_J && !game.deep()) {
                game.targetBody(ui.shownBody(game));
                closeMap();
                if (!game.deep())
                    game.command(Command::Drive);
                return;
            }
            if (game.deep() && (k == GLFW_KEY_J || k == GLFW_KEY_R)) {
                closeMap();
                game.command(Command::Recall);
                return;
            }
            if (game.phase == Phase::Space && (k == GLFW_KEY_1 || k == GLFW_KEY_2) &&
                game.selectRoute(k == GLFW_KEY_1 ? 1 : 2, ui.trial)) {
                closeMap();
                return;
            }
            if (layer == 3) {
                if (k >= pickStar)
                    ui.star = k - pickStar;
                else if (k == GLFW_KEY_SLASH) {
                    ui.search = true;
                    ui.query.clear();
                    ui.starMatch = -1;
                }
                return;
            }
            if (layer != 2 && layer != 4)
                return;
            if (k == GLFW_KEY_ENTER) {
                ui.detail = !ui.detail;
                ui.resetView(game);
                return;
            }
            if (k == GLFW_KEY_F) {
                if (game.focus != ui.shownBody(game))
                    game.targetBody(ui.shownBody(game));
                closeMap();
                if (!game.deep())
                    game.command(Command::Drive);
                if (game.deep() && !game.autoNav)
                    game.command(Command::Pilot);
                return;
            }
            if (k >= pickBody && k <= pickBody + moonId) {
                if (k - pickBody == ui.shownBody(game) && !ui.gatePlot) {
                    ui.detail = true;
                    ui.resetView(game);
                }
                ui.gatePlot = false;
                game.targetBody(k - pickBody);
                if (ui.orbitScale == 1 && game.focus > 4)
                    ui.orbitScale = 2;
            }
            if (k == GLFW_KEY_LEFT_BRACKET || k == GLFW_KEY_RIGHT_BRACKET) {
                ui.gatePlot = false;
                int start = central(game.system), n = game.system ? 2 : 9;
                int id = ui.shownBody(game);
                if (ui.lunar)
                    game.targetBody(id == 3 ? moonId : 3);
                else
                    game.targetBody(start + (id - start + (k == GLFW_KEY_LEFT_BRACKET ? n - 1 : 1)) % n);
                if (ui.orbitScale == 1 && game.focus > 4)
                    ui.orbitScale = 2;
                if (ui.detail)
                    ui.resetView(game);
            }
            return;
        }
        if (ui.paused) {
            if (ui.guide == 7 &&
                ((k >= bindPad && k < endPad) || k == GLFW_KEY_P || k == GLFW_KEY_C || k == GLFW_KEY_ENTER)) {
                ui.stick.configure(k);
                ui.preferencesDirty = true;
                ui.actions.clear();
                return;
            }
            if (k >= GLFW_KEY_1 && k <= GLFW_KEY_8) {
                ui.guide = k - GLFW_KEY_1;
                return;
            }
            if (k == GLFW_KEY_LEFT || k == GLFW_KEY_TAB || k == GLFW_KEY_RIGHT) {
                ui.guide = (ui.guide + (k == GLFW_KEY_LEFT ? 7 : 1)) % 8;
                return;
            }
            if (k == GLFW_KEY_H) {
                ui.detailed = !ui.detailed;
                ui.preferencesDirty = true;
                return;
            }
            if (k == GLFW_KEY_BACKSLASH && !ui.title && game.rainZone()) {
                game.rain.cycle();
                return;
            }
            if (k == GLFW_KEY_G && !ui.title) {
                auto seat = game.mode;
                game.setFreeDrive(!game.freeDrive);
                if (seat != game.mode)
                    clearDrive();
                return;
            }
            if (ui.exploring && (k == GLFW_KEY_F5 || k == GLFW_KEY_F9)) {
                ui.paused = false;
                ui.actions.clear();
                if (k == GLFW_KEY_F5)
                    store(true);
                else
                    resume();
                cursor();
                return;
            }
            if (k == GLFW_KEY_HOME && !ui.title && !suspended) {
                if (readOnly || !game.save(path, true)) {
                    ui.paused = false;
                    game.say("保存失败，已保留当前航程");
                } else {
                    ui.hasSave = ui.title = true;
                    ui.paused = ui.map = ui.keyFocus = false;
                    ui.titleItem = 0;
                    ui.actions.clear();
                }
                cursor();
                return;
            }
            if (k == GLFW_KEY_J || k == GLFW_KEY_K || k == GLFW_KEY_MINUS || k == GLFW_KEY_EQUAL ||
                k == GLFW_KEY_F8 || k == GLFW_KEY_T) {
                ui.preferencesDirty = true;
                if (k == GLFW_KEY_F8) {
                    ui.muted = !ui.muted;
                    if (!ui.muted && ui.soundLevel == 0)
                        ui.soundLevel = 8;
                } else if (k == GLFW_KEY_T)
                    ui.menuStill = !ui.menuStill;
                else if (k == GLFW_KEY_MINUS || k == GLFW_KEY_EQUAL) {
                    ui.soundLevel = std::clamp(ui.soundLevel + (k == GLFW_KEY_EQUAL ? 1 : -1), 0, 10);
                    ui.muted = ui.soundLevel == 0;
                } else
                    ui.sensitivity = std::clamp(ui.sensitivity + (k == GLFW_KEY_K ? 1 : -1), 2, 25);
                return;
            }
            if (k == GLFW_KEY_N && !suspended) {
                if (ui.reset) {
                    std::error_code ec;
                    if (fs::exists(path, ec)) {
                        auto backup = path;
                        backup += "." +
                                  std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) +
                                  ".bak";
                        fs::copy_file(path, backup, ec);
                        if (ec) {
                            ui.paused = false;
                            ui.reset = false;
                            cursor();
                            game.say("备份失败，已保留记录");
                            return;
                        }
                    }
                    game = Game();
                    roadSearch.cancel();
                    ui.driver.release();
                    ui.scout.release();
                    ui.streetPick = false;
                    ui.road = {};
                    ui.title = ui.hasSave = false;
                    readOnly = false;
                    ui.paused = false;
                    ui.reset = false;
                    cursor();
                    store(false);
                } else
                    ui.reset = true;
            } else if (k == GLFW_KEY_ESCAPE || k == GLFW_KEY_F1) {
                if (ui.reset)
                    ui.reset = false;
                else {
                    ui.paused = false;
                    cursor();
                }
            } else if (k == GLFW_KEY_Q && !ui.reset)
                glfwSetWindowShouldClose(win, GLFW_TRUE);
            return;
        }
        if (game.factory) {
            ui.table.action(game, k);
            ui.actions.clear();
            ui.drag = false;
            if (!game.factory)
                cursor();
            return;
        }
        if (ui.drill.active() && ui.trial && k == GLFW_KEY_HOME && game.phase == Phase::Ground &&
            !game.atPanel() && !ui.guided && !tideJob.waiting()) {
            const auto prior = ui.drill;
            roadSearch.cancel();
            ui.driver.release();
            ui.scout.release();
            ui.road = inherited = {};
            sourceMotor = {};
            focusMotor = {};
            fixedReturn = 0;
            ui.streetPick = false;
            invalidateView();
            openExercise(runningExercise);
            ui.drill.best = prior.best;
            ui.drill.record = prior.record;
            ui.drill.laps = prior.laps;
            ui.drill.previous = prior.previous;
            ui.drill.previousAssisted = prior.previousAssisted;
            cursor();
            return;
        }
        if (!game.sensing() && ui.trial && runningExercise == int(Exercise::Swell) &&
            game.phase == Phase::Ground && game.system == 1 && k >= GLFW_KEY_1 && k <= GLFW_KEY_4) {
            game = Game{};
            if (k == GLFW_KEY_3)
                startExercise(game, Exercise::Swell);
            else
                shoreTrial(game, k == GLFW_KEY_2, k == GLFW_KEY_4);
            ui.actions.clear();
            cursor();
            return;
        }
        if ((k == GLFW_KEY_0 || (k == GLFW_KEY_2 && !(game.alpine && game.mode == Mode::Foot))) &&
            !game.sensing() && !ui.guided && game.canBrowseGarage()) {
            freshGarage = false;
            ui.garage.begin(game);
            return;
        }
        if (k == GLFW_KEY_1 && !game.sensing() && !ui.guided && game.canTransfer() &&
            !(game.alpine && game.mode == Mode::Foot)) {
            ui.vehicles.open();
            return;
        }
        if (game.fieldView() && !ui.guided) {
            auto& kit = game.kit;
            if (k == GLFW_KEY_9 && !game.sensing() && game.mode == Mode::Car && !game.airborneCamera()) {
                ui.driveLidar = !ui.driveLidar;
                game.say(ui.driveLidar ? "行车扫描    9  收起" : ui.roadMode(game) ? "街区地图" : "车轮状态");
                return;
            }
            if (k == GLFW_KEY_7 && game.roadSeat() && !game.cycling() && !game.airborneCamera() &&
                (!game.sensing() || kit.bumper)) {
                if (kit.bumper)
                    kit.close();
                else
                    kit.park();
                cursor();
                focusMotor = {};
                return;
            }
            if (k == GLFW_KEY_3 && (game.sensing() || (!(game.alpine && game.mode == Mode::Foot) &&
                                                       !(ui.lunarPractice && game.onRock())))) {
                if (kit.path)
                    kit.close();
                else {
                    const auto& a = game.airborneCamera() ? game.drone : game.active();
                    kit.trail(++shutters,
                              kit.mount                                             ? kit.mount
                              : (game.mode == Mode::Drone || game.airborneCamera()) ? 3
                                                                                    : 1,
                              a.pos.y - game.floorAt(a.pos));
                }
                cursor();
                focusMotor = {};
                return;
            }
            if (k == GLFW_KEY_5 && kit.path) {
                kit.trueColour = !kit.trueColour;
                return;
            }
            if (k == GLFW_KEY_4) {
                if (kit.path && !kit.rotary) {
                    kit.spin(++shutters);
                    if (game.mode == Mode::Drone || game.airborneCamera()) {
                        V p = game.drone.pos;
                        kit.distance = std::clamp((p.y - game.floorAt(p)) * 3., 46., 380.);
                    }
                } else if (kit.panorama)
                    kit.live();
                else
                    kit.survey(++shutters);
                cursor();
                focusMotor = {};
                return;
            }
            if (k == GLFW_KEY_5 || k == GLFW_KEY_6) {
                bool held = kit.hold;
                kit.cycle(k == GLFW_KEY_5);
                if (held)
                    cursor();
                focusMotor = {};
                return;
            }
            if (game.sensing()) {
                if (k == GLFW_KEY_ESCAPE || k == GLFW_KEY_0) {
                    kit.close();
                    cursor();
                    return;
                }
                if (k == GLFW_KEY_7) {
                    kit.live();
                    kit.bumper = false;
                    if (kit.rotary)
                        kit.trail(++shutters, 1);
                    else
                        kit.mount = (kit.mount + 1) % 4;
                    cursor();
                    return;
                }
                if (k == GLFW_KEY_8) {
                    kit.capture = ++shutters;
                    return;
                }
                if (k == GLFW_KEY_9 && kit.mode == FieldKit::Cloud) {
                    if (kit.hold)
                        kit.live();
                    else
                        kit.hold = true;
                    cursor();
                    return;
                }
                if (k == GLFW_KEY_BACKSPACE && kit.hold) {
                    kit.sample(++shutters);
                    return;
                }
                if (k == GLFW_KEY_X && kit.path) {
                    kit.centreTrail(game.active().pos.y - game.floorAt(game.active().pos));
                    return;
                }
                if (k == GLFW_KEY_X && kit.panorama) {
                    kit.yaw = -.41;
                    kit.tilt = .83;
                    kit.distance = 36.;
                    return;
                }
                if (kit.hold && (k == GLFW_KEY_J || k == GLFW_KEY_O || k == GLFW_KEY_F)) {
                    pointCommand(k == GLFW_KEY_J);
                    return;
                }
                if (kit.hold && k != GLFW_KEY_F1)
                    return;
                if (k == GLFW_KEY_TAB)
                    kit.mount = 0;
                if (k == GLFW_KEY_X && kit.mode == FieldKit::Cloud) {
                    kit.yaw = -.41;
                    kit.tilt = .34;
                    kit.distance = 17.;
                    return;
                }
            }
        }
        if (k == GLFW_KEY_APOSTROPHE && game.roadSeat() && !game.cycling() && !game.airborneCamera()) {
            game.cycleLamps();
            return;
        }
        if (k == GLFW_KEY_SEMICOLON && game.rainZone() && game.roadSeat() && !game.cycling() &&
            !game.airborneCamera()) {
            game.say(game.rain.blades.change());
            return;
        }
        if (k == GLFW_KEY_BACKSLASH && game.rainZone()) {
            game.rain.cycle();
            game.say((std::string("天气    ") + game.rain.name()).c_str());
            return;
        }
        if (game.alpine && game.mode == Mode::Foot && k >= GLFW_KEY_1 && k <= GLFW_KEY_3) {
            game.changeSkis(true, k - GLFW_KEY_1);
            return;
        }
        if (ui.lunarPractice && game.onRock() && k >= GLFW_KEY_1 && k <= GLFW_KEY_3) {
            seat(false);
            game.moonPractice(k - GLFW_KEY_1);
            return;
        }
        if (k == GLFW_KEY_X && ui.stick.absolute && (game.powered() || game.onThrusters()))
            ui.stick.block();
        if (k == GLFW_KEY_L && game.system && (game.phase == Phase::Space || game.phase == Phase::Descending)) {
            game.requestApproach();
            return;
        }
        if (game.onThrusters()) {
            auto& l = game.luna;
            if (k == GLFW_KEY_L) {
                if (game.lowFlight())
                    game.say("上升到 1200 m 接入停泊轨道");
                else
                    game.exitLander();
                return;
            }
            if (k == GLFW_KEY_G) {
                game.landerControl(Lander::Retrograde);
                return;
            }
            if (k == GLFW_KEY_X || k == GLFW_KEY_Z) {
                if (!l.crash) {
                    l.setProgram(Lander::Hand);
                    l.throttle = k == GLFW_KEY_Z ? 1. : 0.;
                    l.warp = 0;
                }
                return;
            }
            if (k == GLFW_KEY_COMMA || k == GLFW_KEY_PERIOD) {
                l.warp = std::clamp(l.warp + (k == GLFW_KEY_COMMA ? -1 : 1), 0, 5);
                return;
            }
        }
        if (k == GLFW_KEY_L && (game.deep() || game.phase == Phase::Space) && !game.system) {
            if (!game.descendRock() && !game.flight.lunar && !game.flight.martian &&
                (!game.deep() || game.localOrbit().status == Game::LocalOrbit::Far))
                game.say("进入月球或火星引力区后可切换下降引擎");
            return;
        }
        if (game.onRock() && (k == GLFW_KEY_I || k == GLFW_KEY_U || k == GLFW_KEY_P ||
                              (k == GLFW_KEY_J && game.mode != Mode::Car) || k == GLFW_KEY_L)) {
            game.say("探测车   C     取样   K     登船   E");
            return;
        }
        if (game.deep() && k >= GLFW_KEY_1 && k <= GLFW_KEY_4) {
            game.drive.shift(k - GLFW_KEY_1);
            game.say(Drive::names[game.drive.gear]);
            return;
        }
        if (k == GLFW_KEY_U) {
            if (game.canRefit()) {
                ui.hangar.begin(game);
                ui.actions.clear();
                cursor();
            } else
                game.say(game.powered() ? "点火前可更换模块" : "需靠近地球泊位的飞船");
            return;
        }
        if (game.entering()) {
            if (k == GLFW_KEY_SPACE) {
                game.descent.deploy = true;
                game.say(game.descent.canopy > 0. ? "减速伞已释放" : "减速伞待命   /   低于 212 m/s 释放");
                return;
            }
            if (k == GLFW_KEY_COMMA || k == GLFW_KEY_PERIOD) {
                game.descent.warp = std::clamp(game.descent.warp + (k == GLFW_KEY_COMMA ? -1 : 1), 0, 3);
                return;
            }
        }
        if (game.powered()) {
            auto& l = game.launch;
            auto& a = l.axes;
            if (flightPointer()) {
                if (k == ascentLever) {
                    ui.pad.drag = k;
                    setLever(ui.powerPosition());
                    return;
                }
                if (k == ascentGoal && !l.running) {
                    ui.pad.drag = k;
                    return;
                }
                if (k >= ascentWarp && k < ascentWarp + 4) {
                    l.warp = k - ascentWarp;
                    return;
                }
                if (k == ascentSAS && !a.classic) {
                    l.selectHold(a.hold ? Ascent::Axes::Off : Ascent::Axes::Damping);
                    game.say(a.hold ? "SAS    稳定" : "SAS    关闭    松杆保留角速度");
                    return;
                }
            }
            if (k == GLFW_KEY_M || (ui.plot.open && k == GLFW_KEY_ESCAPE)) {
                ui.plot.open = !ui.plot.open;
                if (ui.plot.open && !ui.plot.touched)
                    ui.plot.zoom = l.running
                                       ? std::clamp(98. * (1. - smooth((length(l.p.v) - 6.) / 1.47)) /
                                                        std::max(.25, l.airSpeed * .001 * l.airSpeed * .001),
                                                    1., 20.)
                                       : 1.;
                first = true;
                return;
            }
            if (ui.plot.open) {
                if (k == GLFW_KEY_HOME) {
                    ui.plot.home();
                    return;
                }
                if (k == GLFW_KEY_LEFT_BRACKET || k == GLFW_KEY_RIGHT_BRACKET) {
                    ui.plot.horizon = std::clamp(ui.plot.horizon + (k == GLFW_KEY_LEFT_BRACKET ? -1 : 1), 0, 2);
                    return;
                }
                if (k == GLFW_KEY_TAB || k == GLFW_KEY_V || k == GLFW_KEY_BACKSPACE)
                    ui.plot.open = false;
            }
            if (k == GLFW_KEY_H && !l.running) {
                a.classic = !a.classic;
                a.hold = Ascent::Axes::Damping;
                a.fine = a.gas = false;
                holdSince = -1.;
                game.say(a.classic ? "旧键位    W / S 油门    方向键 姿态"
                                   : "飞行键位    Shift / Ctrl 油门    WASD 姿态");
                return;
            }
            if (k == GLFW_KEY_BACKSPACE) {
                game.command(Command::Recall);
                return;
            }
            if (k == GLFW_KEY_T && !a.classic) {
                holdSince = glfwGetTime();
                return;
            }
            if (k == GLFW_KEY_R && !a.classic) {
                a.gas = !a.gas;
                game.say(a.gas ? "RCS    接入姿控喷口" : "RCS    关闭");
                return;
            }
            if (k == GLFW_KEY_CAPS_LOCK) {
                a.fine = !a.fine;
                game.say(a.fine ? "微调    已开启" : "微调    已关闭");
                return;
            }
            if (k == GLFW_KEY_L) {
                a.locked = !a.locked;
                if (a.locked)
                    l.armed = false;
                game.say(a.locked ? "分级锁定" : "分级解锁");
                return;
            }
            if (k == GLFW_KEY_B) {
                a.reference = (a.reference + 1) % 3;
                game.say(!a.reference       ? "速度基准    自动"
                         : a.reference == 1 ? "速度基准    地表"
                                            : "速度基准    轨道");
                return;
            }
            if (k == GLFW_KEY_SLASH) {
                l.warp = 0;
                return;
            }
            if (k >= GLFW_KEY_1 && k <= GLFW_KEY_6) {
                l.selectHold(k - GLFW_KEY_1 + 1);
                if (k == GLFW_KEY_1)
                    l.manual();
                game.say((std::string("SAS    ") + a.name()).c_str());
                return;
            }
            if (k == GLFW_KEY_O && !l.running) {
                ui.curve.begin(game);
                ui.actions.clear();
                cursor();
                return;
            }
            if (k == GLFW_KEY_G) {
                l.manual(!l.program);
                l.warp = 0;
                game.say(l.program ? "按高度调整俯仰    上下键可接手" : "手动俯仰");
                return;
            }
            if (k == GLFW_KEY_X || k == GLFW_KEY_Z) {
                if (l.guided)
                    l.enableGuide(false);
                l.setPower(k == GLFW_KEY_X ? 0. : 1.);
                if (k == GLFW_KEY_X)
                    l.armed = false;
                return;
            }
            if (!l.running &&
                (k == GLFW_KEY_LEFT || k == GLFW_KEY_RIGHT || k == GLFW_KEY_UP || k == GLFW_KEY_DOWN)) {
                double h = l.target + 20. * ((k == GLFW_KEY_UP) - (k == GLFW_KEY_DOWN));
                double heading = l.heading + 15. * ((k == GLFW_KEY_RIGHT) - (k == GLFW_KEY_LEFT));
                l.configure(game.flight.mass(), h, heading);
                game.syncLaunch();
                return;
            }
            if (k == GLFW_KEY_SPACE) {
                game.fireStage();
                return;
            }
            if (k == GLFW_KEY_COMMA || k == GLFW_KEY_PERIOD) {
                l.warp = std::clamp(l.warp + (k == GLFW_KEY_COMMA ? -1 : 1), 0, 3);
                return;
            }
        }
        switch (k) {
        case GLFW_KEY_ESCAPE:
        case GLFW_KEY_F1:
            ui.guide = ui.guideFor(game);
            ui.paused = true;
            cursor();
            break;
        case GLFW_KEY_M:
            if (game.transit() || (game.mode == Mode::Ship && !game.orbit() && !game.onThrusters())) {
                game.say("航行转换中   /   请稍候");
                break;
            }
            ui.map = true;
            refreshMap();
            if (game.luna.landed && game.mode == Mode::Car)
                ui.zoom = game.surveyClock(game.surveyBody()) >= 0. ? 3.08 : 1.;
            else if (game.mode == Mode::Car && ui.roadMode(game))
                ui.zoom = 2.079;
            else if (ScoutPilot::available(game) && ui.siteKnown(game)) {
                ui.zoom = game.sailing() ? 2.81 : 2.68;
                if (!game.streaming()) {
                    ui.alternate = true;
                    ui.zoom = .86;
                    ui.panX = game.active().pos.x;
                    ui.panZ = game.active().pos.z;
                }
            }
            if (game.orbit() && !game.system && game.focus == moonId) {
                ui.lunar = true;
                ui.resetView(game);
            }
            cursor();
            break;
        case GLFW_KEY_RIGHT_BRACKET:
        case GLFW_KEY_LEFT_BRACKET:
            if (game.mode == Mode::Drone) {
                if (!game.freeDrive)
                    ui.scout.release();
                game.changeQuad(k == GLFW_KEY_RIGHT_BRACKET ? 1 : -1);
            } else if (game.roadSeat())
                game.changeCoach(k == GLFW_KEY_RIGHT_BRACKET ? 1 : -1);
            else
                game.nextField(k == GLFW_KEY_RIGHT_BRACKET ? 1 : -1);
            break;
        case GLFW_KEY_H:
            if (game.system == 1 && game.deep())
                game.centreShadow();
            else
                game.command(Command::Satellite);
            break;
        case GLFW_KEY_TAB:
            if (game.paired())
                endFlightCamera();
            if (game.hasDeck())
                seat(true);
            else if (game.phase == Phase::Ground) {
                game.thirdPerson = !game.thirdPerson;
                game.panSurface = game.tiltSurface = 0.;
                game.distanceFactor = 1.;
                game.say(game.thirdPerson ? "跟随视角   /   滚轮调距离   Tab 返回" : "第一人称视角");
            }
            break;
        case GLFW_KEY_Y:
            if (game.roadSeat() && game.phase == Phase::Ground) {
                flyCamera();
                break;
            }
            if (game.drop.interlock() && (game.phase == Phase::Space || game.system != 1))
                game.say("卫星分离中   /   舱门联锁");
            else if (game.hatchAvailable() && (game.phase == Phase::Space || game.system != 1)) {
                game.hatchOpen = !game.hatchOpen;
                game.say(game.hatchOpen ? "货舱正在开启" : "货舱正在关闭");
            } else if (game.flight.kit.orbiter() && game.rack.dorsal &&
                       (game.phase == Phase::Space || game.system != 1))
                game.say("外置货架已锁定舱门");
            else
                waitTide();
            break;
        case GLFW_KEY_N:
            if (game.mode == Mode::Car)
                selectRoad(false);
            break;
        case GLFW_KEY_P:
            game.command(Command::Peaks);
            break;
        case GLFW_KEY_I:
            if (game.mode == Mode::Drone || game.mode == Mode::Car) {
                auto scan = game.inspectable();
                if (scan.empty())
                    game.say("靠近可拆解设备后按 I 扫描");
                else {
                    ui.printer.begin(game, scan.front());
                    ui.actions.clear();
                    cursor();
                }
            } else if (game.mode == Mode::Foot) {
                ui.printer.begin(game);
                ui.actions.clear();
                cursor();
            } else
                game.say("切换到步行后使用打印机");
            break;
        case GLFW_KEY_K:
            game.command(game.mode == Mode::Drone ? Command::Use : Command::Collect);
            break;
        case GLFW_KEY_X:
            if (game.mode == Mode::Drone) {
                ui.scout.release();
                game.quadMode(true);
            } else if (game.mode == Mode::Car || game.sailing() || game.ski.on)
                game.panSurface = game.tiltSurface = 0.;
            else if (game.mode == Mode::Foot)
                game.command(Command::Reclaim);
            else if (game.deep() || game.phase == Phase::Space)
                game.observe(!game.freeLook, true);
            break;
        case GLFW_KEY_Z:
            if (game.mode == Mode::Car) {
                auto& d = game.motion;
                d.assist = !d.assist;
                d.intervention = 0.;
                game.say(d.assist ? "防抱死和牵引力控制已启用" : "辅助已关闭   /   注意车轮打滑");
            } else if (game.mode == Mode::Drone) {
                ui.scout.release();
                game.quadMode(false);
            } else if (game.deep() && !game.autoNav) {
                auto& f = game.flight;
                f.mouse = {};
                f.hold = f.hold == 6 ? 1 : 6;
                game.say(f.hold == 6 ? "对准预计交会方向    油门和制动由你控制" : "手动航向");
            } else if (game.phase == Phase::Space && !game.autoNav)
                game.flight.hold = (game.flight.hold + 1) % Orbit::countModes;
            break;
        case GLFW_KEY_SLASH:
            if (game.roadSeat() && !game.cycling())
                game.motion.signals.toggle(2);
            break;
        case GLFW_KEY_COMMA:
        case GLFW_KEY_PERIOD:
            if (game.roadSeat() && !game.cycling()) {
                game.motion.signals.toggle(k == GLFW_KEY_COMMA ? -1 : 1);
                break;
            }
            if (game.deep()) {
                game.drive.warp = std::clamp(game.drive.warp + (k == GLFW_KEY_COMMA ? -1 : 1), 0, 4);
                break;
            }
            if (game.phase == Phase::Space && !game.autoNav && !game.flight.plan.armed) {
                game.flight.transferWarp = 0.;
                game.flight.warp = std::clamp(game.flight.warp + (k == GLFW_KEY_COMMA ? -1 : 1), 0, 5);
            }
            break;
        case GLFW_KEY_J:
            if (ScoutPilot::available(game) || ui.scout.current(game))
                toggleScout(false);
            else if (game.mode == Mode::Car && ui.roadMode(game))
                toggleDriver(false);
            else
                game.command(Command::Drive);
            break;
        case GLFW_KEY_E:
            if (game.mode == Mode::Drone || game.flyingCamera())
                break;
            if (auto hit = game.interact(); hit.type == Target::Part) {
                ui.printer.begin(game, hit.id);
                ui.actions.clear();
                cursor();
                break;
            }
            if (game.sailing())
                ui.scout.release();
            game.command(Command::Use);
            if (game.factory) {
                ui.table.select(game.stage);
                ui.actions.clear();
                ui.drag = false;
                cursor();
            }
            break;
        case GLFW_KEY_C:
            endFlightCamera();
            ui.driver.release();
            ui.scout.release();
            game.command(Command::Car);
            break;
        case GLFW_KEY_B:
            game.command(Command::Battery);
            break;
        case GLFW_KEY_V:
            if (game.paired()) {
                changeFlightCamera();
                break;
            }
            ui.driver.release();
            ui.scout.release();
            if (game.mode == Mode::Ship && (game.onThrusters() || game.powered() || game.entering() ||
                                            game.deep() || game.phase == Phase::Space)) {
                game.observe(false);
                game.external = !game.external;
                game.zoomShip = 1.;
                game.panShip = game.tiltShip = 0.;
            } else
                game.command(Command::Drone);
            break;
        case GLFW_KEY_MINUS:
        case GLFW_KEY_EQUAL:
            if (game.roadSeat() && !game.site() && game.phase == Phase::Ground && !game.flyingCamera()) {
                auto& d = ui.driver;
                bool have = d.pacing();
                if ((!have && d.engaged()) || d.queued)
                    game.say("J 切回手动后可设定巡航速度");
                else if (!d.adjustPace(game, k == GLFW_KEY_EQUAL ? 1 : -1))
                    game.say("前进行驶时开启定速巡航");
                else if (!d.pacing())
                    game.say("已解除定速");
                else if (!have)
                    game.say("自己转向     - / + 调速     刹车解除     J 自动驾驶");
                break;
            }
            break;
        case GLFW_KEY_O:
            if (game.canTransfer())
                transfer();
            break;
        case GLFW_KEY_F:
            if (game.canTransfer() && game.mode != Mode::Drone) {
                transfer();
                break;
            }
            if (game.mode == Mode::Drone) {
                auto& cam = game.quad;
                cam.fpv = !cam.fpv;
                if (cam.fpv)
                    game.thirdPerson = false;
                game.say(cam.fpv               ? "固定广角   /   滚轮调倾角"
                         : ui.scout.tracking() ? "跟拍云台    鼠标环绕"
                                               : "侦察镜头   /   鼠标调俯仰");
            } else
                game.command(Command::Pilot);
            break;
        case GLFW_KEY_G:
            if (game.mode == Mode::Car && !game.onRock()) {
                ui.comfort = !ui.comfort;
                game.say(ui.comfort ? "舒适响应    G 切换" : "直接响应    G 切换");
            } else if (game.mode == Mode::Drone) {
                ui.scout.release();
                game.switchMotors();
            } else
                game.command(Command::Alternate);
            break;
        case GLFW_KEY_BACKSPACE:
            if (game.roadSeat()) {
                ui.driver.release();
                game.repairCoach();
            }
            break;
        case GLFW_KEY_R:
            endFlightCamera();
            ui.driver.release();
            ui.scout.release();
            game.command(Command::Recall);
            break;
        case GLFW_KEY_L:
            toggleRelay();
            game.say(game.relay.enabled ? "港区配送机器人   /   本地训练开启，无上传" : "已关闭本地训练");
            break;
        case GLFW_KEY_F7:
            exportRelay();
            break;
        case GLFW_KEY_F2:
            ui.hidden = !ui.hidden;
            break;
        case GLFW_KEY_F3:
            ui.perf = !ui.perf;
            break;
        case GLFW_KEY_F8:
            ui.preferencesDirty = true;
            ui.muted = !ui.muted;
            if (!ui.muted && ui.soundLevel == 0)
                ui.soundLevel = 8;
            game.say(ui.muted ? "音效已关闭" : "音效开启");
            break;
        case GLFW_KEY_F5:
            store(true);
            break;
        case GLFW_KEY_F9:
            resume();
            break;
        }
    }
    void click(int action) {
        if (ui.movePending) {
            if (action == GLFW_PRESS && ui.hit() == GLFW_KEY_ESCAPE)
                key(GLFW_KEY_ESCAPE);
            return;
        }
        if (ui.vehicles.active) {
            if (action != GLFW_PRESS)
                return;
            double dx = (1. - ui.pointerX) * ui.canvasX, y = ui.pointerY * ui.canvasY;
            auto* target = ui.vehicles.selected();
            if (dx < 111. && y < 61.)
                finishPick(0);
            else if (target && std::abs(ui.canvasY - y - 47.) < 23. && dx > 25. && dx <= 150.)
                finishPick(GLFW_KEY_F);
            else if (target && std::abs(ui.canvasY - y - 47.) < 23. && dx > 151. && dx <= 268.)
                finishPick(GLFW_KEY_J);
            else if (target && std::abs(ui.canvasY - y - 47.) < 23. && dx > 280. && dx <= 407. &&
                     ScoutPilot::canTrack(game, target->motor))
                finishPick(GLFW_KEY_V);
            else if (ui.vehicles.hit(ui.pointerX, ui.pointerY) >= 0) {
                ui.vehicles.point(ui.pointerX, ui.pointerY);
                finishPick(GLFW_KEY_F);
            }
            return;
        }
        if (!pointer())
            return;
        if (measuring()) {
            if (action == GLFW_PRESS) {
                ui.drag = true;
                rotated = false;
                ui.dragX = lastX;
                ui.dragY = lastY;
            } else {
                if (ui.drag && !rotated) {
                    game.toastTime = 0.;
                    game.kit.sample(++shutters, ui.pointerX, ui.pointerY);
                }
                ui.drag = false;
            }
            return;
        }
        if (action == GLFW_RELEASE && ui.mapTap) {
            ui.mapTap = false;
            if (ui.map && ui.drag && !ui.planning && !ui.search) {
                ui.drag = false;
                ui.wheel = 0.;
                double x = ui.pointerX * ui.canvasX, y = ui.pointerY * ui.canvasY;
                if (ui.rockChart(game)) {
                    double a = (x - ui.canvasX * .5) / ui.moonScale(),
                           b = (y - ui.canvasY * .5) / ui.moonScale();
                    double r = 1. - a * a - b * b;
                    if (r <= .002)
                        return;
                    auto basis = moonTangent(moonNormal({ui.angle, ui.incline}));
                    auto geo = moonGeo(basis.global({a, std::sqrt(r), b}));
                    ui.angle = geo.lon;
                    ui.incline = geo.lat;
                } else {
                    ui.slideChart(game, (x - (ui.canvasX - 318.) * .5) / ui.canvasY, y / ui.canvasY - .513);
                    if (game.mode == Mode::Car && ui.roadMode(game))
                        selectRoad(true, -1, true);
                }
                ui.refusedAt = -100.;
                ui.actions.clear();
                return;
            }
        }
        if (action == GLFW_RELEASE && ui.ink.pending >= 0) {
            int body = ui.ink.release(ui.pointerX * ui.canvasX, ui.pointerY * ui.canvasY);
            if (ui.drag && ui.map && ui.layer(game) == 2 && body >= 0) {
                ui.drag = false;
                key(pickBody + body);
                return;
            }
        }
        if (action == GLFW_RELEASE && ui.curve.active) {
            ui.curve.held = false;
            if (ui.curve.dirty)
                ui.curve.project(game);
            return;
        }
        if (action == GLFW_RELEASE) {
            // Retune the ascent forecast once on release, not once per pixel.
            if (ui.pad.drag == ascentGoal && flightPointer() && !game.launch.running) {
                double h = ui.goalPosition();
                if (std::abs(h - game.launch.target) > .01) {
                    game.launch.configure(game.flight.mass(), h, game.launch.heading);
                    game.syncLaunch();
                }
            }
            ui.pad.drag = 0;
            ui.pad.left = false;
            ui.settingEpoch = false;
            ui.deck.pressed = 0;
        }
        if (action == GLFW_PRESS) {
            ui.ink.pending = -1;
            ui.mapTap = false;
            int hit = ui.hit();
            if (hit) {
                if (ui.title)
                    ui.keyFocus = false;
                ui.dragX = lastX;
                ui.dragY = lastY;
                if (ui.search && (hit == GLFW_KEY_M || hit == switchA || hit == switchB || hit == GLFW_KEY_G))
                    ui.search = false;
                key(hit);
                return;
            }
            if (tourOpen()) {
                if (!ui.search && preview) {
                    ui.drag = true;
                    ui.dragX = lastX;
                    ui.dragY = lastY;
                }
                return;
            }
            if (flightPointer()) {
                ui.pad.left = true;
                return;
            }
            if (ui.garage.active || ui.hangar.active || ui.printer.active || game.factory) {
                ui.drag = true;
                ui.dragX = lastX;
                ui.dragY = lastY;
                return;
            }
            if (ui.planning) {
                ui.dragX = lastX;
                ui.dragY = lastY;
                ui.planAction(game, plotAim);
                return;
            }
            if (ui.map) {
                double x = ui.pointerX * ui.canvasX, y = ui.pointerY * ui.canvasY;
                bool moon = ui.layer(game) == 10;
                bool street = (ui.layer(game) == 0 || ui.layer(game) == 1) && game.mode == Mode::Car &&
                              ui.roadMode(game) && ui.globeSpan(game) < 5000.;
                ui.mapTap = !ui.search && x > 5. && x < ui.canvasX - (moon ? 5. : 318.) && y > 74. &&
                            y < ui.canvasY - 64. && (street || ui.scoutMap(game));
                if (ui.layer(game) == 2)
                    ui.ink.press(ui.pointerX * ui.canvasX, ui.pointerY * ui.canvasY);
                if (ui.layer(game) == 7) {
                    double y = ui.pointerY * ui.canvasY;
                    if (y < ui.canvasY - 297 || y > ui.canvasY - 78 ||
                        ui.pointerX * ui.canvasX > ui.canvasX - 318.)
                        return;
                    ui.pickTime();
                }
                ui.drag = true;
                ui.dragX = lastX;
                ui.dragY = lastY;
            }
        } else {
            ui.drag = false;
            ui.handle = -1;
        }
    }
    void mouse(double x, double y) {
        if (ui.wheelMenu.active) {
            double scale = .1 * ui.sensitivity;
            ui.wheelMenu.shift((x - lastX) * scale, (y - lastY) * scale);
            lastX = x;
            lastY = y;
            return;
        }
        if (pointer()) {
            int w, h;
            glfwGetWindowSize(win, &w, &h);
            if (w > 0 && h > 0) {
                int lastHit = tourOpen() ? ui.hit() : 0;
                ui.pointerX = x / w;
                ui.pointerY = y / h;
                if (ui.vehicles.active) {
                    ui.vehicles.point(ui.pointerX, ui.pointerY);
                    return;
                }
                if (measuring() && ui.drag) {
                    double dx = x - ui.dragX, dy = y - ui.dragY;
                    if (rotated || std::hypot(dx, dy) > 3.) {
                        rotated = true;
                        double step = .00047 * ui.sensitivity;
                        game.kit.turn(dx * step, dy * step);
                        ui.dragX = x;
                        ui.dragY = y;
                    }
                }
                if (tourOpen() && ui.hit() != lastHit)
                    repaintTour = true;
                if (ui.title && !ui.paused && !ui.roaming) {
                    int hit = ui.hit();
                    if (ui.practiceOpen)
                        pointAtExercise(hit);
                    auto it = std::find(ui.startKeys.begin(), ui.startKeys.end(), hit);
                    if (it != ui.startKeys.end()) {
                        ui.titleItem = int(it - ui.startKeys.begin());
                        ui.keyFocus = false;
                    }
                }
                if (flightPointer()) {
                    if (ui.pad.drag == ascentLever)
                        setLever(ui.powerPosition());
                    else if (!ui.pad.drag && !first && (ui.pad.left || ui.pad.right))
                        turnFlight(x - lastX, y - lastY);
                }
                if (game.atPanel() && !menu() && ui.deck.pressed == lever)
                    ui.deck.action(game, lever, ui.pointerY * ui.canvasY, ui.canvasY);
                if (ui.curve.active && ui.curve.held)
                    ui.curve.drag(ui.pointerX * ui.canvasX, ui.pointerY * ui.canvasY, ui.canvasX, ui.canvasY);
                auto turnModel = [&](auto& p) {
                    p.spin = wrap(p.spin - (x - ui.dragX) / w * 7.1);
                    p.tilt = std::clamp(p.tilt + (y - ui.dragY) / h * 4., -1.54, 1.54);
                    ui.dragX = x;
                    ui.dragY = y;
                };
                if (ui.drag) {
                    if (tourOpen() && !ui.search && preview) {
                        double yaw = (ui.dragX - x) * (4.46 / w);
                        double pitch = (y - ui.dragY) * (2.72 / h);
                        if (yaw || pitch) {
                            ui.tour.turn(*preview, yaw, pitch);
                            repaintTour = true;
                        }
                        ui.dragX = x;
                        ui.dragY = y;
                    } else if (ui.garage.active) {
                        freshGarage = false;
                        turnModel(ui.garage);
                    } else if (ui.hangar.active)
                        turnModel(ui.hangar);
                    else if (ui.printer.active)
                        turnModel(ui.printer);
                    else if (game.factory)
                        turnModel(ui.table);
                }
                if (ui.map && ui.drag) {
                    if (ui.mapTap) {
                        if (std::hypot((x - ui.dragX) * ui.canvasX / w, (y - ui.dragY) * ui.canvasY / h) <=
                            4.) {
                            lastX = x;
                            lastY = y;
                            return;
                        }
                        ui.mapTap = false;
                    }
                    if (ui.ink.pending >= 0) {
                        if (ui.ink.within(ui.pointerX * ui.canvasX, ui.pointerY * ui.canvasY)) {
                            lastX = x;
                            lastY = y;
                            return;
                        }
                        ui.ink.pending = -1;
                    }
                    double dx = (x - ui.dragX) / w, dy = (y - ui.dragY) / h;
                    if (ui.planning)
                        ui.planDrag(game, dx * ui.canvasX, dy * ui.canvasY);
                    else if (ui.layer(game) == 2 && ui.settingEpoch)
                        ui.selectEpoch();
                    else if (ui.layer(game) == 7)
                        ui.pickTime();
                    else if (!game.orbit() &&
                             (ui.rockChart(game) || ui.layer(game) == 1 || ui.layer(game) == 0 ||
                              (ui.layer(game) == 5 && ui.siteKnown(game))) &&
                             (dx || dy))
                        ui.slideChart(game, -dx * ui.canvasX / ui.canvasY, -dy);
                    else {
                        if (!game.site() && !game.orbit() && (std::abs(dx) + std::abs(dy) > 1.e-6))
                            ui.pointAway = true;
                        if (ui.layer(game) == 6) {
                            double px = std::min((ui.canvasX - 318) * .949, (ui.canvasY - 177.) * 2.) * ui.zoom;
                            ui.angle = wrap(ui.angle - dx * ui.canvasX * 2 * pi / px);
                            ui.incline = std::clamp(ui.incline + dy * ui.canvasY * 2 * pi / px, -1.54, 1.54);
                            ui.dragX = x;
                            ui.dragY = y;
                            lastX = x;
                            lastY = y;
                            return;
                        }
                        double speed = ui.zoom;
                        ui.angle = wrap(ui.angle - dx * 4.3 / speed);
                        ui.incline = std::clamp(ui.incline + dy * 3.1 / speed, -1.569, 1.569);
                    }
                    ui.dragX = x;
                    ui.dragY = y;
                }
            }
        } else if (!menu() && !first && !ui.guided) {
            double factor = .1 * ui.sensitivity;
            if (game.sensing() && game.kit.mode == FieldKit::Cloud)
                game.kit.turn((x - lastX) * .0047 * factor, (y - lastY) * .0047 * factor);
            else if (game.paired() && !game.flyingCamera())
                cameraPilot.orbit((x - lastX) * .0042 * factor, (lastY - y) * .0038 * factor);
            else if (ui.scout.current(game) && ui.scout.tracking() && !game.quad.fpv && !game.thirdPerson)
                ui.scout.orbit((x - lastX) * .0042 * factor, (lastY - y) * .0038 * factor);
            else if (ui.livePlot(game) || game.tracking())
                turnFlight(x - lastX, y - lastY);
            else
                game.look((x - lastX) * .00255 * factor / game.kit.zoom,
                          (lastY - y) * .00255 * factor / game.kit.zoom);
        }
        lastX = x;
        lastY = y;
        first = false;
    }
    void advance(const Control& raw) {
        // A held throttle must not become an aircraft pitch command, or
        // vice versa, even if the radio drops out during a bend.
        bool flying = game.flyingCamera();
        if (cameraWasFree != flying) {
            returnToNeutral = cameraStickHeld;
            cameraWasFree = flying;
        }
        cameraStickHeld = RoadPilot::takeover(raw) || std::abs(raw.lift) > .022 || std::abs(raw.roll) > .022;
        returnToNeutral &= cameraStickHeld;
        const Control frame = returnToNeutral ? Control{} : raw;
        const Control in = ScoutPilot::split(game, frame, ui.driver.engaged());
        auto driveTick = [&](const Control& cmd) {
            if (game.paired()) {
                const bool launching = !game.airborneCamera();
                cameraPilot.alongside(game, cmd, frame);
                if (launching && game.airborneCamera() && game.kit.path) {
                    V p = game.drone.pos;
                    if (game.kit.rotary)
                        game.kit.spin(++shutters);
                    else
                        game.kit.trail(++shutters, 3, p.y - game.floorAt(p));
                }
            } else
                game.step(cmd);
        };
        if (ui.choosing())
            return;
        if (tideJob.waiting())
            return;
        if (!in.wait)
            releaseWait = false;
        if (game.system == 1 && in.wait && game.phase == Phase::Ground && game.mode == Mode::Foot &&
            !game.ski.on && !game.touchdownHold && !ui.guided && !game.kit.hold) {
            if (releaseWait)
                return;
            if (tideJob.begin(game, glfwGetTime(), [in](Game& g) { g.step(in); }))
                return;
        }
        if (game.sensing() && game.kit.hold)
            return;
        const double before = game.proper;
        bool hadPanel = game.lookDown, hadPointer = pointer();
        auto phase = game.phase;
        if (ui.guided && (in.move || in.strafe || in.turn || in.tilt || in.lift))
            ui.guided = false;
        auto& driver = ui.driver;
        if (driver.queued && ((!game.flyingCamera() && RoadPilot::takeover(in)) || game.mode != Mode::Car))
            driver.release();
        if (ui.guided)
            ui.guided = demo.tickDemo(game);
        else if (ui.scout.engaged()) {
            auto& s = ui.scout;
            int steps = in.wait && s.moving() ? 6 : 1;
            for (int k = 0; k < steps; ++k) {
                bool moving = s.moving();
                auto action = s.update(game, in);
                if (!s.engaged()) {
                    action.wait = false;
                    game.say("已接管");
                } else if (moving && !s.moving())
                    game.say(s.status());
                game.step(action);
                if (!s.current(game))
                    s.release();
                if (!s.moving())
                    break;
            }
        } else if (driver.engaged()) {
            // Keep every tyre contact and sensor tick at 120 Hz. Stop
            // fast-forward the instant the driver hands back control.
            int steps = in.wait && driver.moving() && (!RoadPilot::takeover(in) || driver.pacing()) ? 6 : 1;
            for (int j = 0; j < steps; ++j) {
                bool moving = driver.moving();
                bool paced = driver.pacing();
                auto action = driver.update(game, ui.road, in);
                if (!driver.engaged())
                    game.say(paced ? "已解除定速" : "已接管    J 恢复自动驾驶");
                else if (moving && !driver.moving())
                    game.say(driver.status());
                driveTick(action);
                if (game.mode != Mode::Car)
                    driver.release();
                if (!driver.moving())
                    break;
            }
        } else
            driveTick(in);
        if (ui.drill.active())
            ui.drill.update(game, ui, std::clamp(game.proper - before, 0., 6. * tick));
        if (!game.powered() && (ui.plot.open || ui.plot.touched))
            ui.plot = {};
        if (hadPanel && (!game.atPanel() || phase != game.phase))
            seat(false);
        else if (hadPointer != pointer())
            cursor();
    }
    double down(int k) const { return glfwGetKey(win, k) == GLFW_PRESS ? 1 : 0; }
    template <class Read> Control sampleInput(Read down, double now) const {
        Control input;
        input.move = down(GLFW_KEY_W) - down(GLFW_KEY_S);
        input.strafe = down(GLFW_KEY_D) - down(GLFW_KEY_A);
        input.turn = down(GLFW_KEY_RIGHT) - down(GLFW_KEY_LEFT);
        input.tilt = down(GLFW_KEY_UP) - down(GLFW_KEY_DOWN);
        input.roll = down(GLFW_KEY_E) - down(GLFW_KEY_Q);
        input.rcs = down(GLFW_KEY_LEFT_ALT);
        input.sprint = down(GLFW_KEY_LEFT_SHIFT);
        input.handbrake = game.roadSeat() && !game.cycling() && down(GLFW_KEY_LEFT_CONTROL);
        input.lowRange = game.mode == Mode::Car && down(GLFW_KEY_RIGHT_SHIFT);
        input.wait = down(GLFW_KEY_T);
        input.jump = down(GLFW_KEY_SPACE);
        input.lift = down(GLFW_KEY_SPACE) - down(GLFW_KEY_LEFT_CONTROL);
        if (game.powered()) {
            auto& l = game.launch;
            input.bodyAxes = !l.axes.classic;
            if (input.bodyAxes) {
                input.move = down(GLFW_KEY_LEFT_SHIFT) - down(GLFW_KEY_LEFT_CONTROL);
                input.tilt = std::clamp(input.tilt + down(GLFW_KEY_S) - down(GLFW_KEY_W), -1., 1.);
                input.sprint = l.axes.fine;
                input.wait = input.wait && holdSince >= 0. && now - holdSince >= .23;
                input.rcs = false;
                input.jump = false;
                input.lift = 0.;
            } else
                input.sprint |= l.axes.fine;
        }
        if (!menu() && !game.atPanel())
            ui.stick.mix(input, game);
        if (game.atPanel() && !menu())
            ui.deck.input(input);
        input.direct = !ui.comfort && game.phase == Phase::Ground &&
                       (game.mode == Mode::Car || game.mode == Mode::Drone || game.sailing());
        return input;
    }
    Control input() const {
        return sampleInput([&](int k) { return down(k); }, glfwGetTime());
    }
    void bind() {
        glfwSetWindowUserPointer(win, this);
        glfwSetKeyCallback(win, [](GLFWwindow* w, int k, int, int action, int) {
            auto& app = *static_cast<Controller*>(glfwGetWindowUserPointer(w));
            if (action == GLFW_RELEASE)
                app.releaseKey(k, glfwGetTime());
            bool adjust = action == GLFW_REPEAT && (k == GLFW_KEY_MINUS || k == GLFW_KEY_EQUAL) &&
                          app.ui.driver.pacing() && !app.menu() && !app.ui.choosing() && !app.game.kit.hold;
            if (action == GLFW_PRESS || adjust ||
                (action == GLFW_REPEAT && app.ui.printer.active &&
                 (k == GLFW_KEY_W || k == GLFW_KEY_S || k == GLFW_KEY_A || k == GLFW_KEY_D ||
                  k == GLFW_KEY_EQUAL || k == GLFW_KEY_MINUS)))
                app.key(k);
        });
        glfwSetCursorPosCallback(win, [](GLFWwindow* w, double x, double y) {
            static_cast<Controller*>(glfwGetWindowUserPointer(w))->mouse(x, y);
        });
        glfwSetMouseButtonCallback(win, [](GLFWwindow* w, int key, int action, int) {
            auto& wheelControl = *static_cast<Controller*>(glfwGetWindowUserPointer(w));
            if (key == GLFW_MOUSE_BUTTON_RIGHT && wheelControl.ui.vehicles.active) {
                if (action == GLFW_PRESS)
                    wheelControl.finishPick(0);
                return;
            }
            if (key == GLFW_MOUSE_BUTTON_RIGHT && wheelControl.wheel(key, action == GLFW_PRESS))
                return;
            if (wheelControl.ui.wheelMenu.active) {
                if (key == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS)
                    wheelControl.endWheel(true);
                return;
            }
            if (key == GLFW_MOUSE_BUTTON_RIGHT) {
                auto& app = *static_cast<Controller*>(glfwGetWindowUserPointer(w));
                if (app.measuring()) {
                    if (action == GLFW_PRESS)
                        app.game.kit.sample(++app.shutters);
                    return;
                }
                app.panFlight(action);
                if (!app.pointer() && (app.game.deep() || app.game.phase == Phase::Space))
                    app.game.observe(action == GLFW_PRESS);
            }
            if (key == GLFW_MOUSE_BUTTON_LEFT) {
                auto& app = *static_cast<Controller*>(glfwGetWindowUserPointer(w));
                if (app.pointer()) {
                    double x, y;
                    glfwGetCursorPos(w, &x, &y);
                    app.mouse(x, y);
                    app.click(action);
                } else if (action == GLFW_PRESS && app.game.canTransfer() && app.focusMotor && !app.menu())
                    app.transfer();
            }
        });
        glfwSetDropCallback(win, [](GLFWwindow* w, int count, const char** names) {
            auto& c = *static_cast<Controller*>(glfwGetWindowUserPointer(w));
            if (c.ui.vehicles.active)
                c.finishPick(0);
            if (c.ui.wheelMenu.active)
                c.endWheel(false);
            if (count == 1)
                c.loadDesign(fs::u8path(names[0]));
            else
                c.game.say("请一次拖入一个设计");
        });
        glfwSetCharCallback(win, [](GLFWwindow* w, unsigned int code) {
            static_cast<Controller*>(glfwGetWindowUserPointer(w))->character(code);
        });
        glfwSetScrollCallback(win, [](GLFWwindow* w, double, double y) {
            auto& ctl = *static_cast<Controller*>(glfwGetWindowUserPointer(w));
            auto& ui = ctl.ui;
            if (ui.movePending || ctl.game.relay.connected)
                return;
            if (ui.vehicles.active) {
                if (y)
                    ui.vehicles.cycle(y > 0. ? -1 : 1);
                return;
            }
            if (ui.wheelMenu.active) {
                auto& a = ui.wheelMenu;
                if (y != 0.)
                    a.select(a.index < 0 ? 0 : a.index + (y > 0. ? -1 : 1));
                return;
            }
            if (!ctl.menu() && ctl.game.sensing()) {
                ctl.game.kit.magnify(y);
                return;
            }
            if (!ctl.menu() && ctl.game.paired()) {
                if (!ctl.game.flyingCamera())
                    ctl.cameraPilot.dolly(y);
                return;
            }
            if (!ctl.menu() && ui.scout.current(ctl.game) && ui.scout.tracking() && !ctl.game.quad.fpv &&
                !ctl.game.thirdPerson) {
                ui.scout.dolly(y);
                return;
            }
            if (ctl.scrollFlight(y))
                return;
            if (ui.roaming && !ui.paused)
                ctl.key(ui.search ? (y > 0 ? GLFW_KEY_UP : GLFW_KEY_DOWN)
                                  : (y > 0 ? GLFW_KEY_LEFT : GLFW_KEY_RIGHT));
            else if (ui.title && ui.practiceOpen && !ui.paused) {
                ctl.browser.pending = -1;
                ui.selectRow(ui.choice() + (y > 0. ? -1 : 1));
                ui.keyFocus = true;
            } else if (ui.garage.active) {
                ctl.freshGarage = false;
                ui.garage.magnify = std::clamp(ui.garage.magnify * exp(y * .135), .47, 3.5);
            } else if (ui.hangar.active)
                ui.hangar.magnify = std::clamp(ui.hangar.magnify * exp(y * .13), .42, 3.6);
            else if (ctl.game.factory)
                ui.table.magnify = std::clamp(ui.table.magnify * exp(y * .13), .5, 3.6);
            else if (ui.curve.active)
                ui.curve.action(ctl.game, y > 0. ? GLFW_KEY_W : GLFW_KEY_S);
            else if (!ctl.menu() && ui.livePlot(ctl.game)) {
                ui.plot.touched = true;
                ui.plot.zoom = std::clamp(ui.plot.zoom * exp(.15 * y), .23, 32.);
            } else if (!ctl.menu() && ctl.game.orbit() && ctl.game.freeLook)
                ctl.game.magnify(y);
            else if (!ctl.menu() && ctl.game.following()) {
                auto& g = ctl.game;
                g.distanceFactor = std::clamp(g.distanceFactor * exp(-y * .107), .54, 2.7);
            } else if (!ctl.menu() && ctl.game.tracking()) {
                auto& g = ctl.game;
                g.zoomShip = std::clamp(g.zoomShip * exp(-y * .104), .52, 3.);
            } else if (!ctl.menu() && ctl.game.mode == Mode::Drone && ctl.game.quad.fpv) {
                ctl.game.quad.tilt(y > 0. ? 2 : -2);
            } else if (ui.printer.active)
                ui.printer.magnify = std::clamp(ui.printer.magnify * exp(y * .13), .42, 3.6);
            else if (ui.planning)
                ui.scroll(static_cast<Controller*>(glfwGetWindowUserPointer(w))->game, y);
            else if (ui.map && ui.forecast)
                ui.fraction = saturate(ui.fraction + y / 192.);
            else if (ui.map) {
                auto& g = static_cast<Controller*>(glfwGetWindowUserPointer(w))->game;
                int page = ui.layer(g);
                if (!g.orbit() && (page == 10 || page == 0 || page == 1 || (page == 5 && ui.siteKnown(g)))) {
                    if (y * ui.wheel < 0.)
                        ui.wheel = 0.;
                    ui.wheel = std::clamp(
                        ui.wheel + y * ((page == 1 && ui.zoom > 1.18) || ui.zoom < .99 ? .95 : .37), -25., 25.);
                } else
                    ui.zoomChart(g, y);
            }
        });
        glfwSetWindowRefreshCallback(win, [](GLFWwindow* w) {
            static_cast<Controller*>(glfwGetWindowUserPointer(w))->repaintTour = true;
        });
        glfwSetWindowFocusCallback(win, [](GLFWwindow* w, int focused) {
            auto& ctl = *static_cast<Controller*>(glfwGetWindowUserPointer(w));
            ctl.repaintTour = true;
            ctl.freshGarage = false;
            if (ctl.tourOpen())
                ctl.ui.drag = false;
            if (!focused) {
                if (ctl.ui.vehicles.active)
                    ctl.finishPick(0);
                if (ctl.ui.wheelMenu.active)
                    ctl.endWheel(false);
                ctl.store(false);
                if (!ctl.menu()) {
                    if (ctl.game.lookDown)
                        ctl.seat(false);
                    ctl.ui.guide = ctl.ui.guideFor(ctl.game);
                    ctl.ui.paused = true;
                }
                ctl.cursor();
            }
            ctl.first = true;
        });
    }
};
struct Adaptive {
    int frames = 0;
    double ms = 0;
    void update(Stats& stats, const Display& d) {
        if (!d.automatic) {
            stats.scale = d.quality == 2 ? 1. : d.quality == 1 ? .85 : .65;
            stats.quality = d.quality;
            frames = 0;
            ms = 0;
            return;
        }
        if (stats.gpu <= 0 || !std::isfinite(stats.gpu))
            return;
        ++frames;
        ms += std::min(66., stats.gpu);
        if (frames < 48)
            return;
        double avg = ms / frames;
        frames = 0;
        ms = 0;
        if (avg > 15.3)
            stats.scale = std::max(.55, stats.scale - .075);
        else if (avg < 10.5)
            stats.scale = std::min(1., stats.scale + .075);
        stats.quality = stats.scale > .86 ? 2 : stats.scale > .62 ? 1 : 0;
    }
};
void play(GLFWwindow* w, const fs::path& folder, Render& r, Hud& hud, const Catalog& cat, bool directDemo,
          const fs::path& base) {
    Controller app(w, folder / "voyage-v3.sav", cat);
    r.sensor.folder = folder / "captures";
    app.assets = base;
    if (fs::exists(app.path))
        app.resume();
    else if (fs::exists(folder / "voyage-v2.sav") && app.game.load(folder / "voyage-v2.sav"))
        app.game.say("已导入第二版进度   /   旧档单独保留");
    else if (fs::exists(folder / "voyage.sav") && app.game.load(folder / "voyage.sav"))
        app.game.say("已导入初版进度   /   旧档单独保留");
    std::error_code ec;
    app.ui.hasExploration = fs::exists(app.explorationSlot(), ec);
    app.ui.hasSave = !app.readOnly && (fs::exists(app.path) || app.game.proper > 0.);
    app.ui.title = true;
    const fs::path options = folder / "options-v3.ini";
    app.ui.readOptions(options);
    Game backdrop = scene(7);
    app.bind();
    if (directDemo)
        app.key(GLFW_KEY_F10);
    glfwShowWindow(w);
    glfwSwapInterval(1);
    app.cursor();
    double last = glfwGetTime(), counter = last, saveTime = last, acc = 0;
    int frames = 0;
    Sound sound;
    app.ui.soundAvailable = sound.available();
    Adaptive scale;
    while (!glfwWindowShouldClose(w)) {
        if (!glfwGetWindowAttrib(w, GLFW_FOCUSED) || glfwGetWindowAttrib(w, GLFW_ICONIFIED)) {
            glfwWaitEventsTimeout(.3);
            last = glfwGetTime();
            continue;
        }
        const bool choosing = app.ui.choosing();
        if (choosing)
            glfwWaitEventsTimeout(.063);
        else if (!app.menu() && app.game.sensing() && r.sensor.frozen(app.game) && !app.ui.stick.enabled)
            glfwWaitEventsTimeout(.06);
        else if (app.browsing() && !app.browser.ready && r.lunarTiles.stream)
            glfwWaitEventsTimeout(.003);
        else if ((app.tourOpen() || (app.browsing() && app.browser.ready && app.browser.pending < 0)) &&
                 !app.repaintTour && !app.ui.stick.enabled)
            glfwWaitEventsTimeout(.095);
        else if (app.menu())
            glfwWaitEventsTimeout(((app.ui.paused && app.ui.guide == 7) || app.ui.printer.active ||
                                   app.ui.hangar.active || (app.ui.garage.active && app.ui.drag) ||
                                   (app.game.factory && app.ui.drag))
                                      ? .016
                                  : app.ui.map || app.ui.title ? .029
                                                               : .085);
        else
            glfwPollEvents();
        app.pollDesign();
        app.pollMove();
        if (!app.ui.choosing() && !app.ui.movePending)
            app.pollRoad();
        app.tideJob.poll(app.game, glfwGetTime());
        int width, height;
        glfwGetFramebufferSize(w, &width, &height);
        double t = glfwGetTime(), dt = std::min(.1, t - last);
        last = t;
        if (width < 1 || height < 1)
            continue;
        if (choosing)
            dt = 0.;
        if (!app.ui.choosing())
            app.pollStick(t, dt);
        auto in = app.input();
        if (!app.game.fieldView() || (app.game.kit.bumper && !RearLens::live(app.game)))
            app.game.kit.close();
        const bool inspecting = app.ui.choosing() || (app.game.sensing() && app.game.kit.hold);
        if (!app.menu() && !inspecting) {
            acc += dt;
            while (acc >= tick) {
                app.advance(in);
                acc -= tick;
            }
            if (t - saveTime > 20) {
                app.store(false);
                saveTime = t;
            }
        } else if (app.ui.map) {
            if (!app.ui.search && !app.ui.planning) {
                app.ui.updateChart(app.game, dt);
                if (app.ui.layer(app.game) == 7)
                    app.ui.fraction = saturate(app.ui.fraction + dt * in.turn * .23);
                else if (!app.game.orbit() && (app.ui.rockChart(app.game) || app.ui.layer(app.game) == 1 ||
                                               app.ui.layer(app.game) == 0 ||
                                               (app.ui.layer(app.game) == 5 && app.ui.siteKnown(app.game)))) {
                    if (in.turn || in.tilt)
                        app.ui.slideChart(app.game, dt * in.turn * .57, -dt * in.tilt * .57);
                } else {
                    if (!app.game.site() && !app.game.orbit() && (in.turn || in.tilt))
                        app.ui.pointAway = true;
                    app.ui.angle = wrap(app.ui.angle + dt * in.turn);
                    app.ui.incline = std::clamp(app.ui.incline + dt * in.tilt, -1.54, 1.54);
                }
            }
            app.game.stepSatellites(dt, true);
        }
        app.ui.uiTime += dt;
        app.ui.glance = !app.menu() && (glfwGetKey(w, GLFW_KEY_GRAVE_ACCENT) == GLFW_PRESS ||
                                        glfwGetKey(w, GLFW_KEY_RIGHT_ALT) == GLFW_PRESS);
        sound.update(app.game, inspecting || app.tideJob.waiting() || app.ui.muted || app.menu(),
                     app.ui.soundLevel * .1);
        if (app.ui.preferencesDirty && !app.ui.paused) {
            if (!app.ui.saveOptions(options))
                std::cerr << "Could not save preferences\n";
            app.ui.preferencesDirty = false;
        }
        app.settlePractice();
        if (app.pumpPractice(r, width, height) || app.stillPractice(width, height) ||
            app.stillMenu(width, height)) {
            if (r.sensor.photo.fence || r.sensor.writer.valid())
                r.sensor.pump();
            if (r.skies[1].lastUse >= 0. || r.skies[2].lastUse >= 0.)
                r.retireSkies(app.held.layer ? app.held.sky : app.visibleSky(*app.preview), t);
            continue;
        }
        if (app.stillTour(width, height) || app.stillWheel(width, height))
            continue;
        if (!inspecting && (!app.menu() || !app.ui.automatic))
            scale.update(r.stats, app.ui);
        r.begin();
        if (r.sensor.photo.fence || r.sensor.writer.valid())
            r.sensor.pump();
        if (app.reuseMenu(width, height))
            r.repeatSurface(app.ui.title ? backdrop : app.game, width, height);
        else if (app.ui.choosing())
            app.drawWheelScene(r, width, height);
        else if (app.tourOpen())
            app.drawTour(r, width, height);
        else if (app.ui.title && app.ui.practiceOpen)
            app.drawPractice(r, width, height);
        else if (app.ui.title) {
            auto opening = shoreView(backdrop, app.ui.menuStill ? 0. : app.ui.uiTime, double(width) / height);
            r.draw(backdrop, width, height, &opening);
        } else if (!app.ui.map && !app.ui.printer.active && !app.ui.garage.active && !app.ui.hangar.active &&
                   !app.game.factory && (!app.ui.livePlot(app.game) || app.ui.paused || app.ui.curve.active))
            r.draw(app.game, width, height);
        else {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, width, height);
            glClear(GL_COLOR_BUFFER_BIT);
        }
        app.readView(r);
        hud.render(app.game, cat, app.ui, r.stats, width, height);
        app.rememberMenu(r, app.ui.title ? backdrop : app.game, width, height);
        if (app.ui.garage.active) {
            app.drawnWidth = width;
            app.drawnHeight = height;
            app.garageHover = app.ui.hit();
            app.freshGarage = true;
        }
        r.finish();
        r.stats.cpu = (glfwGetTime() - t) * 1000.;
        glfwSwapBuffers(w);
        frames++;
        if (t - counter > .5) {
            r.stats.fps = frames / (t - counter);
            frames = 0;
            counter = t;
            checkGL("play");
        }
    }
    app.store(false);
    if (app.ui.preferencesDirty && !app.ui.saveOptions(options))
        std::cerr << "Could not save preferences\n";
}
} // namespace
namespace {
#include "tests/Playtest.inl"
#include "tests/BeamMask.inl"
#include "tests/Trace.inl"
double pct(std::vector<double> samples, double p) {
    if (samples.empty())
        return 0;
    std::sort(samples.begin(), samples.end());
    return samples[size_t((samples.size() - 1) * p)];
}
void benchmark(GLFWwindow* window, Render& r, Hud& hud, const Catalog& cat, int w, int h, int frames,
               int quality, bool noSwap, std::ostream& out, int onlyScene, bool timings, bool passes) {
    Display ui;
    std::ofstream costs;
    if (passes) {
        r.gpuMarks.enable();
        costs.open("gpu_passes.csv");
        if (!costs)
            throw std::runtime_error("Cannot open gpu_passes.csv");
        costs << "scene,frame,setup_shadow,mirror,solids,terrain,vegetation,water,sky,overlay,post,interface\n"
              << std::fixed << std::setprecision(6);
    }
    std::ofstream trace;
    if (timings) {
        trace.open("frames.csv", std::ios::trunc);
        if (!trace)
            throw std::runtime_error("Cannot open frames.csv");
        trace << "scene,frame,wall_ms,cpu_ms,gpu_ms,present_ms,simulation_ms,query_ms,draw_ms,hud_ms,finish_ms,"
                 "poll_ms,uploaded,visible,calls,objects_ms,land_ms,streets_ms,lightmap_ms,scatter_ms,"
                 "shadow_ms,mirror_ms,solids_ms,sky_post_ms,city_bytes,city_visible_bytes\n"
              << std::fixed << std::setprecision(5);
    }
    bool measured = false;
    ui.automatic = false;
    ui.quality = quality;
    Adaptive{}.update(r.stats, ui);
    out << std::fixed << std::setprecision(3) << w << "x" << h << " quality " << quality << " scale "
        << r.stats.scale << " frames " << frames << (noSwap ? " finish" : " swap") << "\n";
    out << "scene,fps,wall50_ms,wall95_ms,wall99_ms,cpu50_ms,cpu95_ms,gpu50_ms,gpu95_ms,calls,visible,total,"
           "working_set_MiB,peak_MiB,present95_ms,present99_ms,frames_over_16_67ms,terrain_patches,celestial_"
           "bodies,cpu99_ms,gpu99_ms,gpu_samples,wall_max_ms,model_triangles,model_full_triangles,"
           "shell_updates,shell_bytes,route_progress_m\n";
    std::vector<int> cases{0,   1,   3,   5,   7,   8,   14,  22,  26,  30,  33,  35,  38,  39,  41,  42,
                           48,  68,  70,  83,  85,  93,  96,  99,  104, 108, 114, 117, 126, 127, 136, 141,
                           142, 150, 156, 158, 160, 165, 174, 193, 199, 204, 207, 216, 221, 229, 244, 253,
                           266, 275, 276, 280, 288, 291, 294, 297, 299, 300, 304, 307, 313, 317, 319, 320,
                           321, 324, 326, 330, 333, 334, 337, 338, 340, 341, 344, 345, 346, 349};
    if (onlyScene == -3)
        cases = {406, 407, 409, 410, 412, 413, 414, 415, 417, 433, 435, 438};
    if (onlyScene == -2)
        cases.insert(cases.end(),
                     {354, 357, 363, 366, 386, 392, 401, 405, 406, 409, 412, 414, 417, 433, 435, 438});
    if (onlyScene == -4)
        cases.clear();
    if (onlyScene == -4 || onlyScene == -2)
        cases.insert(cases.end(), {449, 452, 455, 459, 462, 465, 468, 472, 476, 478, 480, 482, 484, 487, 489,
                                   494, 496, 497, 499, 507, 511, 516, 549, 565, 582, 588, 591, 593, 599, 601,
                                   603, 609, 611, 614, 628, 633, 636, 638, 647, 651, 654, 665, 676, 680});
    if (onlyScene == -5)
        cases = {905,  981,  1178, 1182, 1227, 1492, 1532, 1538, 1564,
                 1565, 1566, 1567, 1579, 1588, 1624, 1626, 1627};
    if (onlyScene >= 0 && onlyScene <= lastScene)
        cases = {onlyScene};
    for (int n : cases) {
        if ((onlyScene == -2 && n < 93) || (onlyScene == -1 && n >= 93) || (onlyScene >= 0 && n != onlyScene))
            continue;
        measured = true;
        auto g = scene(n);
        if ((n >= 905 && n <= 909) || (n >= 980 && n <= 984)) {
            g = Game{};
            startExercise(g, n < 980 ? Exercise(int(Exercise::Boulevard) + n - 905)
                                     : Exercise(int(Exercise::Bay) + n - 980));
        }
        g.message.clear();
        ui.curve.active = ui.hangar.active = ui.printer.active = ui.planning = false;
        ui.plot.open = n >= 799 && n <= 805;
        ui.plot.zoom = n == 802 ? 5.4 : 1.;
        ui.map = (n >= 39 && n <= 68) || n == 99 || n == 104 || n == 141 || (n >= 431 && n <= 438) ||
                 (n >= 488 && n <= 495);
        ui.lunar = n == 68;
        ui.alternate = n == 42 || n == 141;
        ui.detail = n == 48;
        ui.resetView(g);
        if (isStreetMap(n))
            streetMapView(ui, g, n);
        tourScene(ui, g, n);
        if (g.onRock()) {
            r.moonMesh.prepare(true, true, g.onMars());
            r.lunarTiles.update(!g.onMars(), true);
            ui.zoom = n == 435 ? 1.51 : n == 438 ? 4.11 : 1.;
        }
        if (n == 266 || n == 280) {
            ui.beginPlan(g, false);
            ui.planAction(g, n == 266 ? GLFW_KEY_5 : GLFW_KEY_6);
        }
        if (n == 193) {
            ui.beginPlan(g, true);
            ui.planAction(g, GLFW_KEY_4);
            ui.planAction(g, GLFW_KEY_G);
        }
        if (n == 93)
            ui.beginPlan(g, true);
        if (n == 320)
            ui.curve.begin(g);
        if (n >= 778 && n <= 783) {
            ui.hangar.begin(g);
            ui.hangar.open = n == 781;
            if (n >= 781) {
                ui.hangar.spin = .63;
                ui.hangar.tilt = .71;
            }
        }
        if (n == 326 || n == 330) {
            ui.hangar.begin(g);
            ui.hangar.kit = n == 330 ? Loadout{{2, 2, 2, 2, 2}} : Loadout{{1, 1, 1, 1, 1}};
            ui.hangar.choose(n == 330 ? 1 : 0);
            ui.hangar.update(g);
        }
        if (n == 108 || n == 628) {
            ui.printer.begin(g);
            ui.printer.select(g, n == 628 ? JetPod : Rover);
        }
        // The same route, pilot, traffic, brakes and suspension as in play.
        // Build the route once outside the measured interval. Don't leave
        // a pilot or map line in the next view.
        ui.driver.release();
        ui.streetPick = false;
        ui.road = {};
        const auto presses = r.press.generations;
        ui.driveLidar = n >= 2165 && n <= 2180;
        const bool driveAvenue = (n >= 2165 && n <= 2168) || (n >= 1564 && n <= 1566) ||
                                 (n >= 1643 && n <= 1647) || n == 1655 || (n >= 1831 && n <= 1833) ||
                                 n == 1838 || (n >= 1867 && n <= 1870) || n == 1875 || n == 1876 ||
                                 (n >= 2156 && n <= 2158) || n == 2163 || n == 2164;
        if (driveAvenue) {
            ui.road = planRoad(g.car.pos, forward(g.car.yaw), {}, true);
            if (!ui.road.active() || !ui.driver.engage(g, ui.road))
                throw std::runtime_error("Cannot engage avenue pilot");
        }
        RoadPlan bridgeTest;
        if (n == 1033 || n == 1036) {
            for (const auto& place : townSites())
                if (place.rank >= 11 && place.name == (n == 1033 ? "Hong Kong" : "New York"))
                    bridgeTest = planRoad(g.car.pos, forward(g.car.yaw), place.pos, false);
        }
        std::vector<double> times, cpu, gpu, present, perFrameGpu(frames, -1.);
        // Associate each delayed timer result with its actual measured frame.
        // Incomplete queries can occupy a slot for more than one ring cycle.
        std::vector<Render::GpuMarkers::Trace> traces(passes ? frames : 0);
        struct FrameTimes {
            double sim, query, draw, hud, finish, poll;
            int pages, visible, calls;
            Render::CpuTrace detail{};
            size_t cityBytes = 0, cityVisible = 0;
        };
        std::vector<FrameTimes> phases(timings ? frames : 0);
        std::array<int, 8> tag;
        tag.fill(-1);
        present.reserve(frames);
        times.reserve(frames);
        cpu.reserve(frames);
        gpu.reserve(frames);
        const double angle = g.active().yaw;
        const V flightStart = g.drone.pos;
        double start = 0, last = 0;
        for (int i = -72; i < frames; i++) {
            if (i == 0) {
                glFinish();
                start = last = glfwGetTime();
            }
            double t = glfwGetTime();
            double unitTime = double(std::max(0, i)) / frames;
            if (ui.hangar.active)
                ui.hangar.spin = unitTime * 2. * pi;
            else if (ui.curve.active)
                ui.curve.index = int(unitTime * TurnProgram::count);
            else if (g.onRock() && !ui.map) {
                Control in;
                if (g.luna.landed) {
                    in.move = g.mode == Mode::Car ? .756 : n == 413 ? -.768 : 0.;
                    in.strafe = sin(unitTime * 2. * pi) * .137;
                } else {
                    g.panShip = sin(unitTime * 2. * pi) * .81;
                }
                g.step(in);
                g.step(in);
            } else if (driveAvenue) {
                for (int j = 0; j < 2; ++j)
                    g.step(ui.driver.update(g, ui.road));
            } else if (n == 1834 || n == 1835 || n == 2159 || n == 2160) {
                Control fly;
                fly.move = 1.;
                fly.direct = true;
                g.step(fly);
                g.step(fly);
            } else if (n >= 1756 && n <= 1761) {
                // Dynamic lens stress. Advance the actual geodesic through
                // two ticks of 3600x per frame, including latitude drift.
                g.step({});
                g.step({});
            } else if (n == 1624) {
                // Warm up at rest in simulation time so the actual collision
                // with moving traffic lands inside the measured window.
                if (i >= 0) {
                    Control gas;
                    gas.move = i < 57 ? 1. : 0.;
                    gas.brake = i >= 57 ? .85 : 0.;
                    g.step(gas);
                    g.step(gas);
                }
            } else if ((n >= 1579 && n < 1624) || n == 1626 || n == 1627) {
                // Identical cameras and traffic. 1579 is pristine, 1588
                // retains a dent, 1626 stresses one rewrite per frame and
                // 1627 makes its only contact after the warm-up.
                if (n == 1626)
                    g.panels[0].dent[0] = g.panels[0].dent[1] = uint8_t((i & 1) ? 241 : 242);
                if (n == 1627 && i == frames / 2)
                    g.panels[0].strike(20., 0., 1., 0., 1.);
                g.panSurface = 2.46 + .12 * sin(i * .019);
            } else if (n >= 1178 && n <= 1185) {
                // 1.536 km at a fixed heading and height. This benchmark
                // exercises both atlas scales, streamed geometry and rebases.
                g.drone.pos = flightStart + forward(angle) * (unitTime * 1536.);
                g.proper += tick * 2.;
                g.earth += tick * 2.;
            } else if ((n >= 905 && n <= 909) || (n >= 980 && n <= 984)) {
                Control input;
                if (g.mode == Mode::Car) {
                    input.move = unitTime < .79 ? .91 : .15;
                    input.sprint = true;
                } else if (g.mode == Mode::Drone) {
                    input.move = .144;
                    input.turn = .16;
                } else {
                    input.move = .38;
                    g.body.yaw = angle + .46 * sin(unitTime * pi * 2.);
                }
                g.step(input);
                g.step(input);
            } else if (n >= 1033 && n < 1038) {
                // Exercise the actual road, water and flight controllers
                // during measurements. This input never runs during play.
                Control input;
                if (bridgeTest.active()) {
                    auto here = bridgeTest.cue(g.car.pos, forward(g.car.yaw));
                    double v = std::abs(g.velocity), s = here.progress + 5. + .49 * v;
                    V point = bridgeTest.sample(s);
                    double yaw = azimuth(bridgeTest.sample(s + 6.) - bridgeTest.sample(s - 6.));
                    point += right(yaw) * 2.08;
                    input.strafe =
                        std::clamp(wrap(azimuth(point - g.car.pos) - g.car.yaw) * (2.1 + .13 * v), -1., 1.);
                    input.move = std::clamp(.24 + (13.4 - v) * .3, 0., 1.);
                } else {
                    input.move = n == 1034 ? .82 : .21;
                    input.turn = n == 1034 ? 0. : .12;
                }
                g.step(input);
                g.step(input);
            } else if (n >= 462 && n <= 487) {
                Control c;
                if (g.mode == Mode::Car)
                    c.move = unitTime < .66 ? .89 : 0.;
                if (g.mode == Mode::Drone)
                    c.move = n == 476 ? 0. : .075;
                if (g.ski.on)
                    c.strafe = .091 * cos(unitTime * pi * 4.);
                g.step(c);
                g.step(c);
            } else if (n >= 338 && n <= 351) {
                g.proper += tick;
                if (g.transit())
                    g.through(std::min(tick, 3. / frames), {});
                else
                    g.flight.attitude =
                        Quaternion::view(angle + .081 * sin(unitTime * 2. * pi), g.active().pitch);
            } else if (n >= 288 && n <= 337) {
                Control in;
                in.move = n < 317 ? .54 : 0.;
                in.strafe = .11 * sin(unitTime * 6.283);
                g.step(in);
                g.step(in);
            } else if (ui.printer.active) {
                ui.printer.spin = unitTime * 2. * pi;
            } else if (g.entering()) {
                g.descent.warp = 0;
                g.panShip = sin(unitTime * 2. * pi) * 1.2;
                g.step({});
            } else if (n >= 156 && n <= 174) {
                if (n != 156)
                    g.launch.warp = 0;
                g.panShip = (n == 174 ? 1. : 0.) + sin(unitTime * 2. * pi) * 1.15;
                g.step({});
                g.step({});
            } else if (n == 221) {
                g.step({});
                g.step({});
            } else if (n == 126 || n == 229 || n == 244) {
                for (int j = 0; j < 2; ++j) {
                    Control c;
                    c.move = 1.;
                    c.sprint = true;
                    double z = g.car.pos.z;
                    double desired = azimuth(V(highway(z - 12.) - g.car.pos.x, 0., -12.));
                    c.strafe = std::clamp(wrap(desired - g.car.yaw) * 8., -1., 1.);
                    g.step(c);
                }
            } else if (n == 127 || n == 142) {
                Control c;
                c.move = .93;
                c.sprint = true;
                g.step(c);
                g.step(c);
            } else if (ui.map) {
                ui.angle = unitTime * 2. * pi;
                ui.uiTime = glfwGetTime();
                if (n == 104 || (n >= 488 && n <= 495)) {
                    ui.angle = g.location().lon;
                    ui.incline = g.location().lat;
                    double drift = .5 - .5 * cos(unitTime * 4. * pi);
                    double z = std::pow(4.85, drift);
                    ui.alternate = z >= 2.85;
                    ui.zoom = ui.alternate ? z * .85 / 2.85 : z;
                }
                if (n == 99)
                    g.satellites[g.system] = unitTime * scanTime * .999;
                if (n == 141)
                    ui.panZ = -unitTime * 286.;
            } else if (n == 30) {
                g.passage.l = Passage::half * (unitTime * 1.98 - 1.);
                g.duration = 12. * unitTime * .99;
                g.proper = 23. + g.duration;
                g.through(0.);
            } else {
                g.active().yaw = angle + sin(i * .019) * .38;
                if (n == 26) {
                    g.proper = 43. + unitTime * 9.;
                    g.earth = g.proper * g.ratio();
                }
                if (n == 38) {
                    // Hold distance for an optical sweep at the same beta.
                    g.proper += 1. / 60.;
                    g.earth += g.ratio() / 60.;
                } else {
                    g.step({});
                    g.step({});
                }
            }
            const double simulationDone = timings ? glfwGetTime() : 0.;
            int slot = r.current;
            bool previous = r.pending[slot];
            r.begin();
            if (r.drawQuery) {
                if (previous && tag[slot] >= 0) {
                    perFrameGpu[tag[slot]] = r.stats.gpu;
                    if (passes)
                        traces[tag[slot]] = r.gpuMarks.collect(slot);
                }
                if (passes) {
                    r.gpuMarks.active = &r.gpuMarks.slots[slot];
                    r.gpuMarks.active->touched = 0;
                    r.mark(Render::GpuMarkers::Begin);
                }
                tag[slot] = i;
            }
            Render::CpuTrace detail{};
            if (timings)
                r.cpuTrace = &detail;
            const double queryDone = timings ? glfwGetTime() : 0.;
            r.cpuStart = queryDone;
            if (!ui.map && !ui.printer.active && !ui.hangar.active && !ui.livePlot(g))
                r.draw(g, w, h);
            else {
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                glViewport(0, 0, w, h);
                glClear(GL_COLOR_BUFFER_BIT);
                r.stats.calls = 1;
                r.stats.tiles = r.stats.uploaded = 0;
                r.stats.total = r.stats.visible = 0;
                r.stats.selectedFaces = r.stats.fullFaces = 0;
                r.stats.celestialBodies = r.stats.terrainPatches = 0;
            }
            if (timings) {
                r.checkpoint(8);
                r.cpuTrace = nullptr;
            }
            const double drawDone = timings ? glfwGetTime() : 0.;
            hud.render(g, cat, ui, r.stats, w, h);
            const double hudDone = timings ? glfwGetTime() : 0.;
            if (passes) {
                r.mark(Render::GpuMarkers::Interface);
                r.gpuMarks.active = nullptr;
            }
            r.finish();
            double submitted = glfwGetTime();
            if (noSwap)
                glFinish();
            else
                glfwSwapBuffers(window);
            const double beforePoll = timings ? glfwGetTime() : 0.;
            glfwPollEvents();
            if (i >= 0) {
                double now = glfwGetTime();
                if (timings)
                    phases[i] = {1000. * (simulationDone - t),
                                 1000. * (queryDone - simulationDone),
                                 1000. * (drawDone - queryDone),
                                 1000. * (hudDone - drawDone),
                                 1000. * (submitted - hudDone),
                                 1000. * (now - beforePoll),
                                 r.stats.uploaded,
                                 r.stats.visible,
                                 r.stats.calls,
                                 detail,
                                 r.cityDraw.uploaded + r.quayDraw.uploaded,
                                 r.cityDraw.represented + r.quayDraw.represented};
                present.push_back(1000 * (now - submitted));
                times.push_back(1000 * (now - last));
                last = now;
                cpu.push_back(1000 * (submitted - t));
            }
        }
        glFinish();
        double wall = glfwGetTime() - start;
        // Drain only after the timed section, never block for a GPU sample mid-frame.
        for (size_t slot = 0; slot < tag.size(); ++slot)
            if (r.pending[slot]) {
                GLuint64 ns = 0;
                glGetQueryObjectui64v(r.queries[slot], GL_QUERY_RESULT, &ns);
                if (tag[slot] >= 0) {
                    perFrameGpu[tag[slot]] = double(ns) * 1.e-6;
                    if (passes)
                        traces[tag[slot]] = r.gpuMarks.collect(int(slot));
                }
                r.pending[slot] = false;
            }
        for (int i = 0; i < frames; ++i) {
            if (perFrameGpu[i] >= 0.) {
                gpu.push_back(perFrameGpu[i]);
                if (passes) {
                    costs << n << ',' << i;
                    for (double v : traces[i])
                        costs << ',' << v;
                    costs << '\n';
                }
            }
            if (timings) {
                trace << n << ',' << i << ',' << times[i] << ',' << cpu[i] << ',';
                if (perFrameGpu[i] >= 0.)
                    trace << perFrameGpu[i];
                auto& phase = phases[i];
                trace << ',' << present[i] << ',' << phase.sim << ',' << phase.query << ',' << phase.draw << ','
                      << phase.hud << ',' << phase.finish << ',' << phase.poll << ',' << phase.pages << ','
                      << phase.visible << ',' << phase.calls;
                for (double ms : phase.detail)
                    trace << ',' << ms;
                trace << ',' << phase.cityBytes << ',' << phase.cityVisible << '\n';
            }
        }
        checkGL("benchmark");
        double mem = 0, peak = 0;
#ifdef _WIN32
        PROCESS_MEMORY_COUNTERS p{};
        if (GetProcessMemoryInfo(GetCurrentProcess(), &p, sizeof(p))) {
            mem = p.WorkingSetSize / 1048576.;
            peak = p.PeakWorkingSetSize / 1048576.;
        }
#endif
        out << n << ',' << frames / wall << ',' << pct(times, .5) << ',' << pct(times, .95) << ','
            << pct(times, .99) << ',' << pct(cpu, .5) << ',' << pct(cpu, .95) << ',' << pct(gpu, .5) << ','
            << pct(gpu, .95) << ',' << r.stats.calls + 1 << ',' << r.stats.visible << ',' << r.stats.total
            << ',' << mem << ',' << peak << ',' << pct(present, .95) << ',' << pct(present, .99) << ','
            << std::count_if(times.begin(), times.end(), [](double ms) { return ms > 1000. / 60.; }) << ','
            << r.stats.terrainPatches << ',' << r.stats.celestialBodies << ',' << pct(cpu, .99) << ','
            << pct(gpu, .99) << ',' << gpu.size() << ',' << pct(times, 1.) << ',' << r.stats.selectedFaces
            << ',' << r.stats.fullFaces << ',' << r.press.generations - presses << ',' << r.press.bytes << ','
            << ui.driver.progress << '\n';
    }
    if (!measured)
        throw std::runtime_error("Unknown benchmark scene");
    if (timings) {
        trace.close();
        if (!trace)
            throw std::runtime_error("Cannot write frames.csv");
    }
}
} // namespace
struct StartupClosed {};
int main(int argc, char** argv) {
    bool directDemo = false, recordFlight = false, timings = false, passes = false;
    int onlyScene = -1;
    std::string testDesign;
    std::vector<int> captureList;
    bool instrumentShot = false;
    bool beamTest = false, sparse = true;
    bool shots = false, bench = false, clean = false, selftest = false, noSwap = false, fullMeshes = false,
         fullMirrors = false, unpackMaps = false, directStreets = false, unpackSurfaces = false,
         syncStreets = false, fullStreets = false, generalSurfaces = false;
    int width = 1366, height = 768, frames = 360, quality = 2, firstShot = 0, lastShot = 92;
    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        if (arg == "--demo")
            directDemo = true;
        if (arg == "--passes")
            passes = true;
        if (arg == "--timings")
            timings = true;
        if (arg == "--ground-bench")
            onlyScene = -4;
        if (arg == "--lunar-bench")
            onlyScene = -3;
        if (arg == "--cities")
            onlyScene = -5;
        if (arg == "--foundry")
            onlyScene = -2;
        if (arg == "--bench-scene" && i + 1 < argc)
            onlyScene = atoi(argv[++i]);
        if (arg == "--trace-flight")
            recordFlight = true;
        if (arg == "--capture")
            shots = true;
        if (arg == "--design-preview" && i + 1 < argc)
            testDesign = argv[++i];
        if (arg == "--shots" && i + 1 < argc) {
            shots = true;
            char* cur = argv[++i];
            while (*cur) {
                char* end = nullptr;
                long id = std::strtol(cur, &end, 10);
                if (cur == end || id < 0 || id > lastScene || (*end && *end != ','))
                    return 2;
                captureList.push_back(int(id));
                cur = end + int(*end != 0);
            }
        }
        if (arg == "--full-streets")
            fullStreets = true;
        if (arg == "--sync-streets")
            syncStreets = true;
        if (arg == "--direct-streets")
            directStreets = true;
        if (arg == "--general-surfaces")
            generalSurfaces = true;
        if (arg == "--unpack-surfaces")
            unpackSurfaces = true;
        if (arg == "--unpack-maps")
            unpackMaps = true;
        if (arg == "--full-mirrors")
            fullMirrors = true;
        if (arg == "--full-mesh")
            fullMeshes = true;
        if (arg == "--offscreen")
            noSwap = true;
        if (arg == "--full-scan")
            sparse = false;
        if (arg == "--check-beams")
            selftest = beamTest = true;
        if (arg == "--verify")
            selftest = true;
        if (arg == "--instruments")
            instrumentShot = true;
        if (arg == "--clean")
            clean = true;
        if (arg == "--benchmark")
            bench = true;
        if (arg == "--from" && i + 1 < argc)
            firstShot = std::clamp(atoi(argv[++i]), 0, lastScene);
        if (arg == "--to" && i + 1 < argc)
            lastShot = std::clamp(atoi(argv[++i]), 0, lastScene);
        if (arg == "--frames" && i + 1 < argc)
            frames = std::clamp(atoi(argv[++i]), 60, 10000);
        if (arg == "--width" && i + 1 < argc)
            width = std::clamp(atoi(argv[++i]), 800, 3840);
        if (arg == "--height" && i + 1 < argc)
            height = std::clamp(atoi(argv[++i]), 450, 2160);
        if (arg == "--quality" && i + 1 < argc)
            quality = std::clamp(atoi(argv[++i]), 0, 2);
    }
    bool test = shots || bench || selftest || recordFlight;
    auto folder = test ? fs::current_path() : saveFolder();
    std::error_code ec;
    fs::create_directories(folder, ec);
    std::ofstream log(folder / "run.log");
    log << std::unitbuf;
    GLFWwindow* window = nullptr;
    try {
        if (!glfwInit())
            throw std::runtime_error("glfwInit failed");
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        // Windows can clamp decorated hidden windows to a remote desktop's
        // work area. Do not silently benchmark a smaller framebuffer.
        if (test) {
            glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
            glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
#ifdef GLFW_COCOA_RETINA_FRAMEBUFFER
            glfwWindowHint(GLFW_COCOA_RETINA_FRAMEBUFFER, GLFW_FALSE);
#endif
        }
        if (!test) {
            int x, y, w, h;
            glfwGetMonitorWorkarea(glfwGetPrimaryMonitor(), &x, &y, &w, &h);
            width = std::min({1600, int(w * .9), int(h * .9 * 16 / 9)});
            height = width * 9 / 16;
        }
        window = glfwCreateWindow(width, height, "universe", nullptr, nullptr);
        if (!window)
            throw std::runtime_error("OpenGL 3.3 required");
        if (!test)
            glfwSetWindowSizeLimits(window, 800, 450, GLFW_DONT_CARE, GLFW_DONT_CARE);
        else
            glfwSetWindowSize(window, width, height);
        glfwMakeContextCurrent(window);
        glfwSwapInterval(0);
        glewExperimental = GL_TRUE;
        if (glewInit() != GLEW_OK)
            throw std::runtime_error("GLEW init failed");
        glGetError();
        int requestedWidth = width, requestedHeight = height;
        glfwGetFramebufferSize(window, &width, &height);
        if (test) {
            log << "Screen requested " << requestedWidth << "x" << requestedHeight << ", framebuffer " << width
                << "x" << height << "\n";
            if (width != requestedWidth || height != requestedHeight)
                throw std::runtime_error("Requested render resolution unavailable");
        }
        log << glGetString(GL_RENDERER) << " / " << glGetString(GL_VERSION) << "\n";
        {
            fs::path base = executable(argv[0]);
            bool parallel = GLEW_ARB_parallel_shader_compile && glMaxShaderCompilerThreadsARB;
            if (parallel)
                glMaxShaderCompilerThreadsARB(3);
            log << "Parallel shader compile hint " << parallel << ", GL ready " << glfwGetTime() << " s\n";
            Catalog cat;
            Render r;
            Hud hud;
            hud.init(base, r);
            int previous = -1;
            double last = 0.;
            auto startup = [&](int stage) {
                if (test)
                    return;
                glfwPollEvents();
                if (glfwWindowShouldClose(window))
                    throw StartupClosed{};
                double now = glfwGetTime();
                if (previous == stage && now - last < .045)
                    return;
                int w, h;
                glfwGetFramebufferSize(window, &w, &h);
                if (w <= 0 || h <= 0)
                    return;
                hud.drawStartup(w, h, stage, now);
                glfwSwapBuffers(window);
                if (previous == -1)
                    glfwShowWindow(window);
                previous = stage;
                last = now;
            };
            startup(0);
            hud.chart.submit(base / "shaders", "screen.vert", "atlas.frag");
            startup(1);
            cat.read(base / "data");
            r.specializeEarth = !generalSurfaces;
            r.useDxt5 = !unpackSurfaces && GLEW_EXT_texture_compression_s3tc;
            r.useDxt1 = !unpackSurfaces && (r.useDxt5 || GLEW_EXT_texture_compression_dxt1);
            log << "Ground, walls and vehicle skins " << (r.useDxt1 ? "BC1" : "expanded RGB") << ", plants "
                << (r.useDxt5 ? "BC3" : "expanded RGBA") << "\n";
            r.useBptc = !unpackMaps && (GLEW_VERSION_4_2 || GLEW_ARB_texture_compression_bptc);
            log << "Earth, harbour, snow and mountain storage " << (r.useBptc ? "BC7" : "expanded RGBA")
                << "\n";
            r.adaptiveMeshes = !fullMeshes;
            r.waterfront.enabled = !fullMirrors;
            r.useSight = !fullStreets;
            r.streamStreets = !syncStreets && !shots && !selftest && !recordFlight;
            r.land.synchronous = shots || recordFlight;
            GLfloat pointLimits[2]{};
            glGetFloatv(GL_ALIASED_POINT_SIZE_RANGE, pointLimits);
            r.sensor.sparse = sparse && pointLimits[0] <= 2.f && pointLimits[1] >= 2.f;
            log << "Survey depth gate " << (r.sensor.sparse ? "2x2" : "disabled") << "\n";
            r.cityDraw.enabled = !directStreets && (GLEW_VERSION_4_3 || GLEW_ARB_multi_draw_indirect) &&
                                 (GLEW_VERSION_4_2 || GLEW_ARB_base_instance) && glMultiDrawArraysIndirect;
            r.quayDraw.enabled = r.cityDraw.enabled;
            log << "Street instances " << (r.cityDraw.enabled ? "resident" : "direct") << "\n";
            r.init(base, cat, startup);
            startup(6);
            while (hud.chart.pending()) {
                startup(6);
                glfwWaitEventsTimeout(.025);
            }
            hud.linkChart();
            startup(7);
            checkGL("hud");
            log << "start " << glfwGetTime() << " s\n";
            if (test)
                log << "Shader setup in seconds   sky " << r.background.programs[0].initTime << "  swell "
                    << r.background.ocean(false).initTime << "  wait " << r.background.waits << "  atlas "
                    << hud.chart.initTime << "  terrain " << r.terrainProgram.initTime << "  world "
                    << r.world.initTime << "\n";
            if (recordFlight)
                traceFlight(window, r, hud, cat, width, height, log, clean, quality);
            else if (beamTest)
                checkBeams(r, width, height, quality, log);
            else if (selftest)
                verify(window, r, hud, cat, width, height, log, base);
            else if (shots) {
                if (captureList.empty())
                    for (int i = firstShot; i <= lastShot; ++i)
                        captureList.push_back(i);
                for (int i : captureList) {
                    if (i == 59) {
                        hud.drawStartup(width, height, 4, 3.8);
                        checkGL("startup");
                        capture("shot59", width, height);
                        continue;
                    }
                    bool home = i == 66 || i == 67 || (i >= 367 && i <= 375);
                    auto g = scene(home                     ? 7
                                   : i == 383               ? 280
                                   : i == 384               ? 266
                                   : i == 385               ? 94
                                   : (i >= 386 && i <= 393) ? (i == 390   ? 68
                                                               : i == 391 ? 52
                                                                          : 352)
                                                            : i);
                    if (i >= 394 && i <= 399) {
                        g = scene(285);
                        g.panShip += (i - 394) * 1.01;
                        g.tiltShip = i == 398 ? .81 : i == 399 ? -.54 : 0.;
                        g.zoomShip = .85;
                    }
                    Display ui;
                    Pilot opening;
                    if (home) {
                        ui.uiTime = i == 66 ? 0. : i == 67 ? 19.2 : (i - 367) * 16.85;
                        opening = shoreView(g, ui.uiTime, double(width) / height);
                        if (i >= 367) {
                            ui.titleItem = (i - 367) % int(ui.startKeys.size());
                            ui.keyFocus = true;
                        }
                    }
                    ui.hidden = clean;
                    ui.glance = instrumentShot;
                    ui.plot.open = i >= 799 && i <= 805;
                    ui.plot.zoom = i == 802 ? 5.4 : i == 805 ? 14. : i == 800 ? 20. : 1.;
                    ui.plot.tilt = i == 804 ? .11 : .58;
                    if (g.factory) {
                        ui.table.select(i == 460 ? 4 : g.stage);
                        if (i == 459)
                            ui.table.boost = true;
                    }
                    if (i == 255)
                        ui.deck.bank = 1;
                    if (i == 265)
                        ui.deck.bank = 2;
                    ui.paused = i == 10 || (i >= 376 && i <= 382) || i == 1693;
                    ui.exploring = ui.hasExploration = i == 1693;
                    if (i == 1693) {
                        ui.trial = true;
                        ui.title = false;
                        g.freeDrive = true;
                    }
                    if (i >= 376 && i <= 382) {
                        ui.guide = std::min(5, i - 376);
                        ui.reset = i == 382;
                    }
                    if (i >= 439 && i <= 444) {
                        ui.trial = ui.lunarPractice = true;
                        if (i == 444) {
                            ui.guide = 6;
                            ui.paused = true;
                        }
                    }
                    if (i >= 461 && i <= 463) {
                        ui.guide = 7;
                        ui.paused = true;
                        if (i > 461) {
                            PadFrame f;
                            f.mapped = i == 462;
                            f.size = f.mapped ? 6 : 8;
                            f.axes = {.15, -.64, .51, -.04, -1., -1., .21, .39};
                            auto& s = ui.stick;
                            s.label = f.mapped ? "Test Controller  /  USB" : "Test RC  /  8 CH";
                            s.sample(f);
                            if (f.mapped)
                                s.enabled = true;
                            else
                                s.calibrate();
                        }
                    }
                    ui.title = home;
                    if ((i >= 691 && i < 721) || (i >= 900 && i < 910)) {
                        ui.title = ui.practiceOpen = i >= 900 ? i < 905 : i < 706;
                        ui.keyFocus = true;
                        ui.exercise = i >= 900 ? int(Exercise::Boulevard) + (i - 900) % 5 : (i - 691) % 15;
                        g = Game{};
                        startExercise(g, Exercise(ui.exercise));
                        if (!ui.title)
                            ui.trial = true;
                    }
                    if (i >= 928 && i < 938) {
                        ui.title = ui.practiceOpen = i < 933;
                        ui.keyFocus = true;
                        ui.exercise = int(Exercise::Prairie) + (i - 928) % 5;
                        g = Game{};
                        startExercise(g, Exercise(ui.exercise));
                        ui.trial = !ui.title;
                    }
                    ui.hasSave = i == 67;
                    ui.map = i == 11 || (i >= 39 && i <= 55) || (i >= 68 && i <= 80 && i != 70) ||
                             (i >= 89 && i <= 92);
                    ui.lunar = i == 68 || i == 69;
                    if (i == 352 || i == 353) {
                        ui.map = ui.gatePlot = true;
                        ui.orbitScale = i == 353 ? 2 : 0;
                    }
                    ui.resetView(g);
                    ui.alternate = i == 40 || i == 42 || i == 43 || i == 46 || i == 47;
                    if (i == 140 || i == 141 || i == 154 || i == 155) {
                        ui.map = true;
                        ui.alternate = i == 141 || i == 155;
                        ui.resetView(g);
                        if (i >= 154) {
                            ui.pointAway = true;
                            ui.angle = 86.925 * pi / 180.;
                            ui.incline = 27.989 * pi / 180.;
                        }
                    }
                    ui.detail = (i >= 48 && i <= 51) || i == 69 || (i >= 71 && i <= 78);
                    if (ui.detail)
                        ui.resetView(g);
                    if (i >= 89 && i <= 91)
                        ui.orbitScale = i == 89 ? 1 : 2;
                    if (i == 91)
                        ui.zoom = 3.;
                    if (i >= 386 && i <= 393) {
                        ui.map = true;
                        ui.lunar = i == 390;
                        ui.trial = true;
                        ui.orbitScale = i == 388 ? 2 : i == 389 ? 1 : 0;
                        ui.gatePlot = i == 386 || i == 392;
                        if (i == 389)
                            g.targetBody(3);
                        if (i == 393)
                            g.targetBody(5);
                        ui.resetView(g);
                        ui.epochFraction = i >= 392 ? 0. : i == 386 ? .24 : .733;
                        if (i == 387) {
                            ui.angle = 1.87;
                            ui.incline = .36;
                        }
                    }
                    if (i >= 1682 && i <= 1686) {
                        ui.map = ui.trial = true;
                        ui.resetView(g);
                        int k = i - 1682;
                        ui.gatePlot = i == 1682;
                        g.targetBody(i == 1682 ? 6 : i - 1683);
                        ui.angle = .22 + 1.13 * k;
                        ui.incline = i == 1683 ? -.041 : k * .217;
                        ui.epochFraction = i == 1682 ? 0. : .189 * k;
                        ui.pointerX = .62;
                        ui.pointerY = .41;
                    }
                    if (i == 77)
                        ui.incline = -.49;
                    if (i == 78)
                        ui.angle = 2.51;
                    if (i == 79 || i == 80) {
                        ui.forecast = true;
                        ui.fraction = i == 79 ? .48 : .904;
                    }
                    if (i == 42)
                        ui.star = 32131;
                    if (i == 53) {
                        ui.flatMap = true;
                        ui.resetView(g);
                    }
                    if (i == 55) {
                        ui.alternate = true;
                        ui.search = true;
                        ui.query = "Vega";
                        ui.star = 32131;
                        ui.zoom = 1.5;
                    }
                    if ((i >= 108 && i <= 110) || i == 113 || i == 121 || i == 123) {
                        auto& p = ui.printer;
                        p.begin(g);
                        if (i == 108)
                            p.select(g, Rover);
                        if (i == 109 || i == 123) {
                            Importer importer;
                            auto result =
                                importer.read(testDesign.empty() ? base / "data" / "designs" / "Saddle.obj"
                                                                 : fs::u8path(testDesign),
                                              base);
                            if (!result.design.valid())
                                throw std::runtime_error("Test design import");
                            p.imported(g, std::move(result.design));
                            if (i == 123) {
                                g.print(p.order);
                                p.active = false;
                                g.body.pitch = -.56;
                            }
                        }
                        if (i == 110) {
                            p.select(g, Collector);
                            p.action(g, fitChoice + Roof);
                        }
                        if (i == 113)
                            p.select(g, 0, scanEV);
                        if (i == 121)
                            p.select(g, 0, 2);
                    }
                    if (i >= 640 && i <= 646) {
                        auto& p = ui.printer;
                        p.begin(g);
                        p.select(g, i == 640 || i == 644 ? Float : i == 641 || i == 642 ? Collector : Girder);
                        p.action(g, fitChoice + (i == 640   ? Port
                                                 : i == 641 ? Roof
                                                 : i == 642 ? Tail
                                                            : Starboard));
                        p.order.parent = 1;
                        if (i >= 645) {
                            Importer importer;
                            auto result = importer.read(base / "data" / "designs" / "Saddle.obj", base);
                            if (!result.design.valid())
                                throw std::runtime_error("CAD flotation");
                            p.imported(g, std::move(result.design));
                            p.action(g, fitChoice + (i == 645 ? Port : Starboard));
                            p.order.feed = Feed::Steel;
                            p.order.scale = 2.1;
                        }
                        if (i == 643)
                            p.order.scale = 1.35;
                        p.spin = i == 646 ? -1.05 : 1.05;
                        p.tilt = .256;
                        p.dirty = true;
                    }
                    if (i == 628 || i == 629) {
                        ui.trial = true;
                        ui.printer.begin(g);
                        ui.printer.select(g, JetPod);
                        ui.printer.spin = .65;
                    }
                    if (i >= 529 && i <= 537) {
                        ui.printer.begin(g);
                        if (i == 537)
                            ui.printer.select(g, Collector);
                        else
                            ui.printer.select(g, 0, scanDonor - i + 529);
                    }
                    if (i >= 556 && i <= 562) {
                        ui.printer.begin(g);
                        ui.printer.select(g, 0, scanDonor - (i - 556 + 8));
                    }
                    if (i == 528) {
                        ui.printer.begin(g);
                        ui.printer.select(g, 0, scanDonor - 1);
                    }
                    if (i >= 488 && i <= 495) {
                        ui.map = true;
                        ui.resetView(g);
                        int k = (i - 488) % 4;
                        ui.zoom = k == 0 ? 1.44 : k == 1 ? 2.205 : k == 2 ? 2.663 : 1.62;
                        if (k == 3)
                            ui.alternate = true;
                    }
                    if (i >= 98 && i <= 107) {
                        ui.map = true;
                        ui.resetView(g);
                        if (i >= 103)
                            ui.zoom = i == 103 ? 1.8 : i == 104 ? 2.17 : i == 105 ? 2.7 : 2.42;
                    }
                    if (i == 188 || i == 189 || i == 190 || i == 193 || i == 194 || i == 195) {
                        if (i == 194)
                            ui.transferHeight = 8629.;
                        ui.beginPlan(g, true);
                        if (i == 189 || i == 190 || i == 193)
                            ui.planAction(g, GLFW_KEY_G);
                        if (i == 190) {
                            ui.trackMag = 1.71;
                            ui.trackLon = 2.2;
                            ui.trackLat = .48;
                        }
                        if (i == 193)
                            ui.planAction(g, GLFW_KEY_4);
                        if (i == 195)
                            ui.planAction(g, GLFW_KEY_3);
                    }
                    if (i >= 778 && i <= 783) {
                        ui.hangar.begin(g);
                        ui.hangar.open = i == 781;
                        if (i >= 781) {
                            ui.hangar.spin = .63;
                            ui.hangar.tilt = .71;
                        }
                    }
                    if (i >= 326 && i <= 330) {
                        auto& b = ui.hangar;
                        b.begin(g);
                        b.kit = i == 326 || i == 328 ? Loadout{{1, 1, 1, 1, 1}} : Loadout{{2, 2, 2, 2, 2}};
                        b.choose(i == 326 ? 0 : i == 327 ? 2 : i == 328 ? 4 : i == 329 ? 3 : 1);
                        b.update(g);
                    }
                    if (i == 320)
                        ui.curve.begin(g);
                    if (i >= 383 && i <= 385) {
                        ui.beginPlan(g, i == 385);
                        if (i != 385)
                            ui.planAction(g, i == 383 ? GLFW_KEY_6 : GLFW_KEY_5);
                        double d = std::min(height / 720., width / 1160.);
                        ui.pointerX = (47. * d + (width - 412. * d) * .628) / width;
                        ui.pointerY = 1. - 54. * d / height;
                    }
                    if (i == 280) {
                        ui.beginPlan(g, false);
                        ui.planAction(g, GLFW_KEY_6);
                    }
                    if (i == 266 || i == 267 || i == 271 || i == 272 || i == 273) {
                        ui.beginPlan(g, false);
                        if (i != 271 && i != 273)
                            ui.planAction(g, GLFW_KEY_5);
                        if (i == 267) {
                            ui.angle = .243;
                            ui.incline = .985;
                            ui.node = 0;
                        }
                    }
                    if (i >= 93 && i <= 95) {
                        ui.beginPlan(g, i == 93);
                        if (i == 94)
                            ui.planAction(g, GLFW_KEY_3);
                        if (i == 95)
                            ui.planAction(g, GLFW_KEY_4);
                    }
                    if (i >= 354 && i <= 365)
                        ui.hidden = true;
                    if (i >= 1776 && i <= 1786 && i != 1785) {
                        ui.map = true;
                        ui.surveying = i < 1779;
                        ui.resetView(g);
                        if (i >= 1781 && i <= 1784)
                            ui.zoom = i == 1781 ? 1.42 : i == 1782 ? 2.2 : i == 1783 ? 3.08 : 4.12;
                        if (i == 1786)
                            ui.beginPlan(g, false);
                    }
                    if (i >= 431 && i <= 438) {
                        ui.map = true;
                        ui.resetView(g);
                        if (i > 434)
                            ui.zoom = i == 435 ? 1.51 : i == 436 ? 2.36 : i == 437 ? 3.24 : 4.11;
                    }
                    if (i >= 678 && i <= 686) {
                        ui.map = true;
                        ui.resetView(g);
                        if (i == 685)
                            ui.incline = 1.1;
                    }
                    if (i >= 1845 && i <= 1849) {
                        ui.title = ui.practiceOpen = ui.roaming = ui.flatMap = ui.alternate = ui.search = false;
                        ui.trial = true;
                        ui.driver = {};
                        ui.scout = {};
                        ui.streetPick = false;
                        ui.map = i <= 1846;
                        ui.resetView(g);
                        V pin = g.car.pos + forward(g.car.yaw + (i == 1845   ? pi
                                                                 : i == 1848 ? pi * .25
                                                                             : 0.)) *
                                                (i == 1845 ? 254. : 110.);
                        ui.road = Departure(g).acrossCountry(pin);
                        if (!ui.road.active())
                            throw std::runtime_error("Missing off-road map fixture");
                        if (ui.map) {
                            ui.zoom = 2.74;
                            ui.frameRoute(g);
                        } else {
                            if (!ui.driver.engage(g, ui.road))
                                throw std::runtime_error("Off-road departure");
                            for (int k = 0; k < (i == 1848 ? 132 : 1067); ++k)
                                g.step(ui.driver.update(g, ui.road));
                        }
                    }
                    if (i >= 2181 && i <= 2188) {
                        ui.title = ui.roaming = ui.practiceOpen = ui.search = ui.flatMap = ui.alternate = false;
                        ui.exploring = ui.trial = ui.map = true;
                        ui.driver = {};
                        ui.scout = {};
                        ui.road = {};
                        ui.streetPick = false;
                        ui.resetView(g);
                        ui.flatMap = i == 2186;
                        ui.movePending = i == 2187;
                        ui.pointAway = i != 2188;
                        Geo p = i == 2183 || i == 2184 ? Geo{-2.7, .05}
                                                       : townSites()[matchPlace("Shanghai").at(0)].location;
                        if (ui.pointAway) {
                            ui.angle = p.lon;
                            ui.incline = p.lat;
                        }
                        ui.zoom = (i == 2181 || i == 2186) ? 1. : 2.85;
                        ui.moveIssue = i == 2183 ? "无安全落车点    V 前往上空" : nullptr;
                        ui.moveFailed = ui.uiTime;
                    }
                    if (i >= 1687 && i <= 1692) {
                        ui.title = ui.roaming = ui.practiceOpen = ui.search = ui.flatMap = ui.alternate = false;
                        ui.trial = ui.map = true;
                        ui.driver = {};
                        ui.streetPick = false;
                        ui.road = {};
                        ui.resetView(g);
                        ui.zoom = 2.85;
                        V face = forward(g.car.yaw);
                        V target = i == 1691 ? V{112., 0., 39.}
                                             : g.car.pos + face * (i == 1690 ? 81. : 178.) +
                                                   forward(g.car.yaw + pi * .5) * (i == 1690 ? 15. : 103.);
                        if (i == 1692) {
                            ui.alternate = true;
                            ui.zoom = 2.33;
                        } else {
                            ui.road = pinStreet(g.car.pos, face, target);
                            ui.frameRoute(g);
                        }
                    }
                    if (i >= 1564 && i <= 1578) {
                        ui.title = ui.practiceOpen = i >= 1569 && i <= 1573;
                        ui.trial = !ui.title;
                        ui.exercise = int(Exercise::AvenueDay) + (i - 1564) % 5;
                        ui.keyFocus = true;
                        ui.map = i >= 1574;
                        ui.roaming = ui.search = ui.flatMap = ui.alternate = false;
                        ui.driver = {};
                        ui.streetPick = false;
                        ui.road = {};
                        if (ui.map) {
                            ui.resetView(g);
                            ui.zoom = 2.85;
                            if (i == 1576)
                                ui.road = planRoad(g.car.pos, forward(g.car.yaw), {}, true);
                        }
                    }
                    if (i >= 1482 && i <= 1491) {
                        ui.title = ui.practiceOpen = i >= 1487;
                        ui.trial = !ui.title;
                        ui.exercise = int(Exercise::RangeWalk) + (i - 1482) % 5;
                        ui.keyFocus = true;
                        ui.map = ui.roaming = ui.search = false;
                    }
                    if (i >= 1462 && i <= 1481) {
                        // Surface fan, geometric terminator, then the same
                        // physical direction in parking orbit and deep cruise.
                        ui.title = ui.map = ui.roaming = ui.search = false;
                        ui.trial = true;
                        ui.hidden = true;
                        g = scene(i < 1470 || i >= 1476 ? 14 : 7);
                        int side = g.system;
                        double period = bodies[tide::home(side)].periodDays * 86400.;
                        g.earth = period * ((i == 1464 || i == 1472 || i == 1477 || i == 1479)   ? .25
                                            : (i == 1465 || i == 1473 || i == 1480 || i == 1481) ? .50
                                                                                                 : 0.);
                        g.proper = g.earth / g.ratio();
                        V look = lightSource(side);
                        if (i < 1476) {
                            V q = g.body.pos;
                            if (i == 1466 || i == 1467 || i == 1468 || i == 1469)
                                q = g.mapPoint({i == 1466   ? pi * .5
                                                : i == 1467 ? pi
                                                : i == 1468 ? -pi * .5
                                                            : -.17,
                                                0.});
                            if (side == 1)
                                q = {2., 0., 8.};
                            q.y = g.floorAt(q);
                            g.mode = Mode::Drone;
                            bool back = i == 1463 || i == 1464 || i == 1465 || i == 1467 || i == 1471 ||
                                        i == 1472 || i == 1473 || i == 1474;
                            g.drone = {q + V(0.,
                                             i == 1466                ? 180.
                                             : i == 1462 || i == 1469 ? 126.
                                             : side == 1              ? 35.
                                                                      : 15.,
                                             0.),
                                       wrap(azimuth(look) + (back ? pi : 0.)),
                                       i == 1474   ? 1.26
                                       : back      ? .495
                                       : i == 1466 ? 1.12
                                       : i == 1475 ? .32
                                                   : .177};
                        } else {
                            double t = g.earth;
                            if (i >= 1478 && i < 1480) {
                                const Star& star = cat.stars[cat.lookup("71456")];
                                look = remoteFrame(side, t).local(
                                    unit(V(star.x, star.z, star.y) -
                                         V(tide::origin[side].x, tide::origin[side].z, tide::origin[side].y)));
                            } else if (i >= 1480)
                                look = unit({.74, .68, -.15});
                            g.board();
                            g.phase = Phase::Space;
                            g.ship = {core + look * (radius + 130.), azimuth(look), asin(look.y)};
                            g.setParking();
                            g.external = false;
                            g.flight.attitude = Quaternion::view(g.ship.yaw, g.ship.pitch);
                            if (i == 1481)
                                g.startCruise();
                        }
                        g.toastTime = 0.;
                    }
                    if (i >= 1452 && i <= 1461) {
                        g = Game{};
                        ui.title = ui.map = ui.roaming = ui.search = false;
                        ui.trial = true;
                        g.stage = 5;
                        int id = i == 1455 || i == 1457 ? 4 : i == 1459 ? 5 : 1;
                        const V deck = spaceport(id).deck;
                        if (!g.expedition(spaceport(id).place))
                            throw std::runtime_error("apron");
                        if (i == 1453 || i == 1457) {
                            g.body.pos = {deck.x + 32., g.pad().y, deck.z + 8.5};
                            g.body.yaw = azimuth(V(-32., 0., -12.));
                            g.body.pitch = .34;
                        } else if (i == 1454 || i == 1455 || i == 1456 || i == 1459) {
                            auto offset = i == 1456 ? V(43., .7, 48.) : V(76., 35., 83.);
                            auto at = i == 1456 ? V(44., -1., 11.) : V(16., 17., 0.);
                            V dir = unit(at - offset);
                            g.mode = Mode::Drone;
                            g.drone = {deck + offset, azimuth(dir), asin(dir.y)};
                            ui.hidden = true;
                        } else if (i == 1458 || i >= 1460) {
                            ui.resetView(g);
                            ui.map = ui.pointAway = true;
                            ui.alternate = i == 1460;
                            ui.flatMap = i == 1461;
                            ui.zoom = i == 1460 ? 1.94 : i == 1461 ? 1.54 : 1.19;
                            ui.angle = spaceport(id).place.lon;
                            ui.incline = spaceport(id).place.lat;
                        }
                    }
                    if (i >= 1439 && i <= 1451) {
                        g = Game{};
                        ui.title = ui.map = ui.roaming = ui.search = false;
                        ui.trial = true;
                        g.stage = 5;
                        g.chooseRange(i == 1450 ? 3 : i == 1451 ? 5 : 1);
                        g.startLaunch(true);
                        if (i < 1450) {
                            // The same time of day and site from deck to space.
                            g.fireStage();
                            int ticks[] = {51, 663, 1219, 1480, 1804, 2804, 4600, 7200, 10512, 15628, 22131};
                            for (int j = 0; j < ticks[i - 1439]; ++j)
                                g.step({});
                        } else {
                            ui.plot.open = true;
                            ui.plot.zoom = 1.;
                        }
                    }
                    if (i >= 1424 && i <= 1438) {
                        g = Game{};
                        ui.title = ui.map = ui.roaming = ui.search = false;
                        ui.trial = true;
                        g.body.pos = pads[0] + V(0, 0, 3.37);
                        g.stage = 5;
                        int id = (i - 1424) % 5 + 1;
                        g.chooseRange(id);
                        ui.resetView(g);
                        if (i >= 1434) {
                            ui.map = true;
                            ui.pointAway = true;
                            ui.zoom = i == 1438 ? 2.15 : 1.19;
                            ui.angle = spaceport(id).place.lon;
                            ui.incline = spaceport(id).place.lat;
                        } else {
                            g.startLaunch(i >= 1429);
                            if (i >= 1429) {
                                g.fireStage();
                                int ticks[] = {1083, 2814, 5611, 15321, 21803};
                                for (int j = 0; j < ticks[i - 1429]; ++j)
                                    g.step({});
                            }
                        }
                    }
                    if (i >= 1628 && i <= 1634) {
                        g = Game{};
                        startExercise(g, Exercise::Skiff);
                        ui.trial = true;
                        ui.resetView(g);
                        ui.zoom = i == 1630 ? 2.81 : 2.78;
                        V goal = g.active().pos + forward(g.active().yaw + .72) * 140.;
                        if (i == 1629)
                            goal = {ShuttleBoat::berthX, -2., -10.};
                        if (i == 1630)
                            goal = {-23., -2., ShuttleBoat::dockZ};
                        ui.map = i <= 1631;
                        if (i >= 1631) {
                            if (auto* reason = ui.scout.engage(g, goal))
                                throw std::runtime_error(reason);
                            int ticks[] = {3050, 3050, 4000, 5500};
                            for (int j = 0; j < ticks[i - 1631]; ++j)
                                g.step(ui.scout.update(g));
                            g.panSurface = -.26;
                            g.tiltSurface = -.32;
                            g.distanceFactor = 1.43;
                        }
                        if (ui.map) {
                            ui.pointAway = true;
                            auto geo = g.mapGeo(goal);
                            ui.angle = geo.lon;
                            ui.incline = geo.lat;
                        }
                    }
                    if (i >= 1414 && i <= 1423) {
                        g = Game{};
                        ui.title = ui.map = ui.roaming = ui.search = false;
                        ui.trial = true;
                        ui.driver.release();
                        ui.scout.release();
                        ui.streetPick = false;
                        ui.road = {};
                        bool water = i >= 1420;
                        if (water)
                            startExercise(g, Exercise::Skiff);
                        else if (i < 1417)
                            startExercise(g, Exercise::Quad);
                        else {
                            StreetTour t;
                            t.select(matchPlace("Shanghai").at(0), 24);
                            t.start(g);
                            g.command(Command::Drone);
                            g.thirdPerson = true;
                        }
                        ui.alternate = ui.flatMap = false;
                        ui.resetView(g);
                        ui.zoom = water ? 2.81 : 2.68;
                        V goal =
                            g.active().pos + forward(g.active().yaw + (water ? .55 : 0.)) * (water      ? 140.
                                                                                             : i < 1417 ? 280.
                                                                                                        : 368.);
                        ui.map = i == 1414 || i == 1417 || i == 1420 || i == 1423;
                        if (ui.map) {
                            ui.pointAway = true;
                            auto pick = g.mapGeo(goal);
                            ui.angle = pick.lon;
                            ui.incline = pick.lat;
                        }
                        if (!ui.map || i == 1423) {
                            if (auto err = ui.scout.engage(g, goal))
                                throw std::runtime_error(err);
                            int ticks[] = {0, 438, 1750, 0, 882, 2175, 0, 1232, 2820, 1380};
                            for (int j = 0; j < ticks[i - 1414]; ++j)
                                g.step(ui.scout.update(g));
                            if (!water)
                                g.tiltSurface = -.29;
                        }
                    }
                    if (i >= 1404 && i <= 1413) {
                        g = Game{};
                        ui.title = ui.map = ui.roaming = ui.search = false;
                        ui.driver.release();
                        ui.streetPick = false;
                        ui.road = {};
                        ui.trial = true;
                        int tickCount[] = {0, 0, 0, 612, 1368, 2034, 3168, 780, 2070, 3650};
                        StreetTour tour;
                        tour.select(matchPlace(i < 1411 ? "Shanghai" : "Tokyo").at(0), 27);
                        tour.ride = StreetTour::Drive;
                        tour.start(g);
                        g.thirdPerson = true;
                        ui.resetView(g);
                        ui.zoom = 2.079;
                        ui.map = i < 1407;
                        if (i > 1404) {
                            auto goal = townSites()[tour.nearbyGoals().at(0)].pos;
                            ui.road = planRoad(g.car.pos, forward(g.car.yaw), goal, false);
                            if (i == 1406)
                                ui.frameRoute(g);
                            if (i >= 1407) {
                                ui.driver.engage(g, ui.road);
                                for (int j = 0; j < tickCount[i - 1404]; j++)
                                    g.step(ui.driver.update(g, ui.road));
                            }
                        }
                    }
                    if (i >= 938 && i <= 942) {
                        g = Game{};
                        startExercise(g, Exercise::Boulevard);
                        ui.map = i == 939 || i == 940;
                        ui.resetView(g);
                        ui.zoom = i == 939 ? 2.079 : 2.243;
                        ui.road =
                            planRoad(g.car.pos, forward(g.car.yaw), district(1, -1).p, i == 938 || i == 939);
                        if (ui.road.active() && i >= 941) {
                            const auto& road = ui.road;
                            double s =
                                road.turns.empty() ? 130. : std::max(0., road.turns.front().offset - 74.);
                            g.car.pos = road.sample(s);
                            g.car.yaw = azimuth(road.sample(s + 4.) - g.car.pos);
                            g.car.pos += right(g.car.yaw) * (i == 942 ? 30. : 2.);
                            g.car.pos.y = g.floorAt(g.car.pos);
                            g.velocity = 14.;
                        }
                    }
                    if (i == 1136 || i == 1137) {
                        g = Game{};
                        g.stage = 5;
                        g.mode = Mode::Car;
                        if (i == 1137)
                            g.car = {{161.5, 0., 181.}, 0.};
                        g.toastTime = 0.;
                        ui.title = ui.practiceOpen = ui.trial = false;
                        ui.map = true;
                        ui.resetView(g);
                        ui.road = planRoad(g.car.pos, forward(g.car.yaw), Esplanade::cargo(), false);
                        if (!ui.road.active())
                            throw std::runtime_error("No road to western berth");
                        ui.pointAway = true;
                        auto geo = g.mapGeo(i == 1136 ? V{-69., 0., -59.} : V{0., 0., 27.});
                        ui.angle = geo.lon;
                        ui.incline = geo.lat;
                        ui.zoom = i == 1136 ? 2.79 : 2.55;
                    }
                    if (i >= 1088 && i <= 1093) {
                        g = Game{};
                        startExercise(g, Exercise::PortRoad);
                        g.toastTime = 0.;
                        ui.title = ui.practiceOpen = false;
                        ui.exercise = int(Exercise::PortRoad);
                        ui.trial = true;
                        const int ports[] = {952, 952, 972, 523, 1051, 952};
                        auto b = std::find_if(berths().begin(), berths().end(),
                                              [&](const Berth& x) { return x.port == ports[i - 1088]; });
                        if (b == berths().end())
                            throw std::runtime_error("Missing harbour route");
                        V start = b->start;
                        auto way = planRoad(start, unit(b->along), {}, true);
                        if (!way.active())
                            throw std::runtime_error("No town access");
                        bool inbound = i == 1091 || i == 1089;
                        double d = std::min(
                            i == 1093 ? way.turns.empty() ? 36. : std::max(.0, way.turns.front().offset - 43.)
                            : inbound ? 678.
                                      : 4.,
                            way.lengths.back() - 10.);
                        V p = way.sample(d);
                        double yaw = azimuth(way.sample(d + 4.) - p) + (inbound ? pi : 0.);
                        g.car = {p + right(yaw) * 1.36, yaw};
                        g.car.pos.y = g.floorAt(g.car.pos);
                        g.body = g.car;
                        g.traffic = Traffic{};
                        g.traffic.neighbourhood(0., g.earth, g.active().pos, g.body.pos, g.car.pos, {},
                                                g.car.yaw, {});
                        ui.map = i != 1093;
                        ui.resetView(g);
                        ui.road = inbound ? planRoad(g.car.pos, forward(yaw), b->start, false) : way;
                        if (!ui.road.active())
                            throw std::runtime_error("Missing terminal");
                        if (ui.map) {
                            V mid = way.sample(i == 1088 ? 1827. : inbound ? 305. : 85.);
                            ui.pointAway = true;
                            auto geo = g.mapGeo(mid);
                            ui.angle = geo.lon;
                            ui.incline = geo.lat;
                            ui.zoom = i == 1088 ? 2.22 : i == 1092 ? 2.74 : 2.52;
                        }
                    }
                    if (i >= 1073 && i <= 1087) {
                        ui.title = ui.practiceOpen = i >= 1078 && i < 1083;
                        ui.keyFocus = true;
                        ui.exercise = int(Exercise::DockFlight) + (i - 1073) % 5;
                        ui.trial = !ui.title;
                        ui.map = i >= 1083;
                        ui.resetView(g);
                        if (ui.map)
                            ui.zoom = 2.72;
                    }
                    if (i >= 1033 && i < 1043) {
                        g = Game{};
                        ui.title = ui.practiceOpen = i >= 1038;
                        ui.keyFocus = true;
                        ui.exercise = int(Exercise::Causeway) + (i - 1033) % 5;
                        startExercise(g, Exercise(ui.exercise));
                        ui.trial = !ui.title;
                        ui.resetView(g);
                        g.toastTime = 0.;
                    }
                    if (i >= 1207 && i <= 1226) {
                        ui.exercise = int(Exercise::Lakes) + (i - 1207) % 5;
                        ui.map = i >= 1217 && i <= 1221;
                        ui.title = ui.practiceOpen = i >= 1212 && i <= 1216;
                        ui.trial = !ui.title;
                        ui.keyFocus = true;
                        ui.resetView(g);
                        if (!ui.title && i < 1222) {
                            V goal;
                            g = Game{};
                            startExercise(g, Exercise(ui.exercise), 0, &goal);
                            g.toastTime = 0.;
                            ui.road = planRoad(g.car.pos, forward(g.car.yaw), goal, false);
                            if (!ui.road.active())
                                throw std::runtime_error("no long-drive start");
                            if (ui.map)
                                ui.frameRoute(g);
                        }
                    }
                    if ((i >= 1201 && i <= 1206) || (i >= 1235 && i <= 1240)) {
                        static constexpr Exercise starts[]{
                            Exercise::Drive,     Exercise::Bends,      Exercise::PortRoad, Exercise::Crossroads,
                            Exercise::Esplanade, Exercise::Drive,      Exercise::Bends,    Exercise::Crossroads,
                            Exercise::Esplanade, Exercise::FirstLight, Exercise::Polders,  Exercise::Lakes};
                        static constexpr const char* towns[]{"Nanjing", "Suzhou",      "Hangzhou", "Yokohama",
                                                             "Setubal", "Shanghai",    "Beijing",  "Osaka",
                                                             "Madrid",  "Los Angeles", "Berlin",   "Guangzhou"};
                        int pair = i >= 1235 ? i - 1235 + 6 : i - 1201;
                        g = Game{};
                        startExercise(g, starts[pair]);
                        g.toastTime = 0.;
                        ui.map = ui.trial = true;
                        ui.exercise = int(starts[pair]);
                        ui.resetView(g);
                        auto found = matchPlace(towns[pair]);
                        if (found.empty())
                            throw std::runtime_error("no city");
                        const auto target = groundPoint(townSites()[found.front()].location);
                        ui.road = planRoad(g.car.pos, forward(g.car.yaw), target, false);
                        if (!ui.road.active())
                            throw std::runtime_error("no route");
                        ui.frameRoute(g);
                    }
                    if (isStreetMap(i))
                        streetMapView(ui, g, i);
                    tourScene(ui, g, i);
                    if (i >= 1879 && i <= 1890) {
                        ui.exercise = int(Exercise::RainDrive) + (i - 1879) % 5;
                        ui.title = ui.practiceOpen = i >= 1884 && i <= 1888;
                        ui.trial = !ui.title;
                    }
                    if (i >= 2165 && i <= 2180) {
                        ui.driveLidar = true;
                        if (i == 2171 || i == 2172) {
                            ui.road = projectedTrip(g, 1983);
                            ui.glance = true;
                        }
                    }
                    if (i >= 1994 && i <= 1999) {
                        if (!ui.driver.adjustPace(g, 1))
                            throw std::runtime_error("Pace not engaged");
                        ui.driver.setKph = i == 1997 ? 90 : 45;
                        Control c;
                        c.move = i == 1996;
                        ui.driver.update(g, ui.road, c);
                        if (i == 1998)
                            ui.road = projectedTrip(g, 1983);
                    }
                    if (i >= 1983 && i <= 1993) {
                        ui.road = projectedTrip(g, i);
                        if (!ui.road.active())
                            throw std::runtime_error("Missing projected road");
                        ui.glance = true;
                    }
                    if (i >= 1859 && i <= 1866) {
                        ui.road = garageCruise(g);
                        if (!ui.road.active())
                            ui.road = planRoad(g.car.pos, forward(g.car.yaw), g.car.pos, true);
                        ui.driver.engage(g, ui.road);
                        ui.driver.update(g, ui.road);
                    }
                    if (i >= 1749 && i <= 1755) {
                        ui.exercise = int(Exercise::RelayDrive) + (i - 1749) % 5;
                        ui.trial = i < 1754;
                        ui.title = ui.practiceOpen = !ui.trial;
                        ui.drill.begin(Exercise(ui.exercise), g, ui.road);
                        if (i == 1752)
                            ui.scout.follow(g, {g.traffic.vehicle(3)});
                        if (i == 1753) {
                            g.kit.yaw = 0.;
                            g.kit.distance = 53.;
                            g.kit.tilt = .94;
                        }
                    }
                    if (i >= 1740 && i <= 1748) {
                        ui.title = false;
                        ui.trial = true;
                        View view(g, width, height);
                        ui.wheelMenu.start(g, ui, g.aimVehicle({}, view.pos, view.z));
                        if (i != 1747)
                            ui.wheelMenu.select((i - 1740 + 2) % 8);
                    }
                    if (i >= 1730 && i <= 1739) {
                        ui.title = false;
                        ui.trial = true;
                        View view(g, width, height);
                        auto pick = g.aimVehicle({}, view.pos, view.z);
                        if (i != 1730 && i != 1735) {
                            if (auto err = ui.scout.follow(g, pick))
                                throw std::runtime_error(err);
                            if (i == 1732 || i == 1737)
                                ui.scout.orbit(1.24, -.07);
                            if (i == 1734 || i == 1738)
                                ui.scout.orbit(-2.79, .32);
                            for (int j = 0; j < (i == 1734 || i == 1738 ? 1290 : 882); ++j)
                                g.step(ui.scout.update(g));
                            if (i == 1733)
                                g.kit.mode = FieldKit::Colour;
                            if (i == 1739)
                                g.kit.mode = FieldKit::LowLight;
                        }
                        g.toastTime = 0.;
                    }
                    if (i >= 1657 && i <= 1661) {
                        ui.title = false;
                        ui.trial = true;
                        auto goal = g.car.pos + forward(g.car.yaw + (i == 1661                ? -1.13
                                                                     : i == 1659 || i == 1660 ? 1.72
                                                                                              : .63)) *
                                                    (i == 1661 ? 53. : 138.);
                        if (auto err = ui.scout.engage(g, goal))
                            throw std::runtime_error(err);
                        for (int j = 0; j < 764; ++j)
                            g.step(ui.scout.update(g));
                        ui.map = i == 1657 || i == 1659;
                        if (ui.map) {
                            ui.resetView(g);
                            ui.alternate = !g.onRock();
                            ui.zoom = g.onRock() ? 3.04 : 2.78;
                            V focus = (goal + g.car.pos) * .5;
                            auto q =
                                g.onRock()
                                    ? moonGeo(MoonGround(g.luna.anchor, g.luna.mars).normal(focus.x, focus.z))
                                    : g.mapGeo(focus);
                            ui.angle = q.lon;
                            ui.incline = q.lat;
                            ui.pointAway = true;
                        }
                        g.toastTime = 0.;
                    }
                    if (i >= 1279 && i <= 1284) {
                        ui.title = ui.practiceOpen = false;
                        ui.keyFocus = ui.trial = true;
                        ui.exercise = int(Exercise::Backstreet);
                        ui.map = i >= 1282;
                        ui.resetView(g);
                        if (ui.map)
                            ui.zoom = 2.80;
                    }
                    if (i >= 1241 && i <= 1254) {
                        ui.title = ui.practiceOpen = ui.map = false;
                        ui.keyFocus = ui.trial = true;
                        ui.exercise = int(i >= 1249 ? Exercise::Rooftops : Exercise::Backstreet);
                        ui.resetView(g);
                    }
                    if (i >= 1186 && i <= 1200) {
                        ui.title = ui.practiceOpen = i >= 1191 && i <= 1195;
                        ui.keyFocus = true;
                        ui.exercise = int(Exercise::Arcades) + (i - 1186) % 5;
                        ui.trial = !ui.title;
                        ui.map = i >= 1196;
                        ui.resetView(g);
                        if (ui.map)
                            ui.zoom = 2.62;
                    }
                    if (i >= 975 && i < 990) {
                        g = Game{};
                        ui.title = ui.practiceOpen = i < 980;
                        ui.keyFocus = true;
                        ui.exercise = int(Exercise::Bay) + (i - 975) % 5;
                        startExercise(g, Exercise(ui.exercise));
                        ui.trial = !ui.title;
                        ui.map = i >= 985;
                        ui.resetView(g);
                        if (ui.map)
                            ui.zoom = 2.46;
                    }
                    if (i >= 967 && i <= 974) {
                        ui.map = true;
                        ui.resetView(g);
                        ui.zoom = 2.177;
                    }
                    if (i >= 910 && i <= 915) {
                        g = Game{};
                        startExercise(g, i == 914 ? Exercise::Metropolis : Exercise::Gardens);
                        ui.map = true;
                        ui.resetView(g);
                        ui.search = i == 913;
                        if (ui.search)
                            ui.query = "Shang";
                        ui.zoom = i == 910   ? 2.09
                                  : i == 911 ? 2.438
                                  : i == 912 ? 2.668
                                  : i == 914 ? 2.47
                                  : i == 915 ? 1.33
                                             : 1.;
                        ui.alternate = i == 915;
                    }
                    if (i == 689 || i == 690)
                        ui.hidden = true;
                    ui.perf = false;
                    ui.quality = quality;
                    ui.automatic = false;
                    Adaptive{}.update(r.stats, ui);
                    r.begin();
                    if (g.onRock() || g.flight.martian)
                        r.moonMesh.prepare(true, true, g.nearMars());
                    if (g.onRock() || g.flight.lunar || i == 269)
                        r.lunarTiles.update(!g.onMars(), true);
                    if (g.kit.panorama)
                        for (int step = 0; step < 4 && !r.sensor.frozen(g); ++step)
                            r.draw(g, width, height);
                    if (i >= 2156 && i <= 2164) {
                        Control cmd;
                        cmd.move = 1.;
                        cmd.direct = true;
                        for (int j = 0; j < 312; ++j)
                            g.step(cmd);
                        for (int j = 0; j < 20; ++j) {
                            r.draw(g, width, height);
                            for (int a = 0; a < 2; ++a)
                                g.step(cmd);
                        }
                        g.toastTime = 0.;
                        if (i == 2158)
                            g.kit.hold = true;
                    }
                    if (i >= 1831 && i <= 1837) {
                        Control cmd;
                        cmd.move = 1.;
                        cmd.direct = true;
                        for (int j = 0; j < 25; ++j) {
                            r.draw(g, width, height);
                            for (int a = 0; a < (g.mode == Mode::Drone || i >= 1836 ? 42 : 24); ++a)
                                g.step(cmd);
                        }
                        g.toastTime = 0.;
                        if (i == 1833)
                            g.kit.hold = true;
                    }
                    if (i >= 1730 && i <= 1739) {
                        r.draw(g, width, height);
                        glFinish();
                    }
                    if (i == 1699) {
                        // Verification fixture. Use the same small GPU pick
                        // surface as mouse clicks, waiting only in --shots.
                        for (int j = 0; j < 2; ++j) {
                            g.kit.sample(1101 + j, j ? .686 : .413, j ? .55 : .569);
                            r.draw(g, width, height);
                            glFinish();
                            r.draw(g, width, height);
                        }
                    }
                    if (RearLens::live(g))
                        r.sensor.previous = -1;
                    r.draw(g, width, height, home ? &opening : nullptr);
                    if (RearLens::live(g)) {
                        // Each still is a different world, not consecutive
                        // frames. Only --shots waits for its own reading.
                        glFinish();
                        r.sensor.pump();
                        r.stats.sensor.metres = r.sensor.range;
                        log << "Backing " << i << " range " << r.stats.sensor.metres << " m\n";
                    }
                    if (i >= 2189 && i <= 2197) {
                        ui.title = ui.trial = false;
                        auto& a = ui.garage;
                        a.begin(g);
                        constexpr int models[]{0, 7, 12, 10, 13, 14, 15, 16, 0};
                        a.select(models[i - 2189]);
                        a.adjusting = true;
                        a.control = (i - 2189) % a.controls();
                        if (i != 2197) {
                            auto& map = a.draft[a.selected];
                            map.step = {2, 1, 2, -2};
                            if (a.controls() == 3)
                                map.step[3] = 0;
                            if (i == 2191)
                                map.step = {3, 3, 0, 3};
                            a.edited = true;
                        }
                    }
                    if (i >= 1796 && i <= 1813) {
                        ui.title = false;
                        ui.garage.begin(g);
                        if (i < 1813)
                            ui.garage.select(i - 1796);
                        if (i == 1798 || i == 1801)
                            ui.garage.paint = i == 1798 ? 3 : 6;
                    }
                    if ((i >= 1787 && i <= 1795) || i == 1840 || i == 1842) {
                        ui.title = false;
                        ui.vehicles.open();
                        ui.vehicles.sampleRoad(r, g, width, height, r.stats.vehicle.unit.skin.key);
                        log << "Pick marks " << ui.vehicles.marks.size() << "\n";
                    }
                    hud.synchronous = true;
                    hud.render(g, cat, ui, r.stats, width, height);
                    r.finish();
                    checkGL("frame");
                    capture("shot" + std::to_string(i), width, height);
                    log << i << " visible=" << r.stats.visible << "/" << r.stats.total
                        << " draw calls=" << r.stats.calls << " land=" << r.stats.terrainPatches
                        << " tris=" << r.stats.selectedFaces << '/' << r.stats.fullFaces
                        << " outside=" << r.stats.clippedStreet << " occluded=" << r.stats.occludedStreet
                        << '\n';
                }
            } else if (bench)
                benchmark(window, r, hud, cat, width, height, frames, quality, noSwap, log, onlyScene, timings,
                          passes);
            else
                play(window, folder, r, hud, cat, directDemo, base);
        }
    } catch (const StartupClosed&) {
        log << "Closed during load\n";
    } catch (const std::exception& e) {
        log << e.what() << '\n';
        glfwTerminate();
#ifdef _WIN32
        if (!test)
            MessageBoxA(nullptr, e.what(), "Universe", MB_OK | MB_ICONERROR);
#endif
        return 1;
    }
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
