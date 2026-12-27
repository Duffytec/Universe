#include "World.h"
#include <fstream>
#include <iomanip>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
namespace tide {
namespace fs = std::filesystem;
bool Game::save(const fs::path& path) const {
    auto tmp = path;
    tmp += ".tmp";
    std::ofstream f(tmp, std::ios::trunc | std::ios::binary);
    if (!f)
        return false;
    f << std::setprecision(17) << "FARTIDE 14\n"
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
    auto& d = motion;
    f << "WHEELS " << d.drive << ' ' << d.lateral << ' ' << d.accel << ' ' << d.jerk << ' ' << d.heave << ' '
      << d.heaveRate << ' ' << d.pitch << ' ' << d.pitchRate << ' ' << d.roll << ' ' << d.rollRate << ' '
      << d.tireSlip << '\n';
    f << "END\n";
    f.close();
    if (!f)
        return false;
#ifdef _WIN32
    return MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    std::error_code ec;
    fs::rename(tmp, path, ec);
    return !ec;
#endif
}
bool Game::load(const fs::path& path) {
    std::error_code error;
    if (fs::file_size(path, error) > 16000000 || error)
        return false;
    std::ifstream f(path, std::ios::binary);
    Game g;
    std::string tag;
    int v, m, p, metal, cells;
    if (!(f >> tag >> v) || tag != "FARTIDE" || (v < 1 || v > 14))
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
        !bounded(cells, 32) || g.taken > 255 || !bounded(g.trips, 100000000) || !bounded(g.earth, 1e13) ||
        g.lastDelivery < 0 || g.lastDelivery > g.earth / 3600. || !bounded(g.proper, g.earth) ||
        !bounded(g.scanned, g.earth) || !bounded(g.charge, 100) || !bounded(g.droneCharge, 100) ||
        !bounded(g.duration, p == 4 ? transitTime : 7.) ||
        !bounded(std::abs(g.velocity), p == 5 ? lightSpeed * .950001 : 200.) ||
        !bounded(std::abs(g.vertical), 128) || !bounded(m, 3) ||
        !bounded(p, v >= 9   ? 7
                    : v >= 7 ? 6
                    : v >= 4 ? 5
                             : 3) ||
        ((m == 3) != (p != 0)) || ((g.system || m == 3) && g.stage != 5) || (m == 2 && g.stage < 2) ||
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
        for (double age : g.satellites)
            if (age != -1. && !bounded(age, scanTime))
                return false;
        if (!bounded(std::abs(length(g.entryNormal) - 1.), 1.e-4) || !bounded(std::abs(g.entryPitch), 2.) ||
            !bounded(std::abs(g.entryYaw), 2 * pi) || !bounded(std::abs(g.entrySpeed), 200) ||
            !bounded(length(g.cruisePos), 38 * au))
            return false;
    } else {
        g.focus = central(g.system);
        if (!p && g.system == 1) {
            g.body.pos = pads[1] + V(0, 0, 6);
            g.body.pos.y = g.floorAt(g.body.pos);
        }
    }
    if (v >= 5 && (!g.flight.load(f) || !(f >> g.cruiseVector.x >> g.cruiseVector.y >> g.cruiseVector.z) ||
                   !bounded(length(g.cruiseVector), lightSpeed)))
        return false;
    if (v >= 6) {
        auto vec = [&](V& a, double bound) { return bool(f >> a.x >> a.y >> a.z) && length(a) < bound; };
        if (!g.work.load(f) || !vec(g.swim.v, 200.) || !(f >> g.swim.air) || !bounded(g.swim.air, 36.) ||
            !vec(g.streetSpeed, 200.) || !vec(g.roadCar.pos, 1.e8) ||
            !(f >> g.roadCar.yaw >> g.roadCar.pitch) || std::abs(g.roadCar.yaw) > 2 * pi ||
            std::abs(g.roadCar.pitch) > 2.)
            return false;
        if ((g.work.pilot && (m != 1 || g.work.find(g.work.pilot)->site != g.site())) ||
            (m == 1 && g.site() != 0 && !g.work.pilot))
            return false;
    } else
        g.work.migrate(metal, cells, g.stage);
    if (p == 6) {
        if (g.system || !g.flight.valid || !g.launch.load(f) || g.flight.cargo > 22000. ||
            fabs(g.flight.epoch + g.launch.age - g.earth) > .5)
            return false;
        g.external = true;
        g.syncLaunch();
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
        if (g.flight.lunar || g.flight.transferWarp > 0.) {
            if (p != 2 || g.system || !g.flight.valid || g.autoNav || !lunarData())
                return false;
            if (g.flight.lunar && length(g.orbitState().r) > lunarBoundary + .5)
                return false;
        }
    }
    if (v >= 13 && !g.quad.load(f))
        return false;
    if (v >= 14) {
        auto& d = g.motion;
        if (!(f >> tag >> d.drive >> d.lateral >> d.accel >> d.jerk >> d.heave >> d.heaveRate >> d.pitch >>
              d.pitchRate >> d.roll >> d.rollRate >> d.tireSlip) ||
            tag != "WHEELS" ||
            !(std::abs(d.drive) <= 12. && std::abs(d.lateral) <= 48. && std::abs(d.accel) <= 22. &&
              std::abs(d.jerk) <= 15000. && std::abs(d.heave) < .4 && std::abs(d.heaveRate) < 8. &&
              std::abs(d.pitch) < .5 && std::abs(d.pitchRate) < 8. && std::abs(d.roll) < .5 &&
              std::abs(d.rollRate) < 8. && d.tireSlip >= 0. && d.tireSlip <= 3.2))
            return false;
    }
    if (!(f >> tag) || tag != "END")
        return false;
    g.mode = Mode(m);
    g.phase = Phase(p);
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
        poseRig(g.work.pieces, g.system, g.pad(), g.site());
        g.flight.cargo = std::max(g.flight.cargo, g.work.payload());
    }
    *this = std::move(g);
    say("航行记录已恢复");
    return true;
}
} // namespace tide
