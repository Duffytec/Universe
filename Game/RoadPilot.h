#pragma once
#include "World.h"
#include "Roads.h"

namespace tide {
// Lives beside the selected itinerary. Loading a save and changing
// vehicles always leave the controls with the human driver.
struct RoadPilot {
    enum State { Manual, Cruise, Manoeuvre, Lights, Following, Crossing, Arrived, Blocked, Departing };
    State state = Manual;
    bool queued = false, trail = false;
    double progress = 0., target = 0., error = 0.;
    double lateral = 0., heading = 0., senseIn = 0., steerIn = 0.;
    int strokes = 0, indicator = 0;
    // The steering controller and the optional projected directions use
    // the same traffic side, lane width and circular junction fillets.
    static V along(const RoadPlan&, double s, V& forward);
    static bool takeover(const Control& c);
    bool engaged() const { return state != Manual; }
    bool moving() const { return engaged() && state != Arrived && state != Blocked; }
    // Pace assistance keeps speed and headway, never steers.
    bool pacing() const { return setKph > 0; }
    bool adjustPace(const Game&, int steps);
    int setKph = 0;
    bool overriding = false;
    double leadGap = 0.;
    bool engage(const Game&, const RoadPlan&);
    void release() { *this = {}; }
    const char* status() const;
    Control update(const Game&, const RoadPlan&, Control manual = {}, double dt = tick);

  private:
    int paceBody = -1;
    MotorID paceVehicle;
    double integral = 0.;
    Control matchPace(const Game&, Control, double dt);
    State obstacle = Cruise;
    Town city;
    V at{1.e9, 1.e9, 1.e9}, origin{}, across{}, turnEnd{};
    double lane = 1.51, steer = 0., limit = 0., caution = 0., stopped = 0., stuck = 0.;
    double street = 0., direction = 0., stroke = 0., gearHold = 0., slow = 0.;
    bool backing = false, reversing = false;
    size_t exitStep = 1;
    double changeDelay = 0., waitForGap = 0.;
    Control exitBay(const Game&, const RoadPlan&, double dt);
    void observe(const Game&, const RoadPlan&, const RoadCue&);
    void follow(const Game&, const RoadPlan&, const RoadCue&);
    void threePoint(const Game& g, const RoadPlan&, double dt);
};
} // namespace tide
