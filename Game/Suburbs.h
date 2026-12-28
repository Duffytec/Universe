#pragma once
#include "Districts.h"
#include <memory>
namespace tide {
constexpr double fringeWidth = 427.;
constexpr double laneWidth = 3.07;
struct SideStreet {
    std::vector<V> path;
    int parent = -1, end = -1; // A cross street terminates at path[end] of parent.
};
struct Residence {
    Parcel lot;
    V u, v; // local width and depth. The front faces -v, towards the road.
    V verge;
    double angle() const { return std::atan2(u.z, u.x); }
};
struct Suburb {
    std::vector<SideStreet> streets;
    std::vector<Residence> plots;
    size_t bends = 0;
};
inline bool residential(const Town& t) {
    return t.exists() && (t.place >= 0 || (t.field >= 0 && t.nx + t.nz > 13)) && std::max(t.nx, t.nz) >= 3 &&
           flat(t.p, {}) > 23100.;
}
// One immutable neighbourhood shared by physics, terrain, map and geometry.
std::shared_ptr<const Suburb> suburbs(const Town&);
} // namespace tide
