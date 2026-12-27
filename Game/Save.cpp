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
    std::ofstream f(tmp, std::ios::trunc);
    if (!f)
        return false;
    f << std::setprecision(17) << "FARTIDE 5\n"
      << system << ' ' << stage << ' ' << metal << ' ' << cell << ' ' << taken << ' ' << trips << ' ' << sampled
      << ' ' << returned << ' ' << boost << ' ' << toGate << ' ' << route << ' ' << survey << ' '
      << lastDelivery << '\n'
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
    std::ifstream f(path);
    Game g;
    std::string tag;
    int v, m, p;
    if (!(f >> tag >> v) || tag != "FARTIDE" || (v < 1 || v > 5))
        return false;
    if (!(f >> g.system >> g.stage >> g.metal >> g.cell >> g.taken >> g.trips >> g.sampled >> g.returned >>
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
        (g.system && g.route != g.system) || !bounded(g.stage, 5) || !bounded(g.metal, 32) ||
        !bounded(g.cell, 32) || g.taken > 255 || !bounded(g.trips, 100000000) || !bounded(g.earth, 1e13) ||
        g.lastDelivery < 0 || g.lastDelivery > g.earth / 3600. || !bounded(g.proper, g.earth) ||
        !bounded(g.scanned, g.earth) || !bounded(g.charge, 100) || !bounded(g.droneCharge, 100) ||
        !bounded(g.duration, p == 4 ? transitTime : 7.) ||
        !bounded(std::abs(g.velocity), p == 5 ? lightSpeed * .950001 : 200.) ||
        !bounded(std::abs(g.vertical), 20) || !bounded(m, 3) || !bounded(p, v >= 4 ? 5 : 3) ||
        ((m == 3) != (p != 0)) || ((g.system || m == 3) && g.stage != 5) || (m == 2 && g.stage < 2) ||
        (m == 1 && g.stage < 1))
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
        if (g.alpine && (g.system || p != 0 || m == 1))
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
    *this = std::move(g);
    say("航行记录已恢复");
    return true;
}
} // namespace tide
