#include "World.h"
#include "Landscape.h"
#include <iomanip>
#include <sstream>
#include <iostream>
#include <fstream>
using namespace tide;
namespace fs = std::filesystem;
static void check(bool ok, const char* tag) {
    if (!ok) {
        std::cerr << tag << '\n';
        std::exit(1);
    }
}
int main(int argc, char** argv) {
    if (argc < 2)
        return 2;
    loadRelief(argv[1]);
    int deliveries = 0, longest = 0;
    Relay base;
    check(!base.recorded() && !base.destination(13) && !base.destination(0) && !base.destination(-1) &&
              !base.destination(32),
          "bad address");
    for (int i = 0; i < 32; ++i)
        for (int j = 0; j < 32; ++j) {
            Relay r;
            r.px = r.x = i % 4;
            r.pz = r.z = i / 4;
            if (!Relay::open(r.x, r.z) || !r.destination(j))
                continue;
            r.set(Relay::Route);
            std::array<int, Relay::cells> path;
            int n = r.path(path), d = std::abs(r.x - r.tx) + std::abs(r.z - r.tz);
            bool obstruction = (r.x == 1 && r.tx == 1 && (r.z - 3) * (r.tz - 3) < 0) ||
                               (r.z == 3 && r.tz == 3 && (r.x - 1) * (r.tx - 1) < 0);
            check(n == d + 2 * obstruction && n > 0, "not shortest route");
            longest = std::max(n, longest);
            for (int k = 0; k < n; ++k) {
                r.step(.25);
                check(Relay::id(r.x, r.z) == path[k] && !r.episodes && !r.steps && r.fraction <= 1.,
                      "left route");
                check(Relay::open(r.x, r.z) && std::isfinite(r.yaw()) && std::abs(r.u() - r.x) < 1.e-8,
                      "bad pose");
            }
            check(r.delivered == 1, "destination");
            ++deliveries;
        }
    check(deliveries == 930, "pairs");
    Relay c;
    c.set(Relay::Learn);
    for (int i = 0; i < 500; ++i)
        c.step(.25);
    check(c.episodes && c.success, "policy");
    auto gradient = c.gradient, before = c.weights;
    c.steer(1);
    for (int i = 0; i < 240; ++i)
        c.step(1. / 120.);
    check(!c.enabled && !c.steps && c.weights == before && c.gradient == gradient, "manual changed policy");
    c.set(Relay::Evaluate);
    auto state = c;
    for (int i = 0; i < 1600; ++i)
        c.step(.25);
    check(c.trials > 0 && c.episodes == state.episodes && c.weights == before && c.gradient == gradient &&
              c.seed == state.seed && c.wins == state.wins,
          "probe changed model");
    int evaluations = c.trials;
    fs::path file = "courier-check.relay", slot = "courier-check.sav";
    auto write = [&](const char* line) { std::ofstream(file, std::ios::trunc) << line << '\n'; };
    for (auto line : {"foreign 1 2 3 4", "harbour-relay-v1 -5 1 2 0", "harbour-relay-v1 nan 0 0 0",
                      "harbour-relay-v1 1 2 3 -1 x", "harbour-relay-v1 1 .03"}) {
        write(line);
        check(!c.importWeights(file) && c.weights == before && c.gradient == gradient, "malformed import");
    }
    write("harbour-relay-v1 3.1 -1.941 .52 -.08");
    check(c.importWeights(file) && !c.enabled && c.episodes == 0 && c.weights[0] == 3.1 && c.recorded() &&
              !c.write("relay-empty.json"),
          "valid import");
    fs::remove(file);
    auto g = std::make_unique<Game>();
    g->relay = c;
    auto recover = [&]() {
        auto p = std::make_unique<Game>();
        check(g->save(slot, true) && p->load(slot), "v42 save load");
        auto& a = g->relay;
        auto& b = p->relay;
        check(!b.connected && b.mode() == Relay::Manual && !b.steps && a.weights == b.weights &&
                  a.gradient == b.gradient && a.episodes == b.episodes && a.seed == b.seed && a.wins == b.wins,
              "checkpoint state");
        g = std::move(p);
    };
    recover();
    g->relay.set(Relay::Learn);
    g->relay.connected = true;
    for (int i = 0; i < 5000; ++i)
        g->step({});
    int trained = g->relay.episodes;
    check(trained > 0, "real simulation");
    recover();
    for (int i = 0; i < 1000; ++i)
        g->step({});
    check(g->relay.episodes == trained, "implicit restart");
    g->relay.set(Relay::Learn);
    for (int i = 0; i < 1000; ++i)
        g->step({});
    check(g->relay.episodes > trained, "resume");
    recover();
    for (auto line : {"YARD1 1 3 3 7 31 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0",
                      "YARD1 0 0 3 7 31 0 0 1 2 1 0 0 0 0 0 0 0 0 0 0 0 0",
                      "YARD1 0 0 3 7 31 0 0 1 1 1 0 0 0 0 0 0 0 0 .01 0 0 0",
                      "YARD1 0 0 3 7 31 0 0 0 0 1 0 0 0 0 0 0 0 0 0 0 0 0"}) {
        auto saved = g->relay;
        std::istringstream in(line);
        check(!g->relay.load(in) && saved.weights == g->relay.weights, "bad checkpoint");
    }
    fs::remove(slot);
    std::cout << "Yard pairs " << deliveries << " longest " << longest << ", trials " << evaluations
              << " updates " << trained << " -> " << g->relay.episodes << " checkpoints and consent OK\n";
}
