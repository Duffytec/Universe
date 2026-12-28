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
        uint8_t width = 0, depth = 0, storeys = 0, layer = 0;
    };
    uint16_t cell = 0;
    uint8_t layout = 0;
    uint32_t seed = 0;
    std::array<Plot, 4> plots{};
    bool occupied() const {
        return plots[0].storeys || plots[1].storeys || plots[2].storeys || plots[3].storeys;
    }
    Parcel lot(V origin, int i) const;
    // The caller has checked the page is loaded and only asks for this cell.
    double yard(V local, double& height, bool& covered) const;
    Pavement road(V local) const;
};
static_assert(sizeof(Quarter::Plot) == 8);
struct CityPage {
    static constexpr int columns = 32;
    static constexpr double step = townPitch / columns;
    V corner;
    std::array<uint16_t, columns * columns> index{};
    std::vector<Quarter> blocks;
    V origin(int i) const { return corner + V((i % columns + .5) * step, 0., (i / columns + .5) * step); }
    const Quarter* at(int i) const {
        unsigned k = index[i];
        return k ? &blocks[k - 1] : nullptr;
    }
};
std::vector<std::shared_ptr<const CityPage>> cityPages(V centre, double range);
} // namespace tide
