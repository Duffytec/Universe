#include "World.h"
#include "Practice.h"
#include <iostream>
#include <chrono>
#include <fstream>
#include <sstream>
#include <set>
#include "Landscape.h"
#include "Quarters.h"
#include "RoofDock.h"
#include "Forecourt.h"
#include "Roads.h"
using namespace tide;
static void check(bool ok, const char* what) {
    if (!ok)
        throw std::runtime_error(what);
}
void rooftopApproach() {
    // Start in the actual Bangkok trial, with the initial heading and
    // attitude. No position, acceleration or attitude edits after spawn.
    Game g;
    startExercise(g, Exercise::Rooftops);
    Control keys;
    double peak = 0., touch = 1.e6;
    for (int i = 0; i < 2350; ++i) {
        keys.move = i < 730;
        keys.lift = i > 220 && i < 2190 ? -1. : 0.;
        g.step(keys);
        peak = std::max(peak, g.quad.impact);
        if (g.quadTouchdown())
            touch = std::min(touch, i * tick);
    }
    V centre;
    check(peak < .17 && touch < 18. && g.quadTouchdown() && !g.quad.stopped, "height control landing");
    check(roofCharger(g.drone.pos, centre) == 50 && flat(g.drone.pos, centre) < .45, "Bangkok pad alignment");
    check(RoofDock::number(roofCharger(g.drone.pos, centre)) == 51, "Bangkok chart and instruments");
    auto battery = g.droneCharge;
    check(battery < 80. && !g.chargingQuad(), "rotors must stop before charging");
    g.switchMotors();
    for (int i = 0; i < 168; ++i)
        g.step({});
    check(g.chargingQuad() && g.droneCharge > battery + 7., "stopped after flare");
    std::cout << "Bangkok 51, contact " << touch << " s at offset " << flat(g.drone.pos, centre)
              << " m, battery " << battery << " to " << g.droneCharge << "\n";
    g.switchMotors();
    keys.lift = 1.;
    for (int i = 0; i < 162; ++i)
        g.step(keys);
    check(!g.chargingQuad() && g.drone.pos.y > centre.y + 5., "manual liftoff from district roof");
}
void roadPicker(bool all) {
    int local = 0, cities = 0;
    for (int i = 0; i < int(townSites().size()); ++i) {
        const auto& place = townSites()[i];
        if (!all && place.name != "Naha" && place.name != "Shanghai" && place.name != "Goteborg")
            continue;
        StreetTour t;
        t.place = i;
        std::array<double, 5> d;
        auto v = t.nearbyGoals(&d);
        check(!v.empty() && v.size() <= 5 && std::set<int>(v.begin(), v.end()).size() == v.size(),
              "road options");
        for (size_t j = 0; j < v.size(); ++j) {
            int k = v[j];
            if (k == StreetTour::localRoad) {
                check(j + 1 == v.size() && !d[j], "local route slot");
                ++local;
            } else
                check(k >= 0 && k != i && k < int(townSites().size()) && d[j] > 0. && (!j || d[j] >= d[j - 1]),
                      "invalid town order");
        }
        ++cities;
    }
    check(cities >= 3 && local > 0, "missing local route");
}
void parkVisits(bool all) {
    unsigned towns = 0, parks = 0;
    for (int id = 0; id < int(townSites().size()); ++id) {
        auto& city = townSites()[id];
        if (city.field < 0 ||
            (!all && city.name != "Shanghai" && city.name != "Chongqing" && city.name != "London"))
            continue;
        ++towns;
        StreetTour t;
        check(t.select(id, 27), "no starting street");
        V old = t.stop.foot;
        if (!t.selectPark(23 + id)) {
            check(t.stop.foot == old && t.park == V{}, "failed park move changed street");
            continue;
        }
        ++parks;
        auto p = t.stop.foot;
        check(t.place == id && t.overhead && flat(p, t.park) < 50. && !cityObstacle(p, .55) &&
                  !fieldObstacle(p, .55) && hardstanding(p, .23),
              "unsafe park");
        Game g;
        t.ride = StreetTour::Drive;
        t.start(g);
        check(g.roadSeat() && g.body.pos == p && g.car.pos.y > 1. && roadSample(g.car.pos).paved() &&
                  streetExit(g.car.pos, 3.88).connected(),
              "park approach");
        V car = g.car.pos;
        if (!all || (parks & 7u) == 0) {
            Control c;
            c.move = 1.;
            for (int k = 0; k < 290; ++k)
                g.step(c);
            check(flat(car, g.car.pos) > 5. && !g.water.contacts && roadSample(g.car.pos).paved(),
                  "park departure");
        }
        Game h;
        t.ride = StreetTour::Fly;
        t.start(h);
        check(h.mode == Mode::Drone && h.body.pos == p && h.car.pos == car &&
                  forward(h.drone.yaw, h.drone.pitch).Dot(unit(t.park - h.drone.pos)) > .99999,
              "park overhead");
    }
    check(parks >= 3 && (!all || parks > 650), "few parks");
    std::cout << parks << " of " << towns << " cities with reachable park entries\n";
}
void checkPasses() {
    int drives = 0;
    for (auto towns : std::vector<std::pair<std::string, std::string>>{{"Stans", "Altdorf"},
                                                                       {"Bozeman", "Cody"},
                                                                       {"Urzhar", "Ayakoz"},
                                                                       {"Turpan", "Korla"},
                                                                       {"Bam", "Zahedan"},
                                                                       {"Santiago Ixcuintla", "Tepic"}}) {
        auto from = matchPlace(towns.first).at(0);
        auto to = matchPlace(towns.second).at(0);
        StreetTour tour;
        check(tour.select(from, 27), "pass departure");
        tour.ride = StreetTour::Drive;
        Game drive;
        tour.start(drive);
        auto end = groundPoint(townSites()[to].location);
        auto way = planRoad(drive.car.pos, forward(drive.car.yaw), end, false);
        check(way.active() && way.lengths.back() < 2. * flat(drive.car.pos, end), "tour detour");
        for (double s = 0; s < way.lengths.back(); s += 11.2) {
            auto at = way.sample(s);
            check(roadSample(at).paved() && !districtObstacle(at, 1.07), "obstructed regional route");
        }
        ++drives;
    }
    std::cout << drives << " route checks from street tour vehicles\n";
}
void tourVisits(bool all) {
    const auto& sites = townSites();
    check(sites.size() >= 7300, "place index");
    auto visit = [&](int id, unsigned seed, bool drive) {
        StreetTour t;
        check(t.select(id, seed) && t.place == id, "unresolved named destination");
        Game walk;
        t.start(walk);
        V p = walk.body.pos, q = walk.car.pos;
        check(walk.mode == Mode::Foot && walk.stage >= 2 && !walk.autoNav && !cityObstacle(p, .71) &&
                  !fieldObstacle(p, .71) && flat(p, q) >= 3.6 && flat(p, sites.at(id).pos) < 4890. &&
                  roadSample(q).paved() && roadSample(q + forward(walk.car.yaw) * 9.).paved() &&
                  !cityObstacle(q, 1.15) && !fieldObstacle(q, 1.15),
              "foot and car placement");
        check(roadSample(q).width != 2.85f || streetExit(q, 3.88).connected(), "isolated departure street");
        if (!drive)
            return;
        t.ride = StreetTour::Fly;
        Game fly;
        t.start(fly);
        check(fly.mode == Mode::Drone && fly.drone.pos.y > q.y + 100. && fly.body.pos == p &&
                  fly.car.pos == q && fly.earth == walk.earth && !fly.autoNav && fly.drone.pitch >= -.35 &&
                  fly.drone.pitch < -.18 && fly.drone.yaw == fly.quad.heading,
              "aerial preview offset");
        fly.step({});
        check(fly.quad.impact < .1, "drone collision on entry");
        t.light = 4;
        t.ride = StreetTour::Drive;
        Game car;
        t.start(car);
        check(car.roadSeat() && car.body.pos == p && car.car.pos == q && !car.autoNav &&
                  car.earth != walk.earth && car.earth == car.proper,
              "driving / light change moved street");
        Control c;
        c.move = 1.;
        for (int n = 0; n < 290; ++n)
            car.step(c);
        if (flat(car.car.pos, q) < 5. || car.water.contacts || !roadSample(car.car.pos).paved()) {
            std::cerr << "tour " << sites[id].name << " id " << id << " seed " << seed << " distance "
                      << flat(car.car.pos, q) << " m\n";
            check(false, "obstructed tour departure");
        }
    };
    for (const char* name : {"Shanghai", "Dispur", "Quito", "Lima", "Paris", "Bangkok", "Cairo", "London",
                             "Suzhou", "Nairobi", "Lisbon", "New York"}) {
        const auto& choices = matchPlace(name);
        check(!choices.empty(), "missing named destination");
        visit(choices.front(), 0x53b8c1u, true);
    }
    StreetTour s;
    for (unsigned i = 0; i < (all ? 724u : 18u); ++i) {
        int last = s.place;
        check(s.select(-1, i) && last != s.place, "random tour repeated");
        auto prev = s.stop.foot;
        check(!s.select(int(sites.size()), i) && s.stop.foot == prev, "failed search lost selection");
        check(s.select(s.place, i + 7059u) && s.stop.foot != prev, "next street repeated");
    }
    if (all)
        for (int id = 0; id < int(sites.size()); ++id)
            visit(id, 3148u + id, id % 41 == 0);
    std::cout << "Named street previews, " << (all ? sites.size() : 12)
              << " places, three modes and ride departures\n";
}
void streetVisits(int count) {
    std::set<std::pair<int, int>> stops;
    int roads = 0, walks = 0;
    for (int j = -4; j < count; ++j) {
        Game g;
        auto e = j < 0 ? Exercise(int(Exercise::Backstreet) + j) : Exercise::Backstreet;
        startExercise(g, e, j < 0 ? 0u : unsigned(j));
        auto p = g.body.pos, q = g.car.pos;
        if (j >= 0) {
            stops.emplace(int(p.x), int(p.z));
            if (std::abs(g.body.pitch + .052) > .000001)
                ++walks;
        }
        if (e == Exercise::Arcades || e == Exercise::Esplanade) {
            const char* city = e == Exercise::Arcades ? "Cairo" : "Lisbon";
            check(regionLabel(p) == placeName(townSites().at(matchPlace(city).at(0))), "shop street label");
        }
        check(roadSample(q).paved() && !districtObstacle(q, 1.063) && !districtObstacle(p, .327) && p.y > .3 &&
                  q.y > .3,
              "occupied street start");
        if (g.traffic.used)
            ++roads;
        if (g.mode == Mode::Drone)
            g.command(Command::Drone);
        if (g.mode != Mode::Car)
            g.command(Command::Car);
        check(g.roadSeat(), "switch to nearby car");
        auto v = g.car.pos;
        Control c;
        c.move = 1.;
        for (int i = 0; i < 330; ++i)
            g.step(c);
        check(flat(g.car.pos, v) > 7. && g.water.contacts == 0 && roadSample(g.car.pos).paved(),
              "obstructed departure");
    }
    check(int(stops.size()) * 10 >= count * 9, "repeated street");
    check(walks >= count / 2 && walks < count, "street visit variety");
    std::cout << walks << " frontage walks, " << count + 4 << " drives, " << stops.size()
              << " distinct random streets, " << roads << " with traffic\n";
}
void countryVisits(int count) {
    std::set<std::pair<int, int>> starts;
    for (int i = -4; i < count; ++i) {
        Game g;
        V goal;
        auto e = i < 0 ? Exercise(int(Exercise::Country) + i) : Exercise::Country;
        startExercise(g, e, i < 0 ? 0u : unsigned(i), &goal);
        const V start = g.car.pos;
        auto plan = planRoad(start, forward(g.car.yaw), goal, false);
        check(g.roadSeat() && !g.autoNav && plan.active() && flat(plan.line.back(), goal) < 2.,
              "country route");
        auto guide = plan.cue(start, forward(g.car.yaw));
        check(!guide.reverse && guide.off < 2.6 && guide.remaining > 310., "wrong departure direction");
        if (i >= 0)
            starts.emplace(int(start.x), int(start.z));
        Control c;
        c.move = 1.;
        for (int j = 0; j < 470; ++j)
            g.step(c);
        check(flat(start, g.car.pos) > 10. && !g.water.contacts && roadSample(g.car.pos).paved(),
              "country departure");
    }
    check(int(starts.size()) * 10 >= 9 * count, "repeated journey");
    std::cout << (count + 4) << " rural departures, " << starts.size() << " distinct random approaches\n";
}
int main(int argc, char** argv) {
    check(argc > 1, "missing path");
    loadLunarStates(argv[1]);
    loadRelief(argv[1]);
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
        case Exercise::Lakes:
        case Exercise::Polders:
        case Exercise::Delta:
        case Exercise::Pass:
        case Exercise::Country:
        case Exercise::Crossroads:
        case Exercise::PortRoad:
        case Exercise::Causeway:
        case Exercise::EastBank:
        case Exercise::Bends:
        case Exercise::FirstLight:
        case Exercise::Boulevard:
        case Exercise::AvenueDay:
        case Exercise::AvenueWest:
        case Exercise::AvenueNight:
        case Exercise::NightStreet: {
            check(g.roadSeat(), "city starter");
            V p = g.car.pos;
            c.move = 1.;
            move(720);
            check(flat(g.car.pos, p) > 14. && g.velocity > 3., "driven in city");
            break;
        }
        case Exercise::Arcades:
        case Exercise::Esplanade:
        case Exercise::Backstreet:
        case Exercise::HarbourWalk:
        case Exercise::Verge:
        case Exercise::Roam:
        case Exercise::ShopWalk:
        case Exercise::Gardens: {
            check(g.mode == Mode::Foot, "street walk");
            c.move = 1.;
            move(84);
            g.command(Command::Car);
            check(g.roadSeat() && flat(g.body.pos, g.car.pos) < 180., "local car");
            break;
        }
        case Exercise::AvenueFlight:
        case Exercise::Rooftops:
        case Exercise::Prairie:
        case Exercise::Forest:
        case Exercise::Dunes:
        case Exercise::Summit:
        case Exercise::Foothills: {
            check(g.mode == Mode::Drone && g.drone.pos.y - g.floorAt(g.drone.pos) >= 53.,
                  "manual survey starts clear of terrain");
            auto pos = g.drone.pos;
            c.move = .3;
            c.turn = .1;
            move(320);
            check(flat(pos, g.drone.pos) > 1. && std::isfinite(g.drone.pos.y), "manual survey pitch");
            g.command(Command::Drone);
            check(g.mode == Mode::Foot && std::abs(g.body.pos.y - g.floorAt(g.body.pos)) < .2,
                  "return beneath survey");
            break;
        }
        case Exercise::DockFlight:
        case Exercise::WorldPorts:
        case Exercise::Gorge:
        case Exercise::Escarpment:
        case Exercise::Bay:
        case Exercise::Parks:
        case Exercise::Metropolis:
            check(g.mode == Mode::Drone && g.drone.pos.y > 113., "metropolis survey");
            break;
        case Exercise::Drive: {
            check(g.roadSeat() && g.coach == 0, "road body");
            auto pos = g.car.pos;
            for (int j = 1; j <= Game::coachCount; ++j) {
                g.changeCoach(1);
                check(g.coach == j % Game::coachCount && g.coachName()[0] && length(pos - g.car.pos) < 1.e-12,
                      "body selection");
                V seat = g.driverEye() - pos;
                check(seat.y > .78 && seat.y < 1.86 && length(seat) < 2., "eye in cabin");
            }
            g.changeCoach(-1);
            int id = g.coach;
            auto file = std::filesystem::temp_directory_path() /
                        ("coach-" + std::to_string(start.time_since_epoch().count()) + ".sav");
            Game restored;
            check(g.save(file) && restored.load(file) && restored.coach == id && id == Game::coachCount - 1,
                  "body saved");
            std::ostringstream content;
            content << std::ifstream(file, std::ios::binary).rdbuf();
            std::string bytes = content.str();
            auto field = bytes.find("COACH ");
            check(field != std::string::npos, "body field");
            {
                std::ofstream bad(file, std::ios::binary);
                bad << bytes.substr(0, field) << "COACH " << Game::coachCount << "\nEND\n";
            }
            check(!restored.load(file) && restored.coach == id, "bad body id");
            // The previous format did not have a COACH extension.
            {
                std::ofstream previous(file, std::ios::binary);
                previous << "FARTIDE 29" << bytes.substr(10, field - 10) << "END\n";
            }
            check(restored.load(file) && restored.coach == 0, "legacy save");
            std::filesystem::remove(file);
            c.move = 1.;
            move(240);
            check(g.mode == Mode::Car && g.velocity > 3., "road");
            g.changeCoach(1);
            check(g.coach == id, "body locked at speed");
            break;
        }
        case Exercise::Quad: {
            check(g.chargingQuad() && g.quad.stopped, "roof ready");
            check(g.following() && length(g.observer().pos - g.eye()) > .5, "boom sees the grounded aircraft");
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
        case Exercise::Mooring:
        case Exercise::Channel:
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
        case Exercise::RangeWalk: {
            check(g.outpost() && g.launch.rangeId == 1, "range visit");
            move(24);
            check(g.swim.wet < .03, "deck");
            break;
        }
        case Exercise::RedDark: {
            double grade;
            bool unstable;
            g.landingGround(g.pad(), 0., grade, unstable);
            check(!unstable && g.localLight().y < -.49 && g.system == 2, "dark landing");
            Game seat = g;
            seat.body.pos.z += 9.;
            seat.body.pos.y = seat.floorAt(seat.body.pos);
            seat.command(Command::Alternate);
            check(seat.ski.on, "ski away from landing legs");
            seat.body = g.body;
            seat.command(Command::Alternate);
            check(!seat.ski.on && seat.phase == Phase::Ground, "remove skis before lift-off");
            seat.command(Command::Alternate);
            check(seat.lowFlight() && length(seat.localLight() - g.localLight()) < .00001,
                  "stay in darkness at lift-off");
            seat = g;
            seat.command(Command::Use);
            check(seat.phase == Phase::Climbing && length(seat.localLight() - g.localLight()) < .00001,
                  "boarding preserves night");
            V origin = g.body.pos;
            c.move = 1.;
            move(120);
            check(flat(g.body.pos, origin) > 2., "step out at star site");
            break;
        }
        case Exercise::RedTwilight: {
            check(g.system == 2 && g.mode == Mode::Drone && g.quad.live && g.drone.pos.y > 100.,
                  "terminator survey");
            move(120);
            g.command(Command::Drone);
            check(g.mode == Mode::Foot, "drone return");
            break;
        }
        case Exercise::RedRover:
            check(g.mode == Mode::Car && g.work.pilot && g.work.pieces.size() == 2, "powered rover");
            c.move = 1.;
            move(240);
            check(g.velocity > .35, "red traverse");
            break;
        case Exercise::MarsOrbit:
            check(g.flight.martian && !g.flight.lunar && g.phase==Phase::Space,"Mars orbit");
            break;
        case Exercise::MarsEntry:
            check(g.onMars() && g.landingRock() && g.luna.skirt>.99 && g.luna.radar.q>100. && g.luna.program != Lander::Guide,"Mars air brake");
            break;
        case Exercise::MarsFinal:
            check(g.onMars() && g.landingRock() && g.luna.radar.clearance < 500. && g.luna.radar.speed.y<0.,"Mars terminal");
            break;
        case Exercise::MarsRover:
            check(g.onMars() && g.luna.landed && g.mode==Mode::Car, "Mars excursion");
            c.move=1.;
            move(320);
            check(g.velocity>1.,"Mars drive");
            break;
        case Exercise::MarsDusk:
            check(g.onMars() && g.luna.landed && g.mode==Mode::Foot && g.localLight().y<.15,"Mars dusk");
            break;
        case Exercise::CourierYard: {
            auto start = g.body.pos;
            check(g.atYard() && g.relay.connected && !g.relay.enabled, "local consent");
            c.move = 1.;
            move(65);
            check(g.relay.z >= 2 && flat(start, g.body.pos) < .01, "manual courier");
            break;
        }
        case Exercise::StreetScan:
            check(g.freeDrive && g.roadSeat() && g.roadSkin().survey(), "inspection lab");
            break;
        case Exercise::ValleySurvey:
            check(g.freeDrive && g.mode == Mode::Drone, "survey lab");
            break;
        case Exercise::NightWatch:
            check(g.freeDrive && g.roadSeat() && g.kit.mode == FieldKit::LowLight, "night lab");
            break;
        case Exercise::Woodland:
            check(g.freeDrive && g.roadSeat() && length(g.car.pos) > 5000., "forest laboratory");
            break;
        case Exercise::RainDrive:
        case Exercise::RainCab:
        case Exercise::RainBus:
        case Exercise::RainSquare:
        case Exercise::RainSky:
            check(g.rainZone() && g.rain.film > 0. && g.freeDrive &&
                      (e == Exercise::RainSquare || g.roadSeat()),
                  "wet activity");
            break;
        case Exercise::RelayDrive:
            check(g.freeDrive && g.mode == Mode::Foot && g.traffic.available(3), "relay start");
            break;
        case Exercise::CameraRun:
            move(60);
            check(g.freeDrive && g.mode == Mode::Drone && g.drone.pos.y > 8., "aerial starter");
            break;
        case Exercise::BusStop:
        case Exercise::SpotPark:
        case Exercise::TimeTrial: {
            check(g.freeDrive && g.roadSeat(), "trial driver");
            if (e == Exercise::BusStop)
                check(g.roadSkin().key.source == MotorSource::Terminal, "bus starter");
            if (e == Exercise::TimeTrial)
                check(!g.traffic.available(0), "closed road");
            V p = g.car.pos;
            c.move = 1.;
            move(240);
            check(flat(g.car.pos, p) > 2., "trial manual control");
            break;
        }
        case Exercise::EchoStrand:
            move(240);
            check(g.system == 1 && g.swim.wet < .05 && g.body.pitch > .1, "shore lookout");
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
    bool all = argc > 2 && std::string(argv[2]) == "--all";
    tourVisits(all);
    checkPasses();
    parkVisits(all);
    roadPicker(all);
    rooftopApproach();
    streetVisits(all ? 512 : 16);
    countryVisits(all ? 768 : 12);
}