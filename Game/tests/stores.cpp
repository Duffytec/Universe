#include "ArtInput.h"
#include "Districts.h"
#include "Signs.h"
#include "BlockTexture.h"
#include <iostream>
#include <sstream>

using namespace tide;

namespace {
void require(bool ok, const char* label) {
    if (!ok)
        throw std::runtime_error(label);
}
void checkTitle(const std::vector<uint8_t>& image, unsigned code, unsigned row, bool name) {
    unsigned level = name ? 8 + code / 4 : code / 2;
    unsigned columns = name ? 4 : 2, width = 64 / columns;
    const size_t panel = level * 4096 + (code % columns) * width + (7 - row) * 8 * 64;
    int live = 0;
    for (int i = 0; i < 8; ++i) {
        for (unsigned j = 0; j < width; ++j) {
            size_t at = (panel + i * 64 + j) * 8;
            if (image[at]) {
                ++live;
                require(image[at + 1] == 0 && j > 0 && j + 1 < width && i > 0 && i < 7,
                        "BC4 coverage or missing padding");
            }
        }
    }
    require(live >= 6, "empty shop name");
}
void checkWalls(const std::filesystem::path& root) {
    ArtInput kit(root / "walls.bin");
    char magic[8];
    uint32_t header[3];
    constexpr unsigned original = 13, layers = 18;
    require(kit.read(magic, 8) && std::string(magic, 8) == "FTWALL01" &&
                kit.read(reinterpret_cast<char*>(header), 12) && header[0] == layers && header[1] == 512 &&
                header[2] == 256,
            "wall kit header");
    std::vector<uint8_t> data, rgb;
    size_t added = 0;
    for (int channel = 0; channel < 2; ++channel)
        for (unsigned side = header[channel + 1]; side; side >>= 1) {
            size_t w = std::max(4u, side), slice = w * w / 2;
            data.resize(layers * slice);
            added += (layers - original) * slice;
            require(bool(kit.read(reinterpret_cast<char*>(data.data()), std::streamsize(data.size()))),
                    "missing facade mip");
            if (!channel) {
                unpackBlocks(rgb, data.data(), side, layers);
                require(rgb.size() == 3 * side * side * layers, "wall fallback");
            }
            for (unsigned i = original; i < layers; ++i) {
                const uint8_t* a = data.data() + i * slice;
                if (side >= 32)
                    for (unsigned j = 0; j < i; ++j)
                        require(std::memcmp(a, data.data() + j * slice, slice) != 0, "duplicate tower surface");
                if (channel && side == 256) {
                    int glass = 0, solid = 0;
                    for (size_t j = 0; j < slice; j += 8) {
                        glass += a[j] > 125;
                        solid += a[j + 1] < 20;
                    }
                    require(glass > 1000 && solid > 256, "missing glass or mullion");
                }
                // BC4 endpoints of the last mip average a whole elevation.
                // Glazed curtain walls have more glass than the ribbon windows.
                if (channel && side == 1)
                    require(a[0] == a[1] && a[0] > 55 && a[0] < 230 && (i == 15) == (a[0] > 174),
                            "wrong tower glass mask or order");
            }
        }
    require(kit.peek() == EOF && added < 1100000, "tower kit extent");
    std::cout << layers - original << " tower elevations, BC1 and BC4 " << added << " GPU bytes\n";
}
void checkRoofs(const std::filesystem::path& root) {
    ArtInput kit(root / "roofing.bin");
    char magic[8];
    require(kit.read(magic, 8) && std::string(magic, 8) == "FTRFBC41", "roof kit header");
    std::vector<uint8_t> data;
    size_t size = 0;
    for (unsigned side = 256; side; side >>= 1) {
        size_t w = std::max(4u, side), slice = w * w / 2;
        data.resize(4 * slice);
        require(bool(kit.read(reinterpret_cast<char*>(data.data()), std::streamsize(data.size()))),
                "short roof texture");
        size += data.size();
        for (int i = 0; i < 4; ++i) {
            const auto* mask = data.data() + i * slice;
            if (side >= 32)
                for (int j = 0; j < i; ++j)
                    require(std::memcmp(mask, data.data() + j * slice, slice) != 0, "duplicate roofing");
            if (side == 256) {
                int seams = 0;
                for (size_t j = 0; j < slice; j += 8)
                    seams += mask[j] - mask[j + 1] > 25;
                require(seams > 380 && (i == 3) == (seams > 1000), "roof seam density or layer order");
            }
            if (side == 1)
                require(mask[0] == mask[1] && mask[0] >= 135 && mask[0] <= 145, "roof mip brightness");
        }
    }
    require(kit.peek() == EOF && size == 174816, "roof kit extent");
    std::cout << "4 roof materials, BC4 " << size << " GPU bytes\n";
}
void checkStock(const std::filesystem::path& root) {
    ArtInput shops(root / "arcades.bin");
    char magic[8];
    require(shops.read(magic, 8) && std::string(magic, 8) == "FTDELI01", "shop materials header");
    std::vector<uint8_t> data, rgb;
    size_t total = 0;
    for (int channel = 0; channel < 2; ++channel)
        for (unsigned s = channel ? 256 : 512; s; s >>= 1) {
            size_t w = std::max(4u, s), bytes = w * w * Signs::titles / 2;
            data.resize(bytes);
            total += bytes;
            if (channel)
                Signs::expand(shops, data.data(), bytes);
            else {
                require(bool(shops.read(reinterpret_cast<char*>(data.data()), std::streamsize(bytes))),
                        "missing shop colour mip");
                unpackBlocks(rgb, data.data(), s, Signs::titles);
                require(rgb.size() == 3 * s * s * Signs::titles, "uncompressed GL fallback");
            }
            if (!channel && s == 512) {
                for (unsigned i = 0; i < Signs::titles; ++i) {
                    auto* begin = rgb.data() + 3 * i * s * s;
                    // Sample joins across the rear wall between the gutters.
                    int edges = 0;
                    for (int y = 8; y < 184; y += 4)
                        for (int x = 8; x < 496; x += 4) {
                            auto* a = begin + 3 * (y * 512 + x);
                            edges += std::abs(int(a[1]) - int(a[13])) > 15;
                        }
                    for (unsigned j = 0; j < i; ++j)
                        require(std::memcmp(begin, rgb.data() + 3 * j * s * s, 3 * s * s) != 0,
                                "duplicate shop ensemble");
                    require(edges > 80, "no stock on rear wall");
                }
            }
            if (channel && s == 256) {
                for (unsigned i = 0; i < Signs::titles; ++i) {
                    int dark = 0, clear = 0, lit = 0;
                    for (unsigned y = 0; y < 64; ++y)
                        for (unsigned x = 0; x < 64; ++x) {
                            auto at = i * 32768 + (y * 64 + x) * 8;
                            if (y < 24)
                                dark += data[at] > 60;
                            if (y >= 42) {
                                lit += data[at] > 170;
                                clear += data[at] < 20;
                            }
                        }
                    require(dark > 25 && clear > 55 && lit > 60, "missing floor contact or display cutout");
                }
            }
        }
    require(shops.peek() == EOF && total < 1800000, "shop array extent");
    std::cout << Signs::titles << " retail interiors, BC1 and BC4 " << total << " GPU bytes\n";
}
void truncated(std::string blob, size_t extent) {
    std::istringstream input(std::move(blob));
    std::vector<uint8_t> image(extent);
    try {
        Signs::expand(input, image.data(), extent);
    } catch (const std::runtime_error&) {
        return;
    }
    throw std::runtime_error("truncated mask accepted");
}
} // namespace

