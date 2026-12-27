#pragma once
#include "World.h"
namespace tide {
// The planner is paused. Dragging the camera, reading a tooltip and
// rendering subsequent frames must never repeat a lunar transfer solve.
struct Preview {
    struct Sample {
        KeplerState state{};
        V plot{};
        double fuel = 0.;
        int primary = 0;
        bool firing = false;
    };
    struct Leg {
        static constexpr int steps = 340;
        std::array<V, steps + 1> position{};
        double start = 0, duration = 0;
        int end = 0;
        bool impact = false;
    };
    std::array<Leg, Route::limit + 1> path{};
    std::array<V, 361> lunarTrack{};
    std::array<V, 257> transferred{};
    int samples = 0;
    double endOfCoast = Route::horizon;
    Projection model;
    MoonPass moon;
    std::array<KeplerState, Route::limit> at{}, out{};
    bool valid = false, finite = false, lunar = false;
    double earth = 0., horizon = 0., arrival = 0., cutoff = 0., span = 0.;
    // True only if the geometry was rebuilt.
    bool refresh(const Game& g, bool continuous, bool requestMoon);
    Sample sample(double seconds) const;
    bool returning() const { return lunar && moon.patch.found; }
    V plot(V pos, double time) const;
    V moonAt(double time) const { return frame.local(moonOffset(earth + time)); }

  private:
    EarthFrame frame{};
    Orbit flight{};
    KeplerState initial{};
    bool boost = false, requested = false, thrust = false;
    int primary = -1;
    bool matches(const Game& g, bool continuous, bool requestMoon, KeplerState p) const;
    void arc(int i, KeplerState begin, double start, double end);
};
} // namespace tide
