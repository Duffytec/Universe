#pragma once
#include "World.h"
#include <memory>
namespace tide {
// Dry mechanical and environmental effects. No audio assets or network access.
struct Mixer {
    Random random{825601};
    int previous = -1;
    double inTunnel = 0, motor = 0, phase = 0, low = 0, mid = 0, wash = 0, steps = 0, impact = 0, rush = 0,
           volume = 0, clock = 0, tyre = 0.;
    double drops = 0., coat = 0., hiss = 0., shower = 0.;
    void fill(int16_t* samples, int count, const Game& game, bool silent, double level = 1.);
};
class Sound {
    struct Output;
    std::unique_ptr<Output> device;

  public:
    Sound();
    ~Sound();
    void update(const Game& game, bool silent, double level = 1.);
    bool available() const { return bool(device); }
};
} // namespace tide
