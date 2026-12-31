#pragma once
#include "World.h"

namespace tide {
// Distances measured outward from the visible body. The central rear
// camera keeps its separate, depth-derived reading.
struct ParkingSense {
    // Left to right across each bumper, then front to back down each side.
    enum Index { Nose = 0, Tail = 3, Left = 6, Right = 10, LF = 14, RF, LR, RR, Count };
    static constexpr double reach = 2.70, clear = 8.;
    struct Result {
        std::array<double, Count> gap;
        int swing = 0; // -1/+1 when reversing 1.6 m sweeps the front corner into a solid.
        Result() { gap.fill(clear); }
        int closest() const {
            auto i = std::min_element(gap.begin(), gap.end());
            return *i < reach ? int(i - gap.begin()) : -1;
        }
    };
    Result scan(const Game&, double halfWidth, double halfLength, double bend);

  private:
    Result fixed;
    V origin{};
    double clock = -1.e10, yaw = 0., slope = 0., bank = 0., width = 0., depth = 0., curve = 0.;
    int site = -1;
};
} // namespace tide
