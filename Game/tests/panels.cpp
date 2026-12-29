#include "World.h"
#include "Practice.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace tide;
namespace {
void require(bool ok, const char* reason) {
    if (!ok)
        throw std::runtime_error(reason);
}
Game hit(double speed, double yaw = 0.) {
    Game g;
    startExercise(g, Exercise::Drive);
    g.car = {{14., 0., 11.}, yaw};
    g.velocity = speed;
    // The same box and sweep as port facilities, clear of moving traffic.
    g.blocks.push_back({{14., 0., 11. + (speed < 0. ? 4.1 : -4.1)}, {9., 0., .31}});
    for (int i = 0; i < 200; i++) {
        g.step({});
        if (g.water.contacts) {
            require(std::abs(g.car.pos.z - 11.) < 1.47, "bumper passed the wall");
            return g;
        }
    }
    throw std::runtime_error("missed wall");
}
void state(Game g) {
    auto saved = g.panels[0].dent;
    g.velocity = 1.;
    g.repairCoach();
    require(saved == g.panels[0].dent, "mobile repair");
    g.velocity = g.motion.lateral = g.vertical = 0.;
    for (int i = 1; i < Game::coachCount; i++) {
        g.changeCoach(1);
        require(g.coach == i && !g.panels[i].peak(), "wrong body");
        g.panels[i].strike(6. + i, .6, -.8, .43, -1.);
    }
    auto path =
        std::filesystem::temp_directory_path() /
        ("tide-panels-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".sav");
    Game next;
    require(g.save(path) && next.load(path), "resume after crash");
    for (int i = 0; i < Game::coachCount; i++)
        require(next.panels[i].dent == g.panels[i].dent, "wrong saved dents");
    next.repairCoach();
    require(!next.panels[next.coach].peak() && next.panels[0].dent == saved, "independent repair");
    next.changeCoach(1);
    require(next.coach == 0 && next.panels[0].dent == saved, "swapping body lost damage");
    std::ifstream in(path, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), {});
    in.close();
    auto start = text.find("\nPANELS "), end = text.find("\nEND", start);
    require(start != std::string::npos && end != std::string::npos, "damage save section");
    for (auto bad : {"-1 ", "256 ", "nonumber ", "9999999999999999 "}) {
        auto copy = text;
        copy.replace(start + 8, copy.find(' ', start + 8) + 1 - (start + 8), bad);
        std::ofstream(path, std::ios::binary) << copy;
        require(!next.load(path) && next.panels[0].dent == saved, "invalid load mutated game");
    }
    text.erase(start, end - start);
    text.replace(0, 10, "FARTIDE 35");
    std::ofstream(path, std::ios::binary) << text;
    require(next.load(path) && next.coach == g.coach && !next.panels[next.coach].peak(), "v35 compatibility");
    for (int version : {34, 35}) {
        next.launch.rangeId = version - 34;
        require(next.save(path), "clean vehicle save");
        std::ifstream disk(path, std::ios::binary);
        std::string check;
        std::getline(disk, check);
        require(check == "FARTIDE " + std::to_string(version), "unnecessary upgrade");
        Game clean;
        require(clean.load(path) && clean.launch.rangeId == version - 34, "legacy-compatible save");
    }
    std::filesystem::remove(path);
}
} // namespace

int main(int, char** argv) {
    loadLunarStates(argv[1]);
    loadRelief(argv[1]);
    auto gentle = hit(2.2), moderate = hit(7.2), fast = hit(18.), reverse = hit(-8.), oblique = hit(18., .58);
    auto& nose = fast.panels[0];
    auto& slip = oblique.panels[0];
    require(!gentle.panels[0].peak() && moderate.panels[0].peak() > 0 &&
                moderate.panels[0].peak() < nose.peak(),
            "impact threshold and speed");
    require(nose.dent[0] == nose.dent[1] && !nose.dent[2] && !nose.dent[4], "nose only");
    require(reverse.panels[0].dent[2] > 0 && !reverse.panels[0].dent[1], "reverse impact");
    require(slip.dent[0] > slip.dent[1] && slip.dent[4] > slip.dent[6] && std::abs(oblique.motion.lateral) > 3.,
            "glancing contact");
    require(!nose.strike(5., 0., 1., 0., 1.), "rubbing erases strongest hit");
    Bodywork side;
    require(side.strike(60., 1., 0., 1., -.6) && side.dent[7] == 255 && side.dent[6] < 100 && !side.dent[0],
            "right rear panel");
    require(fast.motion.pitchRate < -.27 && fast.motion.shock > .75, "impact did not load front suspension");
    require(reverse.motion.pitchRate > .12 && reverse.motion.shock > .13, "rear impact pitched forward");
    state(fast);
    for (int i = 0; i < 150; ++i)
        fast.step({});
    require(fast.motion.shock == 0. && std::abs(fast.motion.pitch) < .005, "residual shock");

    // Hit a live vehicle with the usual 120 Hz wheel controller.
    Game g;
    g.stage = 5;
    g.command(Command::Car);
    auto lead = g.traffic.pose(3);
    g.car = {lead.pos - forward(lead.yaw) * 8.72, lead.yaw};
    g.velocity = 23.;
    Control gas;
    gas.move = 1.;
    for (int i = 0; i < 150; ++i)
        g.step(gas);
    require(g.panels[0].dent[0] > 0 && g.panels[0].dent[2] == 0, "traffic strike");
    // Place the boom through a tall minibus. The follow camera lifts, but
    // does not move the player, or change unobstructed rearward angles.
    Game view;
    view.stage = 5;
    view.command(Command::Car);
    view.thirdPerson = true;
    auto origin = view.car.pos, van = view.traffic.pose(2).pos;
    view.panSurface = azimuth(origin - van);
    view.tiltSurface = .15;
    view.distanceFactor = flat(origin, van) / 7.85;
    auto camera = view.observer();
    require(camera.pos.y > 2.29 && view.car.pos == origin, "car camera intersects traffic");
    view.panSurface = 0.;
    auto free = view.observer();
    require(std::abs(free.pitch + .119) < .001, "empty lane changed camera pitch");
    std::cout << "bumper peaks " << gentle.panels[0].peak() << " " << moderate.panels[0].peak() << " "
              << nose.peak() << ", corner " << int(slip.dent[0]) << " / " << int(slip.dent[1])
              << ", live traffic " << g.panels[0].peak() << ", roof clearance from road " << camera.pos.y
              << " m\n";
}
