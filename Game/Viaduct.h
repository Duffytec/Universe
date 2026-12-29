#pragma once
#include "Districts.h"
namespace tide {
// A span references the same double-precision centreline as the road map.
// Keep the seabed separate. Neither the wheels nor a swimmer need a mesh.
struct BridgeSpan {
    V a, b;
    double width; // half of the carriageway, without walkways
    bool first, last;
    int index;
    // Horizontal skew of each joint per metre from the centre line.
    // Adjacent spans meet on the bisector, including on downhill curves.
    double startSkew = 0., endSkew = 0.;
    double depth = 4.9, radius = .73;
    bool flyover = false, clearJoint = false;
    bool pier() const { return !last && !clearJoint; }
    int ties() const { return int((depth - 7.) / 19.); }
    double brace(int i) const { return (depth - 3.) * i / (ties() + 1); }
    static constexpr double lip = 2.14;
    static constexpr double rail = 1.87;
    static constexpr double kerb = .094;
    static constexpr double top = .045;
    static constexpr double thickness = .59;
    V across() const {
        V d = b - a;
        return unit(V{d.z, 0., -d.x});
    }
    V edge(double x, double t) const {
        V w = across(), along{-w.z, 0., w.x};
        return mix(a, b, t) + (w + along * (startSkew * (1. - t) + endSkew * t)) * x;
    }
    V pile(int side) const { return b + across() * (side * width * .598); }
    double opening(double t) const {
        if (!first && !last)
            return 1.;
        double near = std::min(first ? t : 1., last ? 1. - t : 1.);
        return smooth((near * flat(a, b) - 1.1) / 8.9);
    }
};
double bridgeCeiling(V centre, double radius);
struct Pier {
    V centre;
    double radius;
};
int crossingPiles(V p, double radius, std::array<Pier, 8>& result);
std::vector<BridgeSpan> nearbyBridges(V eye, double range);
// Flexible marker posts use the midpoint of the surveyed road chords.
// Only the owning 3 km page emits an anchor, even along a page boundary.
struct RoadMarker {
    V point, across;
    int side;
};
std::vector<RoadMarker> vergeMarkers(V eye, double range);
} // namespace tide
