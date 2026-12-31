#pragma once
#include "Districts.h"
#include <atomic>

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
RoadArc throughRoad(const Town& a, const Town& b);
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
    struct Span {
        int a, b;
        V lo, hi;
        void include(V p) {
            lo.x = std::min(lo.x, p.x);
            lo.z = std::min(lo.z, p.z);
            hi.x = std::max(hi.x, p.x);
            hi.z = std::max(hi.z, p.z);
        }
        double distance2(V p) const {
            double x = std::max({0., lo.x - p.x, p.x - hi.x});
            double z = std::max({0., lo.z - p.z, p.z - hi.z});
            return x * x + z * z;
        }
    };
    struct Vertex {
        int point;
        float error;
        F globe;
    };
    std::vector<Span> bounds, sections;
    std::vector<Vertex> outline;
    enum Reason { None, Distance, Sea, Occupied, Grade, Nowhere, Turning } reason = None;
    const char* refusal() const;
    bool limit = false;
    bool laneCentre = false; // Sampled from an actual marked travel lane.
    bool circuit = false;
    bool pinned = false;
    bool trail = false; // Use off-road speed and clearance constraints.
    V pin{}; // Requested map location before snapping to the drivable road.
    // Signed segments for a slow manoeuvre, sampled at the rear axle.
    // Absent on ordinary itineraries. The destination line stays unchanged.
    struct ExitPoint {
        V rear;
        double yaw;
        int gear;
    };
    std::vector<ExitPoint> departure;
    std::string destination;
    std::vector<V> line;
    std::vector<double> lengths;
    std::vector<Turn> turns;
    bool active() const { return line.size() > 1; }
    V sample(double s) const;
    RoadCue cue(V vehicle, V facing) const;
};
// Capture the path of an individual traffic vehicle before it leaves
// the fleet. J uses it until the driver explicitly selects a destination.
RoadPlan convoyRoute(const struct Traffic&, struct MotorID);
RoadPlan harbourLane(V start);
RoadPlan garageCruise(const struct Game&);
RoadPlan localRoad(std::vector<V> path, bool circuit);
RoadPlan pinnedRoad(std::vector<V> path, V pin, bool lane = false);
RoadPlan pinStreet(V vehicle, V facing, V pin, const std::atomic_bool* stop = nullptr);
// Generated only for a requested preview. x runs from the departure toward
// the destination. Coordinates stay in metres until after origin subtraction.
struct RouteChart {
    static constexpr int width = 120, height = 48, intervals = 192;
    std::vector<uint8_t> shade;
    std::vector<F> bends;
    std::vector<float> profile;
    double north = 0., step = 0.;
    float low = 0.f, high = 0.f;
    bool ready() const { return !shade.empty(); }
    static RouteChart survey(const RoadPlan&, const std::atomic_bool* cancel = nullptr);
};
// Snap the start to the road it actually occupies and the goal to a town.
// With no crosshair, prefer an attainable settlement in front of the car.
RoadPlan planRoad(V vehicle, V facing, V goal, bool autoPick, const std::atomic_bool* cancelled = nullptr);
} // namespace tide
