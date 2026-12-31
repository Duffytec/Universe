#pragma once
#include "World.h"
#include <memory>
namespace tide {
// Commands go through the same wheel, altitude and jet controllers as human
// inputs. Neither a destination nor an active controller is persisted.
struct ScoutPilot {
    enum State { Manual, Climb, Cruise, Brake, Hold, Shoal, Obstacle, LowPower, Yield, Plotting, Lost };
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
        if (chaseOwn)
            return engaged() && g.paired() && g.roadSkin().key == subject.unit.skin.key;
        return engaged() && g.phase == Phase::Ground && carrier == g.mode &&
               (available(g) || carrier == Mode::Car);
    }
    void release() { *this = {}; }
    const char* status() const;
    static const char* waterTarget(const Game&, V);
    const char* engage(Game&, V);
    // Use a traffic identity, never a potentially recycled lane offset.
    MotorTarget subject;
    bool tracking() const { return moving() && bool(subject); }
    double standOff = 19., side = 0., elevation = 0.;
    void orbit(double dx, double dy) {
        side = wrap(side + dx);
        elevation = std::clamp(elevation + dy * 46., -7., 100.);
    }
    void dolly(double y) { standOff = std::clamp(standOff * exp(-.097 * y), 7., 63.); }
    static bool canTrack(const Game& g, const MotorTarget& m) {
        return g.mode == Mode::Drone && m.unit.skin.key.traffic() && m.distance <= 292.;
    }
    const char* follow(Game&, const MotorTarget&);
    // A car-mounted launch uses a second controller, never a second
    // simulation step or camera pass. The wheel pilot remains independent.
    bool chaseOwn = false;
    const char* film(Game&);
    void alongside(Game&, const Control& wheels, const Control& sticks = {}, double dt = tick);
    static Control split(const Game&, Control input, bool driving);
    Control update(const Game&, Control manual = {}, double dt = tick);

  private:
    double survey = 0., clock = 0., waiting = 0., altitude = 0., clear = 0., course = 0., age = 0.;
    double waitUntil = 0.;
    int turnSide = 0, holdSide = 0;
    Control input;
    V travel{};
    int index = -1;
    double bearing = 0., boom = 19.;
    V reference{};
    static const char* preflight(Game&, double range);
    double airClearance(const Game&, bool scan, V dir, double lookAhead, double minimum);
    void pursuit(const Game&, bool scan);
    void air(const Game&, bool survey);
    void boat(const Game&, bool survey);
    double gearTime = 0., limit = 0.;
    int gear = 1;
    std::shared_ptr<struct TrailChart> chart;
    void surveyTrail(const Game&);
    void trail(const Game&, bool scan);
};
} // namespace tide
