#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace tide {
// Twelve slices of the existing single-channel, mipmapped BC4 mask array.
// Only occupied blocks are stored. No runtime fonts, sampler or GL binding.
namespace Signs {
constexpr unsigned languages = 16, titles = 8, sheets = languages / 2 + languages / 4;
// One exact instance attribute carries the shop title and lighting circuit.
// The stable address belongs to a bay, independent of generation order or time.
enum Finish : unsigned { Paint, Cloth, Lacquer, Marquee, Amber, Jade, Ruby, Porcelain };
struct Board {
    unsigned language, trade, name;
    Finish finish;
    bool projecting = false;
    unsigned bits() const {
        return trade | (language << 3) | (name << 7) | (unsigned(finish) << 10) | (unsigned(projecting) << 13);
    }
    float fraction() const { return float(bits()) / 65536.f; }
};
inline Board address(uint32_t building, unsigned bay, unsigned language, unsigned trade, bool shutter = false) {
    uint32_t x = building ^ (0x9e3779b9u * (bay + 1));
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    const unsigned kind = (x >> 13) & 15u;
    Finish finish = kind < 5 ? Paint : (kind < 8 ? Porcelain : Finish(Marquee + (x >> 5) % 4));
    if ((language == 1 || language == 2) && kind < 6)
        finish = Lacquer;
    if (shutter)
        finish = Paint;
    return {language, trade & 7u, (x >> 24) & 7u, finish};
}

inline unsigned header(std::istream& in) {
    std::array<char, 8> tag{};
    uint32_t count = 0;
    if (!in.read(tag.data(), 8) || std::memcmp(tag.data(), "FTSHOP02", 8) ||
        !in.read(reinterpret_cast<char*>(&count), 4) || !count || count > 50000)
        throw std::runtime_error("Invalid shop lettering table");
    return count;
}
inline void expand(std::istream& in, uint8_t* to, size_t bytes) {
    if (!bytes || bytes % 8 || bytes > 256 * 256 * sheets / 2)
        throw std::runtime_error("Shop texture extent");
    std::array<uint8_t, 512 * sheets> mask;
    // Four 8-byte blocks occupy only half the final mask byte on the
    // smallest mip. Reject excess bits before reading into the output.
    size_t count = (bytes + 63) / 64;
    if (!in.read(reinterpret_cast<char*>(mask.data()), std::streamsize(count)))
        throw std::runtime_error("Missing shop block mask");
    if (bytes % 64 && (mask[count - 1] >> ((bytes / 8) & 7u)))
        throw std::runtime_error("Overfull shop block mask");
    size_t used = 0;
    for (size_t k = 0; k < count; ++k) {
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
