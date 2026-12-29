#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace tide {
// Eight slices of the existing single-channel, mipmapped BC4 mask array.
// Only occupied blocks are stored. No runtime fonts, sampler or GL binding.
namespace Signs {
constexpr unsigned sheets = 8, languages = 16, titles = 8;
inline unsigned header(std::istream& in) {
    std::array<char, 8> tag{};
    uint32_t count = 0;
    if (!in.read(tag.data(), 8) || std::memcmp(tag.data(), "FTSHOP01", 8) ||
        !in.read(reinterpret_cast<char*>(&count), 4) || !count || count > 50000)
        throw std::runtime_error("Invalid shop lettering table");
    return count;
}
inline void expand(std::istream& in, uint8_t* to, size_t bytes) {
    if (!bytes || bytes % 64 || bytes > 256 * 256 * sheets / 2)
        throw std::runtime_error("Shop texture extent");
    std::array<uint8_t, 4096> mask;
    if (!in.read(reinterpret_cast<char*>(mask.data()), std::streamsize(bytes / 64)))
        throw std::runtime_error("Missing shop block mask");
    size_t used = 0;
    for (size_t k = 0; k < bytes / 64; ++k) {
        unsigned bits = mask[k];
        while (bits) {
            bits &= bits - 1;
            used += 8;
        }
    }
    if (!in.read(reinterpret_cast<char*>(to), std::streamsize(used)))
        throw std::runtime_error("Short shop texture");
    for (size_t i = bytes; i;) {
        i -= 8;
        if (mask[i / 64] & (1u << ((i / 8) & 7u))) {
            used -= 8;
            if (used != i)
                std::memcpy(to + i, to + used, 8);
        } else
            std::memset(to + i, 0, 8);
    }
}
} // namespace Signs
} // namespace tide
