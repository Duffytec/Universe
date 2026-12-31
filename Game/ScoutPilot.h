#pragma once
#include "World.h"
#include <memory>
namespace tide {
// Commands go through the same wheel, altitude and jet controllers as human
// inputs. Neither a destination nor an active controller is persisted.
struct ScoutPilot {
    enum State { Manual, Climb, Cruise, Brake, Hold, Shoal, Obstacle, LowPower, Yield, Plotting };
    State state = Manual;
    Mode carrier = Mode::Foot;
    V target{}, start{}, requested{};
    double offset = 0.;
    std::vector<V> waypoints;
    size_t next = 0;
    static bool parkingSpot(const Game&, V&);
    double distance = 0., height = 0., speed = 0.;
    static bool rover(const Game& g) { return g.mode == Mode::Car && (g.site() || g.work.pilot); }
    static bool available(const Game& g) {
        return g.phase == Phase::Ground && (g.mode == Mode::Drone || g.sailing() || rover(g));
    }
    bool engaged() const { return state != Manual; }
    bool moving() const {
        return state == Climb || state == Cruise || state == Brake || state == Yield || state == Plotting;
    }
    bool current(const Game& g) const {
        return engaged() && g.phase == Phase::Ground && carrier == g.mode &&
               (available(g) || carrier == Mode::Car);
    }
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
    double gearTime = 0., limit = 0.;
    int gear = 1;
    std::shared_ptr<struct TrailChart> chart;
    void surveyTrail(const Game&);
    void trail(const Game&, bool scan);
};
} // namespace tide
