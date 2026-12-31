#include "World.h"
#include "Districts.h"
#include "Landscape.h"
#include <fstream>
#include <iomanip>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
namespace tide {
namespace fs = std::filesystem;
namespace {
void writeSetups(std::ostream& f, const Game::Setups& bank) {
    int count = 0;
    for (auto& tuning : bank)
        count += tuning.changed();
    f << "RESPONSE " << count << '\n';
    for (int i = 0; i < Game::garageCount; ++i) {
        if (!bank[i].changed())
            continue;
        f << i;
        for (int value : bank[i].step)
            f << ' ' << value;
        f << '\n';
    }
}
bool readSetups(std::istream& f, Game::Setups& bank, bool optional) {
    int count, id, prev = -1;
    std::string tag;
    if (!(f >> tag >> count) || tag != "RESPONSE" || count < (optional ? 0 : 1) || count > Game::garageCount)
        return false;
    for (int i = 0; i < count; ++i) {
        if (!(f >> id) || id <= prev || id >= Game::garageCount)
            return false;
        for (auto& k : bank[id].step) {
            int x;
            if (!(f >> x) || x < -RideSetup::zero || x > RideSetup::zero)
                return false;
            k = static_cast<int8_t>(x);
        }
        if (!bank[id].changed() || ((id == MotorSkin::Plant || id == MotorSkin::Bike) && bank[id].step[3]))
            return false;
        prev = id;
    }
    return true;
}
} // namespace
bool Game::save(const fs::path& path, bool verify) const {
    auto tmp = path;
    tmp += ".tmp";
    std::ofstream f(tmp, std::ios::trunc | std::ios::binary);
    if (!f)
        return false;
    // Older slots stay readable by the previous release until a transfer
    // or an extended drivetrain state actually needs new data.
    bool extended = std::abs(motion.drive) > 12. || std::abs(motion.lateral) > 48. || freeDrive ||
                    traffic.fleet.aboard || traffic.withdrawn || !traffic.fleet.rest.empty() ||
                    traffic.fleet.current.key.source != MotorSource::Personal ||
                    std::any_of(motion.tyres.begin(), motion.tyres.end(),
                                [](auto& w) { return w.surface < -45. || w.surface > 55.; });
    bool damaged =
        std::any_of(panels.begin(), panels.end(), [](const Bodywork& car) { return car.peak() != 0; });
    bool tuned = std::any_of(setups.begin(), setups.end(), [](const RideSetup& x) { return x.changed(); });
    auto& cars = traffic.fleet.rest;
    int through =
        int(std::count_if(cars.begin(), cars.end(), [](const auto& car) { return car.run.service != 0; }));
    int version = through                            ? 45
                  : tuned                            ? 44
                  : rain.active()                    ? 43
                  : relay.recorded()                 ? 42
                  : traffic.fleet.customized()       ? 41
                  : !work.library.empty()            ? 40
                  : (nearMars() || marsSurvey >= 0.) ? 39
                  : !traffic.fleet.marks.empty()     ? 38
                  : extended                         ? 37
                  : damaged                          ? 36
                  : launch.rangeId                   ? 35
                                                     : 34;
    f << std::setprecision(17) << "FARTIDE " << version << "\n"
      << system << ' ' << stage << ' ' << 0 << ' ' << 0 << ' ' << taken << ' ' << trips << ' ' << sampled << ' '
      << returned << ' ' << boost << ' ' << toGate << ' ' << route << ' ' << survey << ' ' << lastDelivery
      << '\n'
      << earth << ' ' << proper << ' ' << charge << ' ' << droneCharge << ' ' << scanned << '\n'
      << int(mode) << ' ' << int(phase) << ' ' << duration << ' ' << velocity << ' ' << vertical << '\n';
    for (auto p : {body, car, drone, ship})
        f << p.pos.x << ' ' << p.pos.y << ' ' << p.pos.z << ' ' << p.yaw << ' ' << p.pitch << '\n';
    f << alpine << ' ' << focus << ' ' << satellites[1] << ' ' << satellites[2] << ' ' << autoNav << '\n'
      << entryNormal.x << ' ' << entryNormal.y << ' ' << entryNormal.z << ' ' << entryYaw << ' ' << entryPitch
      << ' ' << entrySpeed << '\n'
      << cruisePos.x << ' ' << cruisePos.y << ' ' << cruisePos.z << '\n';
    if (version >= 39)
        f << "MARS " << luna.mars << " " << flight.martian << " " << marsSurvey << "\n";
    f << "LUNA " << luna.landed << " " << lunarSurvey << "\n";
    if (onRock())
        luna.save(f);
    for (auto i : flight.kit.pick)
        f << i << " ";
    f << "\n";
    flight.save(f);
    f << cruiseVector.x << " " << cruiseVector.y << " " << cruiseVector.z << "\n";
    work.save(f);
    auto vec = [&](V p) { f << p.x << " " << p.y << " " << p.z << " "; };
    vec(swim.v);
    f << swim.air << " ";
    vec(streetSpeed);
    vec(roadCar.pos);
    f << roadCar.yaw << " " << roadCar.pitch << "\n";
    if (powered())
        launch.save(f);
    flight.saveSequence(f);
    vec(earthPad);
    f << "\n";
    if (entering())
        descent.save(f);
    f << "CHASSIS " << steering << " " << wheelAngle << " " << wheelSpin << " " << turnRate << " " << lateralG
      << " " << longG << " " << roadPitch << " " << roadBank << " " << thirdPerson << " " << distanceFactor
      << "\n";
    f << "PRIMARY " << flight.lunar << " " << flight.transferWarp << " " << flight.returning << "\n";
    quad.save(f);
    f << "LENS " << quad.fpv << ' ' << quad.uptilt << '\n';
    auto& d = motion;
    f << "WHEELS " << d.drive << ' ' << d.lateral << ' ' << d.accel << ' ' << d.jerk << ' ' << d.heave << ' '
      << d.heaveRate << ' ' << d.pitch << ' ' << d.pitchRate << ' ' << d.roll << ' ' << d.rollRate << ' '
      << d.tireSlip << '\n';
    f << "TRACTION " << d.initialized << ' ' << d.assist << ' ' << d.intervention << ' ' << d.sliding << ' '
      << d.skid << '\n';
    for (const auto& t : d.tyres)
        f << t.surface << ' ' << t.spin << ' ' << t.steer << ' ' << t.compression << ' ' << t.normal << ' '
          << t.slip << '\n';
    f << "SKI " << ski.on << " " << ski.latch << " ";
    vec(ski.v);
    f << ski.edge << " " << ski.headingRate << " " << ski.brake << " " << ski.pitch << " " << ski.bank << " "
      << ski.run << " " << ski.drop << " " << ski.air << " " << ski.powder << " ";
    vec(valleyCar.pos);
    f << valleyCar.yaw << " " << valleyCar.pitch << " ";
    vec(valleyDrift);
    f << "\n";
    if (powered())
        launch.savePilot(f);
    else {
        Ascent prefs;
        prefs.turn = launch.turn;
        prefs.customTurn = launch.customTurn;
        prefs.savePilot(f);
    }
    f << "DRIVE " << drive.gear << " " << drive.warp << " " << drive.gateTarget << " " << drive.ring << "\n";
    if (transit())
        passage.save(f);
    if (version >= 37) {
        traffic.fleet.save(f);
        f << "VACANT " << traffic.withdrawn << " " << freeDrive << "\n";
    }
    if (version >= 38)
        traffic.fleet.saveMarks(f);
    if (version >= 42)
        relay.save(f);
    if (version >= 43)
        rain.save(f);
    if (version >= 44)
        writeSetups(f, setups);
    if (version >= 45) {
        f << "THROUGH " << through << '\n';
        for (size_t i = 0; i < cars.size(); ++i) {
            auto& r = cars[i].run;
            if (r.service)
                f << i << ' ' << r.service << ' ' << r.s << ' ' << r.accel << '\n';
        }
    }
    traffic.save(f);
    f << "MOTORS " << quad.stopped << '\n';
    f << "FIELD ";
    vec(approach.parking);
    f << approach.yaw << " " << approach.requested << "\n";
    if (lowFlight()) {
        const auto& a = luna;
        f << "VERTICAL ";
        vec(a.radar.speed);
        f << a.bank << " " << a.throttle << " " << a.nozzle << " " << int(a.leg) << " " << int(a.program) << " "
          << a.warp << " " << a.seated << " " << a.crash << " " << a.lastImpact << " " << a.lastDrift << " "
          << a.fuel << " " << a.time << "\n";
    }
    if (powered())
        launch.axes.save(f);
    f << "COACH " << coach << "\n";
    f << "HATCH " << hatchOpen << " " << hatch << "\n";
    f << "PROBE " << drop.primary << " ";
    if (drop.primary) {
        f << drop.bay << " " << drop.orbital << " " << drop.age << " " << drop.frame.w << " ";
        vec(drop.frame.v);
        vec(drop.mount);
        vec(drop.seed.r);
        vec(drop.seed.v);
    }
    f << "\nWASH " << wash.free;
    if (wash.free) {
        f << " " << wash.pose.w << " ";
        vec(wash.pose.v);
        vec(wash.velocity);
        vec(wash.spin);
        f << wash.wet << " " << wash.quiet;
    }
    if (version >= 35)
        f << "\nPORT " << launch.rangeId;
    if (version >= 36) {
        f << "\nPANELS";
        for (const auto& body : panels)
            for (auto dent : body.dent)
                f << " " << int(dent);
    }
    f << "\nEND\n";
    f.close();
    if (!f)
        return false;
    // Explicit checkpoints may contain new kinds of vehicle or printed
    // assembly. Validate the staged file before replacing the last good one.
    if (verify && !std::make_unique<Game>()->load(tmp)) {
        std::error_code ec;
        fs::remove(tmp, ec);
        return false;
    }
#ifdef _WIN32
    return MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    std::error_code ec;
    fs::rename(tmp, path, ec);
    return !ec;
#endif
}
namespace {
// Restore only positions blocked by a changed structure. Leave the
// ferry, custom assemblies and unobstructed positions where they were.
void unstickStreets(Game& g) {
    auto embedded = [&](V p, double radius) {
        if (p.x < -413. || p.x > 413. || p.z < -302. || p.z > 302.)
            return inNewStreetFixture(p, radius, &g.traffic.fleet);
        if (p.x < -407. || p.x > 347. || p.z < -302. || p.z > 249. || (p.z > -120. && std::abs(p.x) < 151.))
            return false;
        if (p.x < -151. && p.x > -231. && p.z >= -6.8 && p.z <= 210.)
            return false;
        return cityObstacle(p, 0., &g.traffic.fleet) || p.y + .36 < earthFloor(p.x, p.z);
    };
    auto& d = g.quad;
    V& fly = g.drone.pos;
    if (d.live && embedded(fly, d.spec().clearance)) {
        // 60 floors, roof access and allowance for the local grade.
        const double ceiling = std::max(232., fly.y + 236.);
        double highest = std::max(earthFloor(fly.x, fly.z), citySupport({fly.x, ceiling, fly.z}));
        // The skids and rotor envelope need clearance from the edge of
        // a lift house even if the centre itself is on a lower roof.
        for (int i = 0; i < 8; ++i) {
            V q = fly + right(i * pi * .25) * d.spec().clearance;
            highest = std::max(highest, citySupport({q.x, ceiling, q.z}));
        }
        fly.y = highest + d.spec().skids + .001;
        d.altitude = fly.y;
        d.velocity.y = 0.;
    }
    auto place = [&](V& p, Mode mode) {
        if (!embedded(p, mode == Mode::Car ? (g.cycling() ? .318 : 1.15) : .32))
            return false;
        // At most 32 metres to exit the largest podium. Test nearby
        // ground before trying an adjacent street. Only run on restore.
        for (int i = 0; i <= 64; ++i)
            for (int j = 0; j < (i == 0 ? 1 : 32); ++j) {
                V q = p + right(j * pi / 16.) * (.5 * i);
                q.y = earthFloor(q.x, q.z);
                if (q.y < -.93 || !g.clearSurface(q, q, mode))
                    continue;
                p = q;
                return true;
            }
        return false;
    };
    if (!g.work.stripped && !g.work.pilot && place(g.car.pos, Mode::Car)) {
        g.streetSpeed = {};
        if (g.mode == Mode::Car) {
            g.velocity = g.vertical = 0.;
            g.motion.initialized = false;
        }
    }
    if (!g.sailing() && place(g.body.pos, Mode::Foot) && g.mode == Mode::Foot)
        g.vertical = 0.;
}
} // namespace
bool Game::load(const fs::path& path) {
    std::error_code error;
    if (fs::file_size(path, error) > 16000000 || error)
        return false;
    std::ifstream f(path, std::ios::binary);
    Game g;
    std::string tag;
    int v, m, p, metal, cells;
    if (!(f >> tag >> v) || tag != "FARTIDE" || (v < 1 || v > 45))
        return false;
    if (!(f >> g.system >> g.stage >> metal >> cells >> g.taken >> g.trips >> g.sampled >> g.returned >>
          g.boost >> g.toGate))
        return false;
    if (v >= 2 && !(f >> g.route >> g.survey))
        return false;
    if (v >= 3 && !(f >> g.lastDelivery))
        return false;
    if (!(f >> g.earth >> g.proper >> g.charge >> g.droneCharge >> g.scanned >> m >> p >> g.duration >>
          g.velocity >> g.vertical))
        return false;
    auto bounded = [](double x, double hi) { return x >= 0 && x <= hi; };
    if (!bounded(g.system, 2) || (g.route != 1 && g.route != 2) || !bounded(g.survey, 3) ||
        (g.system && g.route != g.system) || !bounded(g.stage, 5) || !bounded(metal, 32) ||
        !bounded(cells, 32) || g.taken > (v >= 25 ? allDonors : 255u) || !bounded(g.trips, 100000000) ||
        !bounded(g.earth, 1e13) || g.lastDelivery < 0 || g.lastDelivery > g.earth / 3600. ||
        !bounded(g.proper, g.earth) || !bounded(g.scanned, g.earth) || !bounded(g.charge, 100) ||
        !bounded(g.droneCharge, 100) || !bounded(g.duration, p == 4 ? 1.e12 : 7.) ||
        !bounded(std::abs(g.velocity), p == 5   ? lightSpeed * .9999991
                                       : p == 4 ? 300.
                                                : 200.) ||
        !bounded(std::abs(g.vertical), 128) || !bounded(m, v >= 27 ? 4 : 3) ||
        !bounded(p, v >= 26   ? 9
                    : v >= 20 ? 8
                    : v >= 9  ? 7
                    : v >= 7  ? 6
                    : v >= 4  ? 5
                              : 3) ||
        ((m == 3) != (p != 0)) || ((g.system || m == 3) && g.stage != 5) || (m == 2 && g.stage < 2 && v < 37) ||
        (m == 1 && g.stage < 1 && v < 6))
        return false;
    for (auto a : {&g.body, &g.car, &g.drone, &g.ship}) {
        if (!(f >> a->pos.x >> a->pos.y >> a->pos.z >> a->yaw >> a->pitch) ||
            !bounded(length(a->pos), v >= 5 ? 1.e8 : 6100) || !bounded(std::abs(a->yaw), 2 * pi) ||
            !bounded(std::abs(a->pitch), 2.))
            return false;
    }
    if (v >= 4) {
        if (!(f >> g.alpine >> g.focus >> g.satellites[1] >> g.satellites[2] >> g.autoNav >> g.entryNormal.x >>
              g.entryNormal.y >> g.entryNormal.z >> g.entryYaw >> g.entryPitch >> g.entrySpeed >>
              g.cruisePos.x >> g.cruisePos.y >> g.cruisePos.z))
            return false;
        if (g.alpine && (g.system || p != 0 || (m == 1 && v < 6)))
            return false;
        if (g.focus < 0 || g.focus > moonId || (p == 5 && !inSystem(g.system, g.focus)))
            return false;
        if (p == 5 && g.system == 1) {
            double radius = length(g.cruisePos) / massKm;
            if (!std::isfinite(radius) || radius < minOrbit - .0001 || radius > maxOrbit + .0001)
                return false;
        }
        for (double age : g.satellites)
            if (age != -1. && !bounded(age, scanTime))
                return false;
        if (!bounded(std::abs(length(g.entryNormal) - 1.), 1.e-4) || !bounded(std::abs(g.entryPitch), 2.) ||
            !bounded(std::abs(g.entryYaw), 2 * pi) || !bounded(std::abs(g.entrySpeed), lightSpeed) ||
            !bounded(length(g.cruisePos), 38 * au))
            return false;
    } else {
        g.focus = central(g.system);
        if (!p && g.system == 1) {
            g.body.pos = pads[1] + V(0, 0, 6);
            g.body.pos.y = g.floorAt(g.body.pos);
        }
    }
    if (v >= 39) {
        if (!(f >> tag >> g.luna.mars >> g.flight.martian >> g.marsSurvey) || tag != "MARS" ||
            (g.marsSurvey != -1. && !bounded(g.marsSurvey, scanTime)) ||
            (g.flight.martian && (g.luna.mars || p != 2 || g.system || g.autoNav || g.toGate)))
            return false;
    }
    if (v >= 20) {
        if (!(f >> tag >> g.luna.landed >> g.lunarSurvey) ||
            (g.lunarSurvey != -1. && !bounded(g.lunarSurvey, scanTime)) || tag != "LUNA" ||
            (g.luna.landed && (p || m > 1)))
            return false;
        if (g.luna.mars && p != 8 && !g.luna.landed)
            return false;
        if (p == 8 || g.luna.landed) {
            if (!lunarData() || g.system || g.alpine || g.stage != 5 || g.autoNav || !g.luna.load(f, g.earth))
                return false;
        }
    }
    if (v >= 17) {
        for (int& i : g.flight.kit.pick)
            if (!(f >> i))
                return false;
        if (!g.flight.kit.valid() || (g.stage < 5 && g.flight.kit.pick != Loadout{}.pick))
            return false;
        g.launch.kit = g.flight.kit;
    }
    if (v >= 5 && (!g.flight.load(f) || !(f >> g.cruiseVector.x >> g.cruiseVector.y >> g.cruiseVector.z) ||
                   !bounded(length(g.cruiseVector), lightSpeed * .9999991)))
        return false;
    auto vec = [&](V& a, double bound) { return bool(f >> a.x >> a.y >> a.z) && length(a) < bound; };
    if (v >= 6) {
        if (!g.work.load(f) || !vec(g.swim.v, 200.) || !(f >> g.swim.air) || !bounded(g.swim.air, 36.) ||
            !vec(g.streetSpeed, 200.) || !vec(g.roadCar.pos, 1.e8) ||
            !(f >> g.roadCar.yaw >> g.roadCar.pitch) || std::abs(g.roadCar.yaw) > 2 * pi ||
            std::abs(g.roadCar.pitch) > 2.)
            return false;
        if (bool(g.work.skipper) != (m == 4) || (m == 4 && (g.site() > 1 || g.helmPod()->site != g.site())))
            return false;
        if ((g.work.pilot && (m != 1 || g.work.find(g.work.pilot)->site != g.site())) ||
            (m == 1 && !g.luna.landed &&
             ((g.site() != 0 && !(v >= 15 && g.alpine)) || g.work.stripped || (v < 37 && g.stage < 1)) &&
             !g.work.pilot))
            return false;
    } else
        g.work.migrate(metal, cells, g.stage);
    if (p == 6) {
        if (g.system || !g.flight.valid || !g.launch.load(f) || g.flight.cargo > 22000. ||
            fabs(g.flight.epoch + g.launch.age - g.earth) > .5)
            return false;
        g.external = true;
    }
    if (v >= 8 && (!g.flight.loadSequence(f, g.boost) || (g.flight.plan.continuous && p != 2)))
        return false;
    if (v >= 9) {
        if (!(f >> g.earthPad.x >> g.earthPad.y >> g.earthPad.z) || !bounded(length(g.earthPad), 2.003e7) ||
            !bounded(std::abs(g.earthPad.y), 12500.))
            return false;
        if (flat(g.earthPad, pads[0]) > 1. && (p != 0 || g.system || g.stage < 5))
            return false;
        if (p == 7) {
            if (g.system || !g.flight.valid || !g.descent.loadFrom(f) || g.autoNav || g.flight.plan.count ||
                g.flight.epoch > g.earth + .001)
                return false;
            g.external = true;
            g.syncEntry();
        }
    }
    if (v >= 10) {
        if (!(f >> tag >> g.steering >> g.wheelAngle >> g.wheelSpin >> g.turnRate >> g.lateralG >> g.longG >>
              g.roadPitch >> g.roadBank >> g.thirdPerson >> g.distanceFactor) ||
            tag != "CHASSIS" || fabs(g.steering) > 1.001 || fabs(g.wheelAngle) > .72 ||
            fabs(g.wheelSpin) > 3.15 || fabs(g.turnRate) > 4. || fabs(g.lateralG) > 2. || fabs(g.longG) > 2. ||
            fabs(g.roadPitch) > .92 || fabs(g.roadBank) > .92 ||
            !(g.distanceFactor >= .53 && g.distanceFactor <= 2.71))
            return false;
    }
    if (v >= 11) {
        if (!(f >> tag >> g.flight.lunar >> g.flight.transferWarp >> g.flight.returning) || tag != "PRIMARY" ||
            !bounded(g.flight.transferWarp, Route::horizon + 10. * 86400.))
            return false;
        if (g.flight.martian && (!g.flight.valid || g.flight.lunar || g.flight.transferWarp > 0. ||
                                 g.flight.returning || g.flight.approach ||
                                 !(length(g.orbitState().r) > bodies[4].radiusKm + marsFloor - .1 &&
                                   length(g.orbitState().r) <= marsBoundary + .5)))
            return false;
        if (g.flight.lunar || g.flight.transferWarp > 0.) {
            if (p != 2 || g.system || !g.flight.valid || g.autoNav || !lunarData())
                return false;
            if (g.flight.lunar && length(g.orbitState().r) > lunarBoundary + .5)
                return false;
        }
    }
    if (v >= 13 && !g.quad.load(f))
        return false;
    if (v >= 22 && (!(f >> tag >> g.quad.fpv >> g.quad.uptilt) || tag != "LENS" || g.quad.uptilt < -15 ||
                    g.quad.uptilt > 60))
        return false;
    if (v >= 14) {
        auto& d = g.motion;
        if (!(f >> tag >> d.drive >> d.lateral >> d.accel >> d.jerk >> d.heave >> d.heaveRate >> d.pitch >>
              d.pitchRate >> d.roll >> d.rollRate >> d.tireSlip) ||
            tag != "WHEELS" ||
            !(std::abs(d.drive) <= (v >= 37 ? 65. : 12.) && std::abs(d.lateral) <= (v >= 37 ? 200. : 48.) &&
              std::abs(d.accel) <= (v >= 21 ? 1100. : 22.) && std::abs(d.jerk) <= 15000. &&
              std::abs(d.heave) < .4 && std::abs(d.heaveRate) < 8. && std::abs(d.pitch) < .5 &&
              std::abs(d.pitchRate) < 8. && std::abs(d.roll) < (v >= 37 ? 1.1 : .5) &&
              std::abs(d.rollRate) < 8. && d.tireSlip >= 0. && d.tireSlip <= 3.2))
            return false;
    }
    if (v >= 21) {
        auto& d = g.motion;
        if (!(f >> tag >> d.initialized >> d.assist >> d.intervention >> d.sliding >> d.skid) ||
            tag != "TRACTION" ||
            !(d.intervention >= 0. && d.intervention <= 1. && d.sliding >= 0. && d.sliding <= 2.001 &&
              d.skid >= 0. && d.skid <= 1.))
            return false;
        for (auto& t : d.tyres)
            if (!(f >> t.surface >> t.spin >> t.steer >> t.compression >> t.normal >> t.slip) ||
                !(t.surface >= (v >= 37 ? -280. : -45.) && t.surface <= (v >= 37 ? 280. : 55.) &&
                  fabs(t.spin) <= 3.15 && fabs(t.steer) < 1.24 && fabs(t.compression) < .2 && t.normal >= 0. &&
                  t.normal < 1.e9 && fabs(t.slip) <= 2.001))
                return false;
    }
    if (v >= 15) {
        auto& s = g.ski;
        auto& a = g.valleyCar;
        if (!(f >> tag >> s.on >> s.latch) || tag != "SKI" || !vec(s.v, 43.) ||
            !(f >> s.edge >> s.headingRate >> s.brake >> s.pitch >> s.bank >> s.run >> s.drop >> s.air >>
              s.powder) ||
            !vec(a.pos, 1e8) || !(f >> a.yaw >> a.pitch) || !vec(g.valleyDrift, 200.) ||
            !bounded(fabs(s.edge), 1.001) || !bounded(fabs(s.headingRate), 2.) || !bounded(s.brake, 1.001) ||
            !bounded(fabs(s.pitch), 1.6) || !bounded(fabs(s.bank), 1.6) || !bounded(s.run, 1e11) ||
            !bounded(fabs(s.drop), 1e7) || !bounded(s.air, 256.) || !bounded(s.powder, 1.001) ||
            !bounded(fabs(a.yaw), 2 * pi) || !bounded(fabs(a.pitch), 2.) ||
            (s.on && (m != 0 || p != 0 || g.system == 1)))
            return false;
    } else if (g.alpine) {
        std::swap(g.car, g.valleyCar);
        std::swap(g.streetSpeed, g.valleyDrift);
        g.car.pos.y = g.floorAt(g.car.pos);
        g.body.pos.y = std::max(g.body.pos.y, g.floorAt(g.body.pos));
    }
    if (v >= 16 && !g.launch.loadPilot(f))
        return false;
    if (v >= 18 && (!(f >> tag >> g.drive.gear >> g.drive.warp >> g.drive.gateTarget) || tag != "DRIVE" ||
                    !bounded(g.drive.gear, 3) || !bounded(g.drive.warp, 4) ||
                    (v >= 28 && (!(f >> g.drive.ring) || !bounded(g.drive.ring, ringCount - 1))) ||
                    (g.drive.gateTarget && (g.system || p != 5 || g.focus != 6))))
        return false;
    if (p == 4) {
        if (v >= 19) {
            if (!g.passage.read(f) || !g.flight.valid || g.flight.plan.count || g.autoNav)
                return false;
        } else {
            g.passage.l = Passage::half * (2. * saturate(g.duration / 9.6) - 1.);
            g.flight.reset();
            g.flight.valid = true;
            g.flight.attitude = Quaternion::view(g.ship.yaw, g.ship.pitch);
        }
    }
    if (v >= 37) {
        auto& fleet = g.traffic.fleet;
        if (!fleet.load(f, v >= 41) || !(f >> tag >> g.traffic.withdrawn >> g.freeDrive) || tag != "VACANT" ||
            (m == 2 && g.stage < 2 && !g.freeDrive) || g.traffic.withdrawn >= (1u << Traffic::count) ||
            (fleet.aboard && (m != 1 || g.work.pilot || (g.site() && !g.alpine))) ||
            (m == 1 && !g.work.pilot && !fleet.aboard && !g.freeDrive && g.stage < 1 &&
             fleet.current.key.source == MotorSource::Personal))
            return false;
        if (v >= 38 && !fleet.loadMarks(f))
            return false;
        auto valid = [&](MotorID k) {
            if (k.source == MotorSource::Harbour)
                return (g.traffic.withdrawn & (1u << k.id)) != 0;
            if (k.source == MotorSource::Salvage)
                return (g.taken & (1u << k.id)) != 0;
            return k.source != MotorSource::None || g.work.stripped;
        };
        if (!valid(fleet.current.key))
            return false;
        for (const auto& a : fleet.rest)
            if (!valid(a.car.skin.key))
                return false;
    }
    if (v >= 42 && !g.relay.load(f))
        return false;
    if (v >= 43 && !g.rain.load(f))
        return false;
    if (v >= 44 && !readSetups(f, g.setups, v >= 45))
        return false;
    if (v >= 45) {
        auto& cars = g.traffic.fleet.rest;
        int count, index = -1;
        if (!(f >> tag >> count) || tag != "THROUGH" || count < 1 || count > int(cars.size()))
            return false;
        for (int i = 0; i < count; ++i) {
            int j;
            long long key;
            if (!(f >> j >> key) || j <= index || j >= int(cars.size()) || key < 1 || key > UINT32_MAX)
                return false;
            auto& car = cars[j];
            auto& r = car.run;
            if (car.car.skin.special() || car.car.skin.bicycle() || !(f >> r.s >> r.accel) ||
                !(r.s >= 0. && r.s < 1.e8 && r.accel >= -10. && r.accel <= 3.) || !(length(car.coast) <= 29.) ||
                std::abs(car.coast.y) > .001 || std::abs(car.coast.Dot(right(car.car.yaw))) > .001 ||
                car.coast.Dot(forward(car.car.yaw)) < -.001)
                return false;
            r.service = uint32_t(key);
            index = j;
        }
    }
    if (v >= 23 && !g.traffic.load(f))
        return false;
    if (v >= 24 && (!(f >> tag >> g.quad.stopped) || tag != "MOTORS" || (g.quad.stopped && !g.quad.live)))
        return false;
    if (v >= 26) {
        auto& site = g.approach;
        if (!(f >> tag) || tag != "FIELD" || !vec(site.parking, 1.e7) || !(f >> site.yaw >> site.requested) ||
            !bounded(fabs(site.yaw), 2. * pi) || !bounded(fabs(site.parking.y), 1500.) ||
            (site.requested && (!g.system || p != 2 || !g.autoNav || g.toGate)) ||
            (!g.system && (flat(site.parking, pads[1]) > .001 || fabs(site.parking.y) > .001)))
            return false;
        if (p == 9) {
            auto& a = g.luna;
            int leg, program;
            if (!g.system || g.autoNav || g.flight.valid || g.flight.plan.count || g.work.pilot || g.ski.on ||
                !(f >> tag) || tag != "VERTICAL" || !vec(a.radar.speed, 4500.) ||
                !(f >> a.bank >> a.throttle >> a.nozzle >> leg >> program >> a.warp >> a.seated >> a.crash >>
                  a.lastImpact >> a.lastDrift >> a.fuel >> a.time) ||
                !bounded(fabs(a.bank), 1.56) || !bounded(fabs(g.ship.pitch), 1.78) ||
                !bounded(a.throttle, 1.) || !bounded(a.nozzle, 1.) ||
                (leg != Lander::Approach && leg != Lander::Rise) || !bounded(program, Lander::Guide) ||
                !bounded(a.warp, 5) || !bounded(a.lastImpact, 4500.) || !bounded(a.lastDrift, 4500.) ||
                !bounded(a.time, 1.e10) || !bounded(a.fuel, g.flight.kit.capacity() + 1.e-5) ||
                g.flight.propellant > a.fuel + 1.e-5 || !bounded(length(g.ship.pos), 1.e7) ||
                !bounded(fabs(g.ship.pos.y), 1500.) ||
                (a.seated && (a.crash || leg != Lander::Rise || length(g.ship.pos - site.parking) > .001)))
                return false;
            a.heading = g.ship.yaw;
            a.pitch = g.ship.pitch;
            a.leg = Lander::Leg(leg);
            a.program = Lander::Program(program);
            a.epoch = g.earth - a.time * g.ratio();
        }
    }
    if (p == 6) {
        if (v >= 29) {
            if (!g.launch.axes.load(f) || (g.launch.axes.active && !g.launch.running))
                return false;
            if (g.launch.axes.active) {
                V d = g.launch.direction();
                if (length(d - g.flight.attitude.turn({0., 0., -1.})) > 1.e-6)
                    return false;
            }
        } else
            g.launch.axes.classic = true;
    }
    if (v >= 30 && (!(f >> tag >> g.coach) || tag != "COACH" || !bounded(g.coach, Game::coachCount - 1)))
        return false;
    if (v >= 31 && (!(f >> tag >> g.hatchOpen >> g.hatch) || tag != "HATCH" || !bounded(g.hatch, 1.)))
        return false;
    if (v >= 32) {
        auto& d = g.drop;
        if (!(f >> tag >> d.primary) || tag != "PROBE" ||
            !bounded(d.primary, v >= 39 ? marsGravity : moonGravity))
            return false;
        if (d.primary) {
            double clock = g.surveyClock(d.primary);
            if (clock < 0. || !(f >> d.bay >> d.orbital >> d.age >> d.frame.w) ||
                !(bounded(d.age, d.orbital ? 156. : 10.) || (d.age == -1. && d.bay && !d.orbital)) ||
                !vec(d.frame.v, 1.000001) || !vec(d.mount, 80.) || !vec(d.seed.r, 1.e9) ||
                !vec(d.seed.v, 1.e4) ||
                !(std::abs(d.frame.w * d.frame.w + d.frame.v.Dot(d.frame.v) - 1.) < 1.e-6) ||
                (d.orbital && length(d.seed.r) < 1.))
                return false;
        }
    }
    if (v >= 34) {
        auto& b = g.wash;
        if (!(f >> tag >> b.free) || tag != "WASH")
            return false;
        if (b.free &&
            (g.system != 1 || p != 0 || g.stage != 5 || !(f >> b.pose.w) || !vec(b.pose.v, 1.000001) ||
             !bounded(std::abs(b.pose.w * b.pose.w + b.pose.v.Dot(b.pose.v) - 1.), 1.e-6) ||
             !vec(b.velocity, 125.) || !vec(b.spin, 32.) || !(f >> b.wet >> b.quiet) ||
             !bounded(b.wet, 1.000001) || !bounded(b.quiet, 1.)))
            return false;
    }
    if (v >= 35 && (!(f >> tag >> g.launch.rangeId) || tag != "PORT" || !bounded(g.launch.rangeId, spaceports)))
        return false;
    if (v >= 36) {
        if (!(f >> tag) || tag != "PANELS")
            return false;
        for (auto& body : g.panels)
            for (auto& dent : body.dent) {
                int value;
                if (!(f >> value) || !bounded(value, 255))
                    return false;
                dent = uint8_t(value);
            }
    }
    if (p == 6) {
        if (!g.launch.running) {
            if (length(g.launch.port().spin.Cross(g.launch.p.r) - g.launch.p.v) > 1.e-6)
                return false;
            g.launch.forecast = g.launch.predictTurn(g.flight.mass(), g.launch.turn);
        }
        g.syncLaunch();
    }
    if (!(f >> tag) || tag != "END")
        return false;
    if (g.traffic.fleet.current.replacement >= 0 && g.traffic.fleet.current.model != g.coach)
        return false;
    g.traffic.fleet.current.model = g.coach;
    g.mode = Mode(m);
    g.phase = Phase(p);
    if (g.lowFlight()) {
        g.external = true;
        g.syncVertical();
    }
    if (g.onRock()) {
        if (g.flight.valid || g.flight.plan.count || g.work.pilot || g.ski.on || g.outpost() ||
            g.luna.fuel > g.flight.kit.capacity() + 1.e-6 || g.flight.propellant > g.luna.fuel + 1.e-6)
            return false;
        if (g.landingRock()) {
            g.external = true;
            g.syncLander();
        }
    }
    if (v <= 4) {
        if (g.phase == Phase::Space) {
            g.ship.pos = landing;
            g.autoNav = false;
            g.setParking();
        }
        if (g.transit()) {
            g.ship.pos = gate + g.entryNormal * throat;
        }
        if (g.deep())
            g.cruiseVector = forward(g.ship.yaw, g.ship.pitch) * g.velocity;
    }
    if (v >= 6) {
        // A mission can also carry manifested ballast with no printed
        // geometry. Restoring poses must not discard that inertial mass.
        double cargo = g.flight.cargo;
        g.attach();
        g.flight.cargo = std::max(cargo, g.flight.cargo);
    }
    if (g.sailing()) {
        if (g.onRock() || g.ski.on || g.phase != Phase::Ground || g.factory || !g.helmPod())
            return false;
        g.rideSkiff();
        if (g.helmPod()->obstructed)
            g.leaveSkiff();
    }
    if (g.phase == Phase::Ground && !g.site()) {
        unstickStreets(g);
        // Town traffic is a bounded, seeded view of the current time and
        // position. Rebuild it before the first render of a resumed game.
        const auto& ev = g.work.pilot && g.mode != Mode::Car ? g.roadCar : g.car;
        V remote = g.work.stripped && !g.work.pilot ? V(1.e6) : ev.pos;
        g.traffic.neighbourhood(0., g.earth, g.active().pos, g.body.pos, remote, {}, ev.yaw, {});
    }
    *this = std::move(g);
    say("航行记录已恢复");
    return true;
}
} // namespace tide
