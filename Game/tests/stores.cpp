#include "Districts.h"
#include "Signs.h"
#include <iostream>
#include <sstream>

using namespace tide;

namespace {
void require(bool ok, const char* label) {
    if (!ok)
        throw std::runtime_error(label);
}
void checkTitle(const std::vector<uint8_t>& image, unsigned code, unsigned row) {
    const size_t panel = (code / 2) * 4096 + (code % 2) * 32 + (7 - row) * 8 * 64;
    int live = 0;
    for (int i = 0; i < 8; ++i) {
        for (int j = 0; j < 32; ++j) {
            size_t at = (panel + i * 64 + j) * 8;
            if (image[at]) {
                ++live;
                require(image[at + 1] == 0 && j > 0 && j < 31 && i > 0 && i < 7,
                        "BC4 coverage or missing padding");
            }
        }
    }
    require(live >= 6, "empty shop name");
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
                    checkTitle(image, language, t);
    }
    require(input.peek() == EOF, "unexpected texture bytes");
    truncated("", 64);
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
              << " sign panels " << decoded << " GPU bytes\n";
}
