#include "BlockTexture.h"
#include <iostream>
#include <random>
#include <stdexcept>
using namespace tide;
namespace {
using Bytes = std::vector<uint8_t>;
size_t sourcePeak = 0, pixelPeak = 0, cases = 0;
void check(bool pass) {
    if (!pass)
        throw std::runtime_error("Array texture strip regression");
}
template <bool alpha> void roundTrip(int first, int pages) {
    std::mt19937 random(460);
    constexpr int stride = alpha ? 16 : 8, components = alpha ? 4 : 3;
    for (int n = first; n > 0; n /= 2) {
        int pitch = (n + 3) / 4 * stride;
        int layer = pitch * ((n + 3) / 4);
        Bytes source(layer * pages), reference, decoded;
        for (auto& v : source)
            v = uint8_t(random());
        for (int budget : {128 * 1024, 256 * 1024, 512 * 1024}) {
            int consumed = 0;
            blockSpans(n, pages, stride, budget, [&](BlockSpan s) {
                check(s.first * layer + (s.y / 4) * pitch == consumed && s.y % 4 == 0);
                check(s.y + s.height <= n && s.first + s.layers <= pages);
                check(s.height + s.y == n || s.height % 4 == 0);
                check(s.height == n || s.layers == 1);
                check(s.bytes <= budget && s.bytes == ((s.height + 3) / 4) * pitch * s.layers);
                sourcePeak = std::max(sourcePeak, size_t(s.bytes));
                if (budget == 128 * 1024) {
                    unpackBlocks<alpha>(decoded, source.data() + consumed, n, s.layers, s.height);
                    check(decoded.size() == size_t(n) * s.height * components * s.layers);
                    pixelPeak = std::max(pixelPeak, decoded.size());
                    for (int i = 0; i < s.layers; ++i) {
                        if (!s.y)
                            unpackBlocks<alpha>(reference, source.data() + layer * (s.first + i), n, 1);
                        check(!std::memcmp(decoded.data() + size_t(i) * s.height * n * components,
                                           reference.data() + size_t(s.y) * n * components,
                                           size_t(s.height) * n * components));
                    }
                }
                consumed += s.bytes;
                ++cases;
            });
            check(size_t(consumed) == source.size());
        }
    }
}
} // namespace
int main() {
    roundTrip<false>(1024, 32);
    roundTrip<false>(512, 26);
    roundTrip<false>(256, 42);
    roundTrip<true>(512, 5);
    roundTrip<true>(192, 63);
    roundTrip<true>(511, 4);
    check(sourcePeak <= 512 * 1024 && pixelPeak <= 768 * 1024);
    std::cout << cases << " compressed/RGB(A) batches checked, source peak " << sourcePeak
              << " B, decoded peak " << pixelPeak << " B\n";
}
