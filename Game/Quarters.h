#pragma once
#include "Districts.h"
#include <memory>

namespace tide {
// One city page shares the existing 96 m spatial buckets. Vary interior
// subdivisions and service yards. Empty cells cost two bytes.
struct Quarter {
    struct Plot {
        int16_t altitude = 0; // quarter metres
        int8_t x = 0, z = 0;
        uint8_t width = 0, depth = 0;
        // Values 1..28 are literal. The three previously unused codes
        // encode high offices in the same byte as the eight finishes.
        // Zero retains natural ground. 255 is a short hillside landing.
        // All other values hold signed grade at 1/250.
        static constexpr uint8_t terrace = 255;
        uint8_t storeys : 5;
        uint8_t layer : 3;
        uint8_t ramp = 0;
        bool graded() const { return ramp && ramp != terrace; }
        bool highOffice() const { return storeys >= 29; }
        int levels() const {
            if (!highOffice())
                return storeys;
            // Vary adjacent tops within each band without another byte.
            unsigned offset = (uint8_t(x) * 23u + uint8_t(z) * 37u + width * 59u + depth * 43u);
            if (storeys == 29)
                return 17 + int(offset % 13);
            return storeys == 30 ? 30 + int(offset % 14) : 44 + int(offset % 17);
        }
        double height() const {
            return levels() * (layer >= 6 ? 3.72 : layer >= 2 && layer < 4 ? 4.59 : 3.16) + .72;
        }
        double grade() const { return graded() ? (int(ramp) - 128) * .004 : 0.; }
    };
    uint16_t cell : 10;
    uint16_t courts : 4;
    uint16_t verge : 1;
    uint16_t apron : 1; // near the slope connecting a town terrace to natural ground
    uint8_t layout : 3;
    uint8_t climate : 2;
    uint8_t finish : 3;
    uint8_t gates = 0;
    Quarter() : cell(0), courts(0), verge(0), apron(0), layout(0), climate(0), finish(0) {}
    enum Zone { Temperate, Dry, Cold, Humid };
    unsigned approach(int i) const { return (gates >> (i * 2)) & 3u; }
    uint32_t seed = 0;
    std::array<Plot, 4> plots{};
    bool occupied() const {
        return plots[0].storeys || plots[1].storeys || plots[2].storeys || plots[3].storeys;
    }
    uint32_t address(int i) const { return seed ^ (0xda942043u * unsigned(i + 1)); }
    Parcel lot(V origin, int i) const;
    // The caller has checked the page is loaded and only asks for this cell.
    double yard(V local, double& height, bool& covered) const;
    static Pavement road(V local, unsigned mask);
};
static_assert(sizeof(Quarter::Plot) == 8 && sizeof(Quarter) == 40);
struct CityPage {
    static constexpr int columns = 32;
    static constexpr double step = townPitch / columns;
    V corner;
    std::array<uint16_t, columns * columns> index{};
    std::vector<Quarter> blocks;
    // Bit 11 is free between the 1-based block number and road mask.
    // The sorted list has one 32-bit entry per landscaped corner.
    std::vector<uint32_t> squares;
    // Occupied cells address a pocket garden. Empty cells need no
    // additional address and reuse the bit for a full-sized park.
    bool garden(int i) const { return (index[i] & 0x800u) && (index[i] & 0x7ffu); }
    bool park(int i) const { return (index[i] & 0xfffu) == 0x800u; }
    int place = -1;
    uint8_t lettering = 0, climate = 0;
    // The second pass only adds plots, after the original street index.
    uint16_t infill = 0, parks = 0;
    size_t primary() const { return blocks.size() - infill; }
    bool added(int i) const { return (index[i] & 0x7ffu) > primary(); }
    void frontages(std::vector<Link>& out) const;
    V origin(int i) const { return corner + V((i % columns + .5) * step, 0., (i / columns + .5) * step); }
    // Keep the four street edges in the free high bits. Empty neighbours
    // then draw the outer half of a shared road without a second parcel.
    unsigned edges(int i) const { return index[i] >> 12; }
    void connect(int i, unsigned mask) {
        index[i] |= uint16_t(mask << 12);
        if (i % columns && (mask & 1))
            index[i - 1] |= 2u << 12;
        if (i % columns != columns - 1 && (mask & 2))
            index[i + 1] |= 1u << 12;
        if (i >= columns && (mask & 4))
            index[i - columns] |= 8u << 12;
        if (i < columns * (columns - 1) && (mask & 8))
            index[i + columns] |= 4u << 12;
    }
    const Quarter* at(int i) const {
        unsigned k = index[i] & 0x7ffu;
        return k ? &blocks[k - 1] : nullptr;
    }
};
void loadFrontages(const std::filesystem::path& root);
void loadParkland(const std::filesystem::path& root, bool surveying);
void loadCourts(const std::filesystem::path& root, bool surveying);
inline uint64_t courtPageKey(V corner) {
    int x = int(std::lround(corner.x / townPitch + .5));
    int z = int(std::lround((corner.z - townOffset) / townPitch + .5));
    return (uint64_t(uint16_t(x)) << 32) | (uint64_t(uint16_t(z)) << 16);
}
// Project each street corner and its four possible branches to two bytes.
// The second byte selects markings. The render atlas has space beside the
// yard plan, so no additional draw, texture unit or new material is needed.
struct Junctions {
    using Node = std::array<uint8_t, 2>;
    static constexpr int side = 32;
    std::array<Node, side * side> grid{};
    void project(const CityPage& page, V origin);
    void markings(V origin);
};
struct StreetEdge {
    bool lane = false, connected = false, bridge = false;
    V landing{};
};
// Adjacent corners on the 96 m street lattice, in projected metres.
StreetEdge streetEdge(V from, V to);
bool streetGrade(V a, V b);
struct AccessPath {
    bool required = false;
    std::vector<V> points;
    bool connected() const { return !required || !points.empty(); }
};
AccessPath streetExit(V p, double margin = 3.78, V incoming = {});
std::vector<std::shared_ptr<const CityPage>> cityPages(V centre, double range);
} // namespace tide
