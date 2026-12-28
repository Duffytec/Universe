#pragma once
// Replay of keyboard holds at the simulation tick rate (120 Hz).
// It does not read height, velocity, attitude, guidance or a steering error.
inline bool pitchDownAtTick(int tick) {
    constexpr int halfDuration[] = {67, 445, 296, 371, 378, 301, 390, 320, 129, 111, 98,
                                    92, 88,  81,  73,  66,  59,  38,  32,  34,  36};
    for (int i = 0; i < 21; i++) {
        int t = (i == 0 ? 18 : 10 + i * 20) * 120;
        if (std::abs(tick - t) < halfDuration[i])
            return true;
    }
    return false;
}
