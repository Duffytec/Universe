#include "World.h"
#include "ScoutPilot.h"
#include <iostream>
#include <stdexcept>
using namespace tide;
namespace {
struct Route {
    double x, z, yaw, x1, z1;
};
constexpr Route cases[]{
    {-21., 22., pi, -21., -49.}, // the inside channel between ramp and ferry line
    {-21., -48., 0., -21., 22.},      {-22., 20., pi - .18, -22., -42.}, {-20., 18., pi + .11, -22., -52.},
    {-23., -32., pi * .5, -20., 16.}, {-20., -26., pi * .5, -22., -51.}, {-45., 23., -pi * .5, -44., -42.},
    {-45., -36., 0., -45., 25.},      {-45., 18., 0., -47., -40.},       {-42., 10., pi * .5, -90., 10.},
    {-80., 10., -pi * .5, -41., -3.}, {-21., 3., pi, -50., 11.},         {-45., 18., pi * .5, -21., -5.},
    {-21., 17., pi, -20., 55.}, // the ferry pier blocks the straight course
    {-20., 51., 0., -21., 18.},       {-45., 28., pi * .5, -19., 59.}};
void rig(Game& g, int style) {
    g.stage = 5;
    g.work.store = components(506., 221.);
    g.waterTrial();
    Order part;
    part.product = JetPod;
    if (!g.print(part))
        throw std::runtime_error("pump");
    if (style > 0) {
        for (int side : {-1, 1}) {
            Order o;
            o.product = Float;
            o.parent = 1;
            o.socket = side < 0 ? Port : Starboard;
            o.along = -.21;
            if (!g.print(o))
                throw std::runtime_error("float");
        }
    }
    if (style == 2) {
        Order panel;
        panel.product = Collector;
        panel.parent = 1;
        panel.scale = .57;
        panel.socket = Tail;
        if (!g.print(panel))
            throw std::runtime_error("solar");
    }
    for (int i = 0; i < 230; ++i)
        g.step({});
    g.boardSkiff(1);
    if (!g.sailing())
        std::cerr << "boarding failure " << style << " " << g.message << " offset "
                  << length(g.body.pos - g.work.pieces[0].p) << "\n";
    g.command(Command::Battery);
    if (!g.sailing())
        throw std::runtime_error("seat");
}
} // namespace
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    loadLunarStates(argc > 1 ? argv[1] : "Game/data");
    int good = 0, trips = 0;
    int phases = argc > 2 && std::string(argv[2]) == "--all" ? 11 : 1;
    for (int style = 0; style < 3; ++style) {
        Game base;
        rig(base, style);
        int id = 0;
        for (auto c : cases) {
            ++id;
            for (int phase = 0; phase < phases; ++phase) {
                auto g = base;
                auto& hull = g.work.pieces.at(g.helmPod()->base);
                g.earth = g.proper =
                    11. * style + 3.37 * id + phase * ShuttleBoat::circuit / (SeaTraffic::count * phases);
                hull.p = {c.x, -1.72, c.z};
                hull.yaw = c.yaw;
                hull.v = {};
                g.attach();
                for (int i = 0; i < 124; ++i)
                    g.step({});
                ScoutPilot s;
                V to{c.x1, 0., c.z1};
                ++trips;
                if (auto msg = s.engage(g, to)) {
                    std::cout << "ERR " << style << " " << id << " " << msg << "\n";
                    continue;
                }
                int hits = 0, frames = 0;
                double shift = 0., maxSpeed = 0., bank = 0.;
                if (phase == 0 && id == 1)
                    std::cout << "rig " << style << " kg " << hull.mass() << " roll radius "
                              << std::sqrt(hull.inertia.z / hull.mass()) << "\n";
                auto initial = hull.p;
                V axis = right(azimuth(to - initial));
                while (g.sailing() && s.moving() && frames < 120 * 98) {
                    auto move = s.update(g);
                    g.step(move);
                    hits += g.water.contacts;
                    bank = std::max(bank, std::abs(hull.bank));
                    shift = std::max(shift, std::abs(axis.Dot(hull.p - initial)));
                    maxSpeed = std::max(maxSpeed, std::abs(g.velocity));
                    ++frames;
                }
                for (int j = 0; j < 180 && g.sailing(); ++j) {
                    g.step(s.update(g));
                    hits += g.water.contacts;
                }
                auto d = flat(g.body.pos, to);
                bool ok = g.sailing() && !hits && s.state == ScoutPilot::Hold && d < 4.22 &&
                          std::abs(g.velocity) < 1.45;
                good += ok;
                std::cout << (ok ? "PASS " : "FAIL ") << style << " " << id << " phase " << phase << " state "
                          << int(s.state) << " hits " << hits << " time " << frames / 120. << " miss " << d
                          << " shift " << shift << " v " << maxSpeed << " bank " << bank << "\n";
            }
        }
    }
    std::cout << good << "/" << trips << " channel passages\n";
    return good == trips ? 0 : 1;
}
