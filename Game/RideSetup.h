#pragma once
#include <array>
#include <cstdint>

namespace tide {
// Per-chassis driver settings. A centred control is exactly the original
// pedal or stick response. No vehicle or route copies belong to traffic.
struct RideSetup {
    static constexpr int steps = 7, zero = steps / 2;
    std::array<int8_t, 4> step{};
    bool changed() const { return step[0] || step[1] || step[2] || step[3]; }
    // Wheel torque and the constant-power region can be set separately.
    // Acceleration is still limited by normal loads and the tyre solver.
    static constexpr double motor[steps]{.55, .70, .85, 1., 1.32, 1.78, 2.35};
    static constexpr double response[steps]{.52, .68, .84, 1., 1.21, 1.48, 1.83};
    static constexpr double balance[steps]{0., .18, .32, .435, .56, .75, 1.};
    double power() const { return motor[step[0] + zero]; }
    double torque() const { return motor[step[1] + zero]; }
    double rack() const { return response[step[2] + zero]; }
    double forward() const { return balance[step[3] + zero]; }

    // Flight settings target the controller, never multiply actual thrust
    // or angular velocity. The four loaded motors must meet the request.
    double horizontal() const { return response[step[0] + zero]; }
    double vertical() const { return response[step[1] + zero]; }
    double lean() const { return 1. + .135 * step[2]; }
    double rates() const { return response[step[3] + zero]; }
};
static_assert(sizeof(RideSetup) == 4);
} // namespace tide
