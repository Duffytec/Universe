#include "World.h"
#include <iostream>
#include <stdexcept>
using namespace tide;
void need(bool x, const char* what) {
    if (!x)
        throw std::runtime_error(what);
}
int main() {
    Ripples a;
    WaterFrame sources;
    V at{10463954., 0., -1320329.};
    a.update(at, 0, sources, .04);
    need(!a.active() && a.cells.empty(), "dry grid");
    a.centre(at, 0);
    a.impulse(at, {0, -6., 0}, .68, 1.);
    double high = 0., travel = 0.;
    for (int i = 0; i < 85; i++) {
        a.update(at, 0, sources, Ripples::interval);
        auto sample = a.sample(at.x + 3., at.z);
        if (std::abs(sample) > high) {
            high = fabs(sample);
            travel = i * Ripples::interval;
        }
    }
    std::cout << "3m pulse " << high * 1000 << "mm, at " << travel << "s, center " << a.sample(at.x, at.z)
              << "m" << std::endl;
    need(high > .0001 && travel > .4 && travel < 1.25, "propagation");
    sources.add(at, at, .61, .9, {2.4, -.64, .15});
    for (int i = 0; i < 234; ++i)
        a.update(at, 0, sources, Ripples::interval);
    std::array<double, 9> before{};
    for (int i = 0; i < 9; i++)
        before[i] = a.sample(at.x - 1. + .25 * i, at.z + .52);
    for (V offset : {V(1.7, 0., 1.6), V(-2., 0., 1.9), V(-2., 0., -1.8), V(1.69, 0., -1.66)}) {
        a.centre(at + offset, 0);
        for (int i = 0; i < 9; i++)
            need(fabs(before[i] - a.sample(at.x - 1. + .25 * i, at.z + .52)) < .00001, "scroll");
    }
    std::cout << "forward height " << before[8] * 1000 << "mm vs aft " << before[0] * 1000 << "mm" << std::endl;
    need(before[8] > before[0], "bow");
    float peak = 0.f;
    for (auto cell : a.cells) {
        need(std::abs(cell.height) <= .19 && cell.foam >= 0.f && cell.foam <= 1.f, "stability");
        peak = std::max(peak, cell.foam);
    }
    need(peak > .22f, "aeration");
    sources = {};
    for (int i = 0; i < 40; i++)
        a.update(at, 0, sources, Ripples::interval);
    float faded = 0.f;
    for (auto cell : a.cells)
        faded = std::max(faded, cell.foam);
    need(faded > .36 * peak && faded < .44 * peak, "foam decay");
    std::cout << "Foam " << peak << " -> " << faded << " in one second\n";
    sources = {};
    for (int i = 0; i < 180; i++)
        a.update(at, 0, sources, Ripples::interval);
    need(!a.active() && a.sample(at.x, at.z) == 0., "sleep");
    // The foam and spray are passive. Even at full throttle their presence
    // cannot alter the pressure field, or the velocity of a passing swimmer.
    Ripples jet, body;
    WaterFrame pumps, control;
    for (int i = 0; i < 8; ++i) {
        V p = at + V(.27 * i, 0., 0.);
        pumps.add(at, p, .36, .84, {.1, 0., -6.}, WaterFrame::Nozzle, .12);
        control.add(at, p, .36, .84, {.1, 0., -6.});
    }
    for (int i = 0; i < 27; ++i) {
        jet.update(at, 0, pumps, Ripples::interval);
        body.update(at, 0, control, Ripples::interval);
    }
    need(jet.bursts == Ripples::capacity && !body.bursts, "bounded near spray");
    need(jet.v == body.v, "passive tracers");
    for (int k = 0; k < Ripples::total; ++k)
        need(jet.cells[k].height == body.cells[k].height, "unchanged elevation");
    for (int i = 0; i < 16; ++i)
        jet.update(at, 0, sources, Ripples::interval);
    need(!jet.bursts && jet.active(), "spray settles before wave");
    jet.update(at, 0, pumps, Ripples::interval);
    need(jet.bursts > 0, "resume");
    jet.centre(at + V(72., 0., 0.), 0);
    need(!jet.bursts, "reset on teleport");
    WaterFrame strike;
    strike.add(at, at + V(19., 0., 0.), 1.6, 1.2, {2., -3., 4.}, WaterFrame::Bow, .51);
    Ripples ridge;
    for (int j = 0; j < 22; ++j)
        ridge.update(at, 1, strike, Ripples::interval);
    need(!ridge.active() && ridge.cells.empty() && ridge.bursts == 16,
         "distant hull spray without pressure grid");
    for (int j = 0; j < 18; ++j)
        ridge.update(at, 1, sources, Ripples::interval);
    need(!ridge.bursts && !ridge.active(), "distant spray sleeps");
}