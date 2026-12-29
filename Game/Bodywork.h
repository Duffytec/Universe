#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace tide {
// Eight peak crush values per interchangeable shell. Velocities are
// metres per second, directions point outwards from the player's car.
// The two halves of an end panel share a centred impact. A glancing
// contact loads just the near corner. Tyres and the survival cell stay rigid.
struct Bodywork {
    enum Panel { FrontLeft, FrontRight, RearLeft, RearRight, LeftFront, LeftBack, RightFront, RightBack };
    std::array<uint8_t, 8> dent{};
    int peak() const { return *std::max_element(dent.begin(), dent.end()); }
    bool strike(double speed, double across, double along, double x, double z) {
        // A soft bumper absorbs parking taps. Above that use an energy
        // threshold and bounded crush, retaining the worst excursion.
        constexpr double soft = 3.25, hard = 21.;
        if (!(speed > soft))
            return false;
        const double energy = std::clamp((speed * speed - soft * soft) / (hard * hard - soft * soft), 0., 1.);
        double severity = 255. * std::sqrt(energy);
        bool changed = false;
        auto raise = [&](int id, double value) {
            int next = int(std::clamp(value, 0., 255.) + .5);
            if (next > dent[id]) {
                dent[id] = uint8_t(next);
                changed = true;
            }
        };
        auto press = [&](int first, double force, double at) {
            raise(first, force * (1. - std::max(at, 0.) * 1.25));
            raise(first + 1, force * (1. + std::min(at, 0.) * 1.25));
        };
        press(along > 0. ? FrontLeft : RearLeft, severity * std::abs(along), x);
        press(across > 0. ? RightFront : LeftFront, severity * std::abs(across), -z);
        return changed;
    }
};
static_assert(sizeof(Bodywork) == 8);
} // namespace tide
