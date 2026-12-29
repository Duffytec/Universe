#pragma once
#include "Districts.h"

namespace tide {
// A data row names one 3 km terrain cell and one of sixteen orientations
// within a right angle. Its position, width, lots and roads use the same
// sampler as every other settlement.
constexpr unsigned trailKey(int i, int j) {
    return (unsigned(j + 8192) << 18) | (unsigned(i + 8192) << 4);
}
Town roadsideJunction(double draw);
Town roadsideSite(int i, int j, unsigned bearing);
bool passable(const Town&, const Town&);
void loadRoadside(const std::filesystem::path& root);
} // namespace tide
