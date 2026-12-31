#pragma once
#include "Roads.h"
#include "World.h"

namespace tide {
// One directed service runs on both sides of a graded inter-town road.
// In each town it follows an occupied block back to the opposite lane.
// Knots are measured in metres along the wheel path, including climbs.
struct ServiceRoute {
    struct Knot {
        V p{};
        double s = 0.;
        float yaw = 0., pitch = 0., cap2 = 0.;
    };
    struct Stop {
        double s;
        bool across;
    };
    std::vector<Knot> nodes;
    std::vector<Stop> stops;
    struct Entry {
        V centre, approach;
        double line;
        bool left;
    };
    std::vector<Entry> entries;
    std::array<double, 8> corners{};
    uint32_t key = 0;
    double lap = 0.;
    double cycle(double s) const { return s - floor(s / lap) * lap; }
    Pilot at(double distance, double* speed = nullptr) const;
    Pilot seated(double distance) const;
    double wheel(double distance) const;
    double redLight(double s, double velocity, double epoch) const;
    static std::shared_ptr<const ServiceRoute> make(const RoadNetwork&, const RoadArc&);
};
const std::shared_ptr<const ServiceRoute>* activeService(const Traffic&, uint32_t key);
bool enterService(const Traffic&, ParkedMotor&);
void carryService(const Traffic&, ParkedMotor&, V eye, double dt);
} // namespace tide
