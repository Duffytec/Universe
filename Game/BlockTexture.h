#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace tide {
// Files are layer-major arrays of 4x4 blocks. Group consecutive layers
// while small, then split large layers on block rows. The last row may
// have a partial block, e.g. the 6x6 tree mip. Visits are in file order.
struct BlockSpan {
    int first, layers, y, height, bytes;
};
template <typename F> void blockSpans(int side, int layers, int blockSize, int budget, F emit) {
    int pitch = (side + 3) / 4 * blockSize;
    int page = pitch * ((side + 3) / 4);
    if (page <= budget) {
        int step = budget / page;
        for (int z = 0; z < layers; z += step) {
            int n = std::min(step, layers - z);
            emit(BlockSpan{z, n, 0, side, page * n});
        }
    } else {
        int step = std::max(1, budget / pitch) * 4;
        for (int z = 0; z < layers; ++z)
            for (int y = 0; y < side; y += step) {
                int h = std::min(step, side - y);
                emit(BlockSpan{z, 1, y, h, pitch * ((h + 3) / 4)});
            }
    }
}

// BC1/BC3 are optional on GL 3.3. Expand just the current strip on software
// renderers and older hardware. Partial edge blocks occur even above level 1
// (the 192-pixel crown atlas has 6x6 and 3x3 mips).
template <bool alpha = false>
void unpackBlocks(std::vector<uint8_t>& pixels, const uint8_t* in, int side, int layers, int rows = 0) {
    if (!rows)
        rows = side;
    constexpr size_t channels = alpha ? 4 : 3;
    pixels.resize(size_t(side) * rows * layers * channels);
    for (int l = 0; l < layers; ++l)
        for (int y = 0; y < rows; y += 4)
            for (int x = 0; x < side; x += 4, in += 8) {
                uint8_t opacity[8]{};
                uint64_t codes = 0;
                if constexpr (alpha) {
                    opacity[0] = in[0];
                    opacity[1] = in[1];
                    int n = in[0] > in[1] ? 7 : 5;
                    opacity[7] = 255;
                    for (int j = 1; j < n; ++j)
                        opacity[j + 1] = uint8_t(((n - j) * in[0] + j * in[1] + n / 2) / n);
                    for (int j = 0; j < 6; ++j)
                        codes |= uint64_t(in[2 + j]) << (8 * j);
                    in += 8;
                }
                unsigned c[2] = {in[0] + 256u * in[1], in[2] + 256u * in[3]};
                uint8_t rgb[4][3]{};
                for (int i = 0; i < 2; i++) {
                    // Replicate the high bits, then round the intermediates.
                    // This avoids a downward bias on every material colour.
                    unsigned r = c[i] >> 11, g = (c[i] >> 5) & 63u, b = c[i] & 31u;
                    rgb[i][0] = uint8_t((r << 3) | (r >> 2));
                    rgb[i][1] = uint8_t((g << 2) | (g >> 4));
                    rgb[i][2] = uint8_t((b << 3) | (b >> 2));
                }
                const bool four = alpha || c[0] > c[1];
                for (int i = 0; i < 3; i++) {
                    rgb[2][i] = four ? (2 * rgb[0][i] + rgb[1][i] + 1) / 3 : (rgb[0][i] + rgb[1][i]) / 2;
                    rgb[3][i] = four ? (rgb[0][i] + 2 * rgb[1][i] + 1) / 3 : 0;
                }
                for (int t = 0; t < 4 && t + y < rows; t++)
                    for (int k = 0; k < 4 && k + x < side; k++) {
                        size_t offset = ((size_t(l) * rows + y + t) * side + x + k) * channels;
                        std::memcpy(pixels.data() + offset, rgb[(in[t + 4] >> (2 * k)) & 3], 3);
                        if constexpr (alpha)
                            pixels[offset + 3] = opacity[(codes >> (3 * (4 * t + k))) & 7];
                    }
            }
}
} // namespace tide
