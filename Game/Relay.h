#pragma once
#include <array>
#include <cstdint>
#include <filesystem>

namespace tide {
// A local four-action courier. No filesystem work in step(), no networking.
// Parameters shared across the four directions let a small trial generalize.
struct Relay {
    using Features = std::array<double, 4>;
    static constexpr int horizon = 28;
    struct Transition {
        Features score;
        double reward;
    };
    bool enabled = false;
    int x = 0, z = 0, tx = 3, tz = 7, px = 0, pz = 0, last = -1, steps = 0, episodes = 0, success = 0;
    double fraction = 0;
    uint32_t seed = 5731;
    std::array<Transition, horizon> history{};
    Features weights{}, gradient{}, before{};
    void step(double dt);
    void decide();
    bool write(const std::filesystem::path& file) const;
};
} // namespace tide
