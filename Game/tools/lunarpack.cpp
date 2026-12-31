// Offline lossless encoder for tools/selene.py. Full BC4 input remains
// untouched. Reopen through the actual streaming decoder before publishing.
#include "LunarLight.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace tide;
namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

namespace {
void check(bool ok) {
    if (!ok)
        throw std::runtime_error("Lunar lighting pack mismatch");
}
Bytes load(const fs::path& name, size_t length) {
    std::ifstream input(name, std::ios::binary);
    Bytes b(length);
    check(input.read(reinterpret_cast<char*>(b.data()), length) && input.peek() == EOF);
    return b;
}
void encode(const uint8_t* src, const uint8_t* guess, std::ostream& out) {
    Bytes stream;
    for (size_t i = 0; i < LunarNormals::bytes; i += 64) {
        size_t m = stream.size();
        stream.push_back(0);
        for (int a = 0; a < 8; ++a) {
            size_t p = i + 8 * a;
            if (!std::memcmp(src + p, guess + p, 8))
                continue;
            stream[m] |= uint8_t(1u << a);
            size_t k = stream.size();
            stream.push_back(0);
            for (int b = 0; b < 8; ++b) {
                if (src[p + b] == guess[p + b])
                    continue;
                stream[k] |= uint8_t(1u << b);
                stream.push_back(src[p + b]);
            }
        }
    }
    auto n = uint32_t(stream.size());
    out.write(reinterpret_cast<const char*>(&n), 4);
    out.write(reinterpret_cast<const char*>(stream.data()), n);
}
} // namespace

int main(int argc, char** argv) try {
    if (argc != 4) {
        std::cerr << "lunar_pack lola.bin full-selene.bin output.bin\n";
        return 2;
    }
    auto raw = load(argv[1], 8 + 68 * 720 * 360);
    check(!std::memcmp(raw.data(), "FTLOLA01", 8));
    auto atlas = load(argv[2], LunarLight::full);
    fs::path output = argv[3];
    if (fs::exists(output)) {
        std::cerr << "Choose an unused output path.\n";
        return 1;
    }
    std::ofstream out(output, std::ios::binary);
    out.write(LunarLight::magic, 8);
    auto protect = [&out](const uint8_t* pixels, size_t bytes) {
        uint64_t sum = LunarLight::checksum(pixels, bytes);
        out.write(reinterpret_cast<const char*>(&sum), sizeof sum);
    };
    size_t prefix = 0;
    for (int level = 12; level >= 0; --level) {
        int w = 4096 >> level, h = std::max(1, 2048 >> level);
        for (int layer = 0; layer < (level ? 3 : 1); ++layer)
            for (int y = 0; y < h; y += 128) {
                size_t n = LunarLight::blockBytes(w, std::min(h - y, 128));
                check(prefix + n <= LunarLight::prefix);
                const auto* p = atlas.data() + prefix;
                out.write(reinterpret_cast<const char*>(p), n);
                protect(p, n);
                prefix += n;
            }
    }
    check(prefix == LunarLight::prefix);
    LunarNormals model(raw.data() + 8);
    Bytes exact(LunarNormals::bytes), guess(exact.size());
    const size_t length = exact.size() / 2;
    for (int j = 0; j < 16; ++j) {
        model.next(guess.data());
        const auto* data = atlas.data() + LunarLight::prefix + j * length;
        std::memcpy(exact.data(), data, length);
        std::memcpy(exact.data() + length, data + 16 * length, length);
        encode(exact.data(), guess.data(), out);
        protect(exact.data(), exact.size());
    }
    out.close();
    check(bool(out));
    auto start = std::chrono::steady_clock::now();
    LunarLight reader(output, raw.data() + 8);
    size_t restored = 0, peak = 0;
    int batches = 0;
    while (auto packet = reader.poll(true)) {
        ++batches;
        peak = std::max(peak, packet->size);
        for (int i = 0; i < packet->count; ++i) {
            auto& strip = packet->spans[i];
            size_t address = restored;
            if (strip.level == 0 && strip.layer)
                address = LunarLight::prefix + (strip.layer - 1) * 16 * length + strip.y * 2048;
            check(address + strip.size <= atlas.size() &&
                  !std::memcmp(atlas.data() + address, packet->pixels.data() + strip.offset, strip.size));
            restored += strip.size;
        }
        reader.consume();
    }
    check(reader.exhausted() && restored == atlas.size() && peak <= LunarLight::budget);
    double ms = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() * 1.e3;
    std::cout << "Byte-identical " << restored << " B from " << fs::file_size(output) << " B, " << batches
              << " batches, peak " << peak << " B, decode " << ms << " ms\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
