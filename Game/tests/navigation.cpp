#include "World.h"
#include "Optics.h"
#include "Sound.h"
#include <iostream>
#include <cstdlib>

using namespace tide;
#define VERIFY(x)                                                                                              \
    do {                                                                                                       \
        if (!(x)) {                                                                                            \
            std::cerr << __LINE__ << " failed: " << #x << "\n";                                                \
            return 1;                                                                                          \
        }                                                                                                      \
    } while (0)
int main() {
    Random rng{48151u};
    int bad = 0;
    for (int n = 0; n < 300; n++) {
        Game g;
        g.stage = 5;
        g.system = 1;
        g.board();
        g.phase = Phase::Space;
        g.autoNav = true;
        g.boost = n % 3 == 0;
        g.toGate = n % 2 == 1;
        V dir = unit(V(rng.range(-1, 1), rng.range(-1, 1), rng.range(-1, 1)));
        g.ship.pos = core + dir * rng.range(radius + 2., 3995.);
        if (n < 24)
            g.ship.pos = gate + dir * (throat + .2);
        if (n == 0)
            g.ship.pos = gate + unit(gate - landing) * (throat + .2);
        if (n == 1)
            g.ship.pos = core - V(0, radius + 4., 0);
        if (length(g.ship.pos - gate) < throat + .02)
            continue;
        auto start = g.ship.pos;
        bool targetGate = g.toGate;
        for (int i = 0; i < 120 * 145 && (g.autoNav || g.transit()); i++) {
            g.step({});
            if (g.orbit())
                VERIFY(length(g.ship.pos - core) >= radius + 1.99);
        }
        bool pass = targetGate ? (g.trips == 1 && g.system == 0 && g.deep())
                               : (!g.trips && g.phase == Phase::Descending);
        if (!pass) {
            if (bad < 6)
                std::cerr << n << " from " << start.x << " " << start.y << " " << start.z << " to "
                          << g.ship.pos.x << " " << g.ship.pos.y << " " << g.ship.pos.z << ", trips " << g.trips
                          << "\n";
            bad++;
        }
    }
    std::cout << "300 navigation cases, " << bad << " failures\n";
    VERIFY(!bad);
    auto table = opticalTable();
    double critical = asin(3 * sqrt(3.) * sqrt(1. - 2. / orbitM) / orbitM);
    for (int i = 0; i < columns; i++) {
        double a = pi * (i + .5) / columns;
        if (a < critical - .005)
            VERIFY(table[angles * columns + i] < 0.);
        if (a > critical + .02)
            VERIFY(table[angles * columns + i] > 0.);
        for (int j = 0; j < angles; j++) {
            auto u = table[j * columns + i];
            VERIFY(u >= 0 && u <= .5);
        }
    }
    Game g;
    g.charge = 32;
    g.work.store = battery();
    g.command(Command::Battery);
    VERIFY(g.work.store.batches(battery()) == 0 && g.charge == 87);
    g.earth = 5.3 * 3600;
    g.body.pos = fabricator + V(2, 0, 0);
    g.command(Command::Use);
    VERIFY(g.work.store.batches(battery()) == 4 && g.pendingCells() == 0);
    g.command(Command::Use);
    g.command(Command::Use);
    VERIFY(g.work.store.batches(battery()) == 4);
    Traffic traffic;
    for (int i = 0; i < 1200; i++) {
        traffic.update(.1, {12, 0, 10}, {14, 0, 12});
        for (int j = 0; j < Traffic::count; j++) {
            auto a = traffic.pose(j), b = traffic.pose((j + 1) % Traffic::count);
            VERIFY(flat(a.pos, b.pos) > 4.65);
            if (i > 25)
                VERIFY(flat(a.pos, {12, 0, 10}) > 2.8);
        }
    }
    Mixer mixer;
    std::array<int16_t, 24000> signal;
    mixer.fill(signal.data(), signal.size(), g, false);
    int peak = 0;
    for (auto sample : signal)
        peak = std::max(peak, std::abs(int(sample)));
    VERIFY(peak > 100 && peak < 30000);
    mixer.fill(signal.data(), signal.size(), g, true);
    VERIFY(signal.back() == 0);
    std::cout << "Optical table, audio range and mute OK\n";
}
