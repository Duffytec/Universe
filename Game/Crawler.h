#pragma once
#include "Basis.h"
namespace tide {
// Dimensions in the source vehicle frame, metres. The service vehicle
// is fitted lengthwise to the 4.63 m salvage envelope.
struct Crawler {
    static constexpr int links = 42;
    static constexpr double front = -1.50, back = 1.45, height = .46, radius = .40;
    static constexpr double straight = back - front, half = straight + pi * radius;
    static constexpr double pitch = half * 2. / links;
    static constexpr double length = half * 2. * (4.63 / 5.26);
    static constexpr double sample = front + 7. * pitch;
    // Piecewise straight and circular chain runs. d is in [0,2*half).
    struct Shoe {
        double z, cosine, sine;
    };
    static Shoe shoe(double d) {
        bool reverse = d >= half;
        if (reverse)
            d -= half;
        if (d < straight)
            return {reverse ? back - d : front + d, reverse ? -1. : 1., 0.};
        double a = (d - straight) / radius + (reverse ? pi : 0.);
        return {reverse ? front : back, std::cos(a), std::sin(a)};
    }
    static constexpr double gauge = .99 * (2.61 / 3.56);
};
} // namespace tide
