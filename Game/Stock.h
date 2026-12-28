#pragma once
#include <istream>
#include <vector>
#include <cstdint>
#include <cstring>
namespace tide::stockmesh {
struct Header {
    char tag[4];
    uint32_t count, layers, side;
    bool packed() const { return std::memcmp(tag, "FVM2", 4) == 0; }
    size_t textureBytes() const;
};
struct Record {
    char name[24];
    uint32_t count, close, medium, far;
};
constexpr unsigned stride = 20;
static_assert(sizeof(Header) == 16 && sizeof(Record) == 40);
// The largest single mesh bounds working storage, independent of the
// number of cars, city blocks and distant instances in the visible area.
struct Reader {
    std::vector<uint8_t> vertices;
    std::vector<uint16_t> indices;
    std::vector<uint8_t> scratch;
    Header file{};
    Record current{};
    void open(std::istream&);
    void next(std::istream&);
};
} // namespace tide::stockmesh
