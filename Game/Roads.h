#pragma once
#include "Districts.h"

namespace tide {
// Shared centreline. Each non-trunk arc starts and ends at the boundary
// of its towns. The arterial streets inside the two towns join their hubs.
struct RoadArc {
    int a = -1, b = -1;
    double width = 0.;
    std::vector<V> path;
    void segment(V start, V end, double w) {
        if (path.empty()) {
            width = w;
            path.push_back(start);
        }
        path.push_back(end);
    }
};
struct RoadNetwork {
    std::vector<Town> towns;
    std::vector<RoadArc> routes;
};
RoadNetwork roadNetwork(V origin, double range);
std::vector<Link> mapLines(const RoadNetwork&, V centre, double range, double tolerance = 0.);
struct RoadCue {
    V closest{}, direction{};
    double off = 0., distance = 0., progress = 0., remaining = 0., angle = 0., curveSpeed = 0.;
    bool arrived = false, reverse = false;
};
struct RoadPlan {
    struct Turn {
        double offset = 0., angle = 0., speed = 0.;
    };
    std::string destination;
    std::vector<V> line;
    std::vector<double> lengths;
    std::vector<Turn> turns;
    bool active() const { return line.size() > 1; }
    V sample(double s) const;
    RoadCue cue(V vehicle, V facing) const;
};
// Snap the start to the road it actually occupies and the goal to a town.
// With no crosshair, prefer an attainable settlement in front of the car.
RoadPlan planRoad(V vehicle, V facing, V goal, bool autoPick);
} // namespace tide
