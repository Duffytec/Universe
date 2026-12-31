#include "Practice.h"
#include "Landscape.h"
#include "RoadPilot.h"
#include <chrono>
#include <iostream>
#include <fstream>
#include <sstream>
#include <cstdlib>

using namespace tide;
namespace {
namespace fs = std::filesystem;
int model = 0, setting = 0, checks = 0;
fs::path file;
void require(bool ok, const char* msg) {
    if (!ok) {
        std::cerr << "Setup " << model << " / " << setting << " " << msg << "\n";
        std::exit(1);
    }
}
using Image = std::unique_ptr<Game>;
Image launch(int id, int choice) {
    model = id;
    setting = choice;
    auto p = std::make_unique<Game>();
    auto& g = *p;
    equipTrial(g);
    g.setFreeDrive(true);
    require(!g.chooseRide(id), "select");
    auto& knobs = g.setups[id].step;
    knobs.fill(int8_t(choice));
    if (id < MotorSkin::Count)
        knobs[3] = 0;
    return p;
}
void resume(const Game& g) {
    auto restored = std::make_unique<Game>();
    require(g.save(file) && restored->load(file), "resume");
    require(g.velocity == restored->velocity && g.roadSkin().body() == restored->roadSkin().body() &&
                g.quad.type == restored->quad.type,
            "wrong hardware or speed");
    for (int j = 0; j < Game::garageCount; ++j)
        require(restored->setups[j].step == g.setups[j].step, "lost profile");
    ++checks;
}
void records() {
    auto start = launch(0, 0);
    auto& g = *start;
    for (int k = 0; k < Game::garageCount; ++k) {
        auto& knobs = g.setups[k].step;
        knobs = {2, -1, 3, 0};
        if (k != MotorSkin::Plant && k != MotorSkin::Bike)
            knobs[3] = int8_t((k % 7) - 3);
    }
    resume(g);
    std::ostringstream txt;
    {
        std::ifstream f(file);
        txt << f.rdbuf();
    }
    auto text = txt.str();
    require(text.find("FARTIDE 44") == 0, "upgrade");
    auto row = text.find("RESPONSE 17");
    auto end = text.find("\n", text.find("\n", row) + 1);
    require(row != text.npos && end != text.npos, "record format");
    for (auto invalid : {"RESPONSE 17\n0 2 -1 3 -4", "RESPONSE 9999\n0 2 -1 3 -3", "RESPONSE 17\n1 2 -1 3 -3",
                         "RESPONSE 17\n-1 2 -1 3 -3", "RESPONSE 17\n0 0 0 0 0"}) {
        std::ofstream(file) << text.substr(0, row) << invalid << text.substr(end);
        require(!g.load(file) && g.setups[0].step[3] == -3, "accepted corrupt tuning");
    }
    g.setups = {};
    resume(g);
    std::string tag;
    int v;
    std::ifstream(file) >> tag >> v;
    require(v < 44, "unnecessary save upgrade");
}
struct Run {
    double second = 0., hundred = 0., last = 0., rack = 0.;
};
Run pull(int id, int choice, bool direct = true) {
    auto p = launch(id, choice);
    auto& g = *p;
    Control c;
    c.move = 1.;
    c.direct = direct;
    // Keep all four contact patches on the same flat area.
    auto start = g.car;
    Run values;
    for (int i = 0; i < 120 * (id == 0 ? 42 : 4); ++i) {
        g.car = start;
        g.driveGround(g.car, c, 0., 1., tick);
        if (i == 119)
            values.second = g.velocity;
        if (!values.hundred && g.velocity * 3.6 >= 100.)
            values.hundred = (i + 1) * tick;
    }
    values.last = g.velocity;
    require(values.second > .25 && values.last < 140. && std::isfinite(g.motion.jerk), "motor response");
    resume(g);
    c.move = 0.;
    c.jump = true;
    for (int k = 0; k < 84; ++k) {
        g.car = start;
        g.driveGround(g.car, c, 0., 1., tick);
    }
    require(g.velocity < values.last - .1, "braking");
    g.motion = {};
    g.velocity = g.turnRate = g.steering = g.wheelAngle = 0.;
    c.jump = false;
    c.strafe = 1.;
    for (int k = 0; k < 11; ++k) {
        g.car = start;
        g.driveGround(g.car, c, 0., 1., tick);
    }
    values.rack = g.wheelAngle;
    return values;
}
void axles() {
    for (int choice : {-3, 3}) {
        auto p = launch(0, 3);
        auto& g = *p;
        g.setups[0].step[3] = int8_t(choice);
        g.motion.assist = false;
        auto start = g.car;
        Control c;
        c.direct = c.sprint = true;
        c.move = 1.;
        for (int k = 0; k < 110; ++k) {
            g.car = start;
            g.driveGround(g.car, c, 0., 1., tick);
        }
        auto& t = g.motion.tyres;
        double difference = t[0].surface + t[1].surface - t[2].surface - t[3].surface;
        require(difference * choice > 2., "axle bias lost");
        resume(g);
    }
}
double flight(int id, int choice) {
    auto q = launch(id, choice);
    auto& g = *q;
    g.drone.pos = {0., 180., 19.};
    g.quad.start(g.drone);
    Control c;
    c.direct = true;
    c.move = 1.;
    double drift = 0., speed = 0.;
    for (int i = 0; i < 120 * 6; ++i) {
        g.flyQuad(c, tick);
        if (i == 359)
            speed = length(g.quad.velocity);
        drift = std::max(drift, std::abs(g.drone.pos.y - 180.));
        require(g.quad.top().y > .27, "bank limit");
    }
    require(drift < 2. && speed > 2., "height loop");
    resume(g);
    c.move = 0.;
    c.lift = 1.;
    for (int k = 0; k < 240; ++k)
        g.flyQuad(c, tick);
    require(g.drone.pos.y > 182., "climb");
    g.quad.select(Quad::Rates, g.drone);
    c.lift = 0.;
    c.strafe = 1.;
    for (int k = 0; k < 27; ++k)
        g.flyQuad(c, tick);
    require(std::abs(g.quad.omega.z) > .95, "acro response");
    resume(g);
    return speed;
}
void pace() {
    for (int i : {-3, 0, 3}) {
        model = 0;
        setting = i;
        auto p = std::make_unique<Game>();
        auto& g = *p;
        // Isolate pedal calibration from stopping for the harbour convoy.
        startExercise(g, Exercise::AvenueDay);
        g.setFreeDrive(true);
        g.traffic = {};
        g.traffic.withdrawn = (1u << Traffic::count) - 1;
        g.coach = 0;
        g.earth = 6.;
        g.setups[0].step = {int8_t(i), int8_t(i), 0, 0};
        auto start = g.car;
        RoadPilot d;
        RoadPlan blank;
        Control input;
        input.direct = true;
        require(d.adjustPace(g, 1) && d.adjustPace(g, 6) && d.setKph == 40, "set cruise");
        for (int j = 0; j < 120 * 15; ++j) {
            g.car = start;
            auto pedal = d.update(g, blank, input);
            g.driveGround(g.car, pedal, 0., 1., tick);
        }
        std::cout << "profile " << i << " cruise " << g.velocity * 3.6 << " km/h\n";
        require(d.pacing() && std::abs(g.velocity * 3.6 - 40.) < .4, "speed control");
    }
}
} // namespace
int main(int argc, char** argv) {
    auto data = argc > 1 ? argv[1] : "Game/data";
    loadRelief(data);
    loadLunarStates(data);
    file = fs::temp_directory_path() /
           ("universe-map-profile-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".tmp");
    records();
    for (int k = 0; k < MotorSkin::Count; ++k) {
        auto low = pull(k, -3), stock = pull(k, 0), high = pull(k, 3);
        if (!k)
            std::cout << "GT 0-100 " << low.hundred << " / " << stock.hundred << " / " << high.hundred
                      << " s\n";
        require(low.second < stock.second && stock.second < high.second && stock.rack > low.rack &&
                    high.rack > stock.rack,
                "direct response ordering");
    }
    auto slow = pull(0, -3, false), fast = pull(0, 3, false);
    require(slow.last == fast.last && slow.second == fast.second && slow.rack == fast.rack,
            "changed calibrated response");
    axles();
    pace();
    for (int k = MotorSkin::Count; k < Game::garageCount; ++k) {
        double low = flight(k, -3), normal = flight(k, 0), high = flight(k, 3);
        std::cout << k << " 3 s " << low << " / " << normal << " / " << high << " m/s\n";
        require(low < normal && normal < high, "flight response ordering");
    }
    fs::remove(file);
    std::cout << Game::garageCount << " setups. Exact resumes " << checks << "\n";
}
