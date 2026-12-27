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
    need(!a.active() && a.h.empty(), "dry grid");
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
    for (float h : a.h)
        need(std::abs(h) <= .19, "stability");
    sources = {};
    for (int i = 0; i < 180; i++)
        a.update(at, 0, sources, Ripples::interval);
    need(!a.active() && a.sample(at.x, at.z) == 0., "sleep");
}