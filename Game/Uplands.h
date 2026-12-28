#pragma once
#include <cstdint>
#include <iosfwd>
#include <vector>

namespace tide {
// Ground envelope in metres, addressed by local east / south offsets.
// Keep just the packed bytes for places the player has not visited.
struct Uplands {
    uint8_t edge = 0;
    int16_t first = 0;
    std::vector<uint8_t> packed;
    void read(std::istream&);
    int pitch() const { return edge == 97 ? 192 : edge == 49 ? 384 : 768; }
    void expand(std::vector<int16_t>& heights) const;
    double sample(double east, double south, double coarse, double& weight) const;
};
} // namespace tide
