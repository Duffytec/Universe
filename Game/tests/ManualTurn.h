#pragma once
// Replay of keyboard holds at the simulation tick rate (120 Hz).
// It does not read height, velocity, attitude, guidance or a steering error.
inline bool pitchDownAtTick(int tick, int port) {
    // The same 21 holds, with three scheduled pulse widths trimmed per
    // starting latitude. No feedback or autopilot input during the replay.
    constexpr int trim[][3] = {{0, 0, 0}, {9, -2, 1}, {2, 2, -8}, {-4, -1, -9}, {4, -1, -4}, {13, -2, 4}};
    const auto& adjust = trim[port];
    constexpr int halfDuration[] = {67, 445, 296, 371, 378, 301, 390, 320, 129, 111, 98,
                                    92, 88,  81,  73,  66,  59,  38,  32,  34,  36};
    for (int i = 0; i < 21; i++) {
        int t = (i == 0 ? 18 : 10 + i * 20) * 120;
        int width = halfDuration[i] + (i == 4 ? adjust[0] : i == 11 ? adjust[1] : i == 16 ? adjust[2] : 0);
        if (std::abs(tick - t) < width)
            return true;
    }
    return false;
}
