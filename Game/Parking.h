#pragma once
#include "World.h"
#include "Roads.h"
namespace tide {
// A snapshot for the route worker. Hold no references to the render cache
// or mutable traffic. Moving obstacles are tested by the live controller.
struct Departure {
    Pilot car;
    Fleet fleet;
    uint32_t taken;
    std::vector<Body> blocks;
    double axle;
    explicit Departure(const Game& g)
        : car(g.car), fleet(g.traffic.fleet), taken(g.taken), blocks(g.blocks),
          axle(g.runningGear().halfBase * 1.044) {}
    RoadPlan coachTrail(V pin, const std::atomic_bool* stop) const;
    bool alignTrail(RoadPlan&, const std::atomic_bool* stop) const;
    RoadPlan acrossCountry(V pin, const std::atomic_bool* stop = nullptr) const;
    RoadPlan plan(V target, bool pick, const std::atomic_bool* stop = nullptr, bool pinned = false) const;
};
} // namespace tide
