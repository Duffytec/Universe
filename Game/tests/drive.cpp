#include "World.h"
#include <iostream>
#include <stdexcept>
using namespace tide;
static void need(bool v, int i) {
    if (!v)
        throw std::runtime_error("drive failure line " + std::to_string(i));
}
#define CHECK(t) need(t, __LINE__)
int main(int argc, char** argv) {
    loadLunarStates(argv[1]);
    for (int i = 0; i < 4; ++i) {
        double f = Drive::force[i], speed = Drive::limit[i];
        auto d = Drive::advance({}, {0., f, 0.}, .8, speed, false);
        double rabbit = .8 * f / lightSpeed;
        CHECK(fabs(d.v.y - lightSpeed * tanh(rabbit)) < 1.e-7);
        CHECK(fabs(d.seconds - lightSpeed * sinh(rabbit) / f) < 1.e-10);
        CHECK(fabs(d.km.y - 2. * pow(lightSpeed * sinh(.5 * rabbit), 2.) / f) < 1.e-8);
        auto end = Drive::advance(d.v, {0., f, 0.}, 60., speed, false);
        CHECK(fabs(length(end.v) - speed) < 1.e-6);
        auto rest = Drive::advance(end.v, {0., f, 0.}, 60., speed, true);
        CHECK(length(rest.v) < 1.e-6);
        std::cout << Drive::names[i] << " " << end.v.y << " km/s, ship 60 s, solar reference " << end.seconds
                  << " s" << std::endl;
    }
    V v(13334., 150110., -2333.), a(4923., 1677., 225.);
    auto whole = Drive::advance(v, a, 11., .95 * lightSpeed, false);
    V total;
    double age = 0.;
    for (int j = 0; j < 1320; j++) {
        auto l = Drive::advance(v, a, tick, .95 * lightSpeed, false);
        v = l.v;
        total += l.km;
        age += l.seconds;
    }
    CHECK(length(v - whole.v) < 1.e-5 && length(total - whole.km) < .00005 &&
          fabs(age - whole.seconds) < 1.e-6);
    for (int i = 0; i < 4; i++) {
        Game g;
        g.stage = 5;
        g.board();
        g.phase = Phase::Space;
        g.ship.pos = landing;
        g.setParking();
        g.startCruise();
        g.cruisePos = V(0., au * .024, au);
        g.cruiseVector = {};
        g.velocity = 0.;
        g.drive.shift(i);
        Control x;
        x.move = 1.;
        for (int j = 0; j < 3880; ++j)
            g.step(x);
        CHECK(fabs(g.velocity - Drive::limit[i]) < 1.e-6);
        g.drive.shift(0);
        auto old = g.cruiseVector;
        Control turn;
        turn.turn = 1.;
        for (int j = 0; j < 83; ++j)
            g.step(turn);
        CHECK(length(g.cruiseVector - old) < 1.e-6);
        if (i == 3) {
            auto file = std::filesystem::path("drive-sample.sav");
            g.drive.warp = 2;
            CHECK(g.save(file));
            Game h;
            CHECK(h.load(file) && h.drive.gear == 0 && h.drive.warp == 2);
            std::filesystem::remove(file);
            h.step({});
            CHECK(h.drive.active == 72. && fabs(h.velocity - g.velocity) < 1.e-6);
        }
    }
    for (double date : {0., 68531., 96531., 1234891., 3456791., 8673957., 30025769., 864000000.}) {
        Game g;
        g.earth = g.proper = date;
        g.stage = 5;
        g.board();
        g.phase = Phase::Space;
        g.ship.pos = landing;
        g.setParking();
        CHECK(fabs(length(saturnMouth(date) - positionOf(6, date)) - 463000.) < .0001);
        double range = length(saturnMouth(date) - g.positionKm());
        CHECK(range > 7. * au && range < 12. * au);
        if (!date) {
            auto course = unit(positionOf(6, date) - g.positionKm());
            std::cout << "Inertial axis " << course.x << " " << course.y << " " << course.z << std::endl;
        }
        g.command(Command::Pilot);
        CHECK(g.deep() && g.autoNav && g.drive.gateTarget);
        g.drive.warp = 4;
        int ticks = 0;
        while (!g.transit() && g.autoNav && ticks++ < 13000)
            g.step({});
        if (!date) {
            auto host = unit(positionOf(6, g.earth) - saturnMouth(g.earth));
            auto look = forward(g.ship.yaw, g.ship.pitch);
            std::cout << "Host direction " << host.x << " " << host.y << " " << host.z << " angle "
                      << acos(host.Dot(look)) * 180. / pi << " deg" << std::endl;
        }
        std::cout << "Epoch " << date << " " << range / au << " AU t " << g.earth - date << " proper "
                  << g.proper - date << " ticks " << ticks << " gap "
                  << length(saturnMouth(g.earth) - g.cruisePos) - mouthKm << " v " << g.velocity << " auto "
                  << g.autoNav << std::endl;
        CHECK(g.transit() && fabs(length(g.cruisePos - saturnMouth(g.earth)) - mouthKm) < .01);
    }
}