int main(int argc, char** argv) {
    std::filesystem::path root = argc > 1 ? argv[1] : "Game/data";
    loadRelief(root);
    checkStock(root);
    checkWalls(root);
    checkRoofs(root);
    std::ifstream input(root / "shops.bin", std::ios::binary);
    auto count = Signs::header(input);
    require(count == townSites().size(), "lettering order");
    unsigned mask = 0, checked = 0;
    for (auto& place : townSites()) {
        require(place.lettering == input.get() && place.lettering < Signs::languages, "place tag");
        mask |= 1u << place.lettering;
        for (auto& pair : {std::pair<const char*, int>{"Shanghai", 1},
                           {"Tokyo", 2},
                           {"Lisbon", 12},
                           {"Cairo", 8},
                           {"Amsterdam", 15}}) {
            if (place.name == pair.first && place.rank >= 12) {
                require(place.lettering == pair.second, "mismatched city lettering");
                ++checked;
            }
        }
    }
    require(mask == (1u << Signs::languages) - 1 && checked == 5, "missing writing system");
    std::vector<uint8_t> image;
    size_t decoded = 0;
    for (unsigned side = 256; side; side /= 2) {
        const size_t width = std::max(4u, side);
        image.resize(width * width * Signs::sheets / 2);
        Signs::expand(input, image.data(), image.size());
        decoded += image.size();
        if (side == 256)
            for (unsigned language = 0; language < Signs::languages; ++language)
                for (unsigned t = 0; t < Signs::titles; ++t)
                    for (bool name : {false, true})
                        checkTitle(image, language, t, name);
    }
    require(input.peek() == EOF, "unexpected texture bytes");
    truncated("", 64);
    truncated(std::string(65, char(0xff)), 32);
    uint32_t styles = 0;
    for (unsigned region = 0; region < Signs::languages; ++region) {
        unsigned names = 0;
        for (unsigned bay = 0; bay < 128; ++bay) {
            auto board = Signs::address(290842, bay, region, 91 + bay);
            require(Signs::address(290842, bay, region, 91 + bay).bits() == board.bits(), "name changed");
            require(Signs::address(290842, bay, region, 91 + bay, true).finish == Signs::Paint, "lit shutter");
            styles |= 1u << board.finish;
            names |= 1u << board.name;
            for (bool blade : {true, false}) {
                board.projecting = blade;
                float attribute = 56.f + board.fraction();
                unsigned captured = unsigned((attribute - 56.f) * 65536.f + .5f);
                require(int(attribute + .5f) == 56 && (captured & 127u) == region * 8 + ((91 + bay) & 7u) &&
                            (captured >> 7 & 7u) == board.name && (captured >> 10 & 7u) == board.finish &&
                            (captured >> 13) == unsigned(blade),
                        "shop instance packing");
            }
        }
        require(names == 255, "repetitive storefronts");
    }
    require(styles == 253, "missing local finishes");
    truncated("\x81"
              "123456789abcdef",
              64);
    // A pair of live blocks separated by six clear blocks tests the
    // backwards in-place scatter, including its self-copy at offset 0.
    std::istringstream two("\x81"
                           "12345678ABCDEFGH");
    Signs::expand(two, image.data(), 64);
    require(!std::memcmp(image.data(), "12345678", 8) && !std::memcmp(image.data() + 56, "ABCDEFGH", 8) &&
                std::all_of(image.begin() + 8, image.begin() + 56, [](auto v) { return v == 0; }),
            "sparse scatter");
    std::cout << count << " places " << checked << " capitals and ports " << Signs::languages * Signs::titles
              << " names and 128 trades " << decoded << " GPU bytes\n";
}
