#pragma once
#include "World.h"
namespace tide {
// Commands go through the same altitude controller or pair of impellers as
// hand flying. Neither a destination nor an active controller is persisted.
struct ScoutPilot {
    enum State { Manual, Climb, Cruise, Brake, Hold, Shoal, Obstacle, LowPower, Yield };
    State state = Manual;
    Mode carrier = Mode::Foot;
    V target{}, start{};
    double distance = 0., height = 0., speed = 0.;
    static bool available(const Game& g) {
        return g.phase == Phase::Ground && (g.mode == Mode::Drone || g.sailing());
    }
    bool engaged() const { return state != Manual; }
    bool moving() const { return state == Climb || state == Cruise || state == Brake || state == Yield; }
    bool current(const Game& g) const { return engaged() && available(g) && carrier == g.mode; }
    void release() { *this = {}; }
    const char* status() const;
    static const char* waterTarget(const Game&, V);
    const char* engage(Game&, V);
    Control update(const Game&, Control manual = {}, double dt = tick);

  private:
    double survey = 0., clock = 0., waiting = 0., altitude = 0., clear = 0., course = 0., age = 0.;
    double waitUntil = 0.;
    int turnSide = 0, holdSide = 0;
    Control input;
    void air(const Game&, bool survey);
    void boat(const Game&, bool survey);
};
} // namespace tide
