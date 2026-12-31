#include "ArtInput.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <optional>
#include <cstring>
#include <stdexcept>
namespace fs = std::filesystem;
using namespace tide;
namespace {
void require(bool pass, const char* label) {
    if (!pass)
        throw std::runtime_error(label);
}
void packets() {
    struct Temp {
        fs::path path;
        ~Temp() {
            std::error_code ec;
            fs::remove(path, ec);
        }
    } file{fs::temp_directory_path() /
           ("far-tide-art-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
            ".tmp")};
    auto u32 = [](uint32_t n) { return std::string(reinterpret_cast<const char*>(&n), 4); };
    auto write = [&](const std::string& s) {
        std::ofstream out(file.path, std::ios::binary);
        require(bool(out.write(s.data(), std::streamsize(s.size()))), "art fixture");
    };
    auto invalid = [&](const std::string& s) {
        write(s);
        bool failed = false;
        try {
            ArtInput f(file.path);
            f.ignore(200000);
        } catch (const std::runtime_error&) {
            failed = true;
        }
        require(failed, "accepted malformed art");
    };
    const std::string tag = "FTLZ4B01";
    invalid(tag);
    invalid(tag + u32(0));
    invalid(tag + u32(67108865));
    invalid(tag + u32(8) + u32(9));
    invalid(tag + u32(8) + u32(8) + "1234567");
    invalid(tag + u32(8) + u32(1) + "x");
    invalid(tag + u32(8) + u32(0) + "trailer");
    invalid(tag + u32(65537) + u32(0) + u32(1));
    // A zero block followed by a literal and an embedded NUL.
    std::string literal("abc\0xyz", 7);
    write(tag + u32(65543) + u32(0) + u32(7) + literal);
    {
        ArtInput in(file.path);
        require(in.packed() && in.logicalSize() == 65543 && in.scratch() == 0 && in.peek() == 0 &&
                    in.tellg() == 0,
                "eager art allocation");
        in.ignore(65533);
        char tail[10];
        require(in.tellg() == 65533 && in.read(tail, 10) &&
                    std::string(tail, 10) == std::string(3, '\0') + literal && in.tellg() == 65543 &&
                    in.peek() == EOF && in.scratch() <= 65536,
                "mixed packet read");
    }
    // Raw offline tool output still works without compression.
    write("FTTEST01" + literal);
    ArtInput in(file.path);
    char original[15];
    require(!in.packed() && in.logicalSize() == 15 && in.read(original, 15) &&
                std::string(original, 15) == "FTTEST01" + literal && in.scratch() == 0 && in.peek() == EOF,
            "raw art reader");
}
} // namespace
int main(int argc, char** argv) {
    packets();
    {
        ArtInput missing(fs::path(argv[0]) / "missing.bin", ArtInput::Optional);
        require(!missing && missing.logicalSize() < 0 && !missing.packed(), "optional file");
    }
    fs::path root = argc > 1 ? argv[1] : "Game/data";
    size_t disk = 0, logical = 0, peak = 0, count = 0;
    auto start = std::chrono::steady_clock::now();
    for (auto asset :
         {"arcades.bin", "fleet.bin",     "glyphs.bin",   "grove.bin",    "milky.bin",      "night.bin",
          "planets.bin", "roofing.bin",   "vehicles.bin", "walls.bin",    "built.bin",      "climate.bin",
          "earth.bc7",   "landcover.bin", "lanes.bin",    "lowlands.bin", "overflight.bin", "range.bc7",
          "relief.bin",  "shops.bin",     "tidal.bin"}) {
        ArtInput input(root / asset);
        std::optional<ArtInput> reference;
        if (argc > 2)
            reference.emplace(fs::path(argv[2]) / asset);
        const auto bytes = input.logicalSize();
        require(bytes > 0 && (!reference || reference->logicalSize() == bytes), "art size mismatch");
        std::vector<char> a(196781), b(a.size());
        size_t offset = 0;
        uint32_t state = 341015;
        while (input.peek() != EOF) {
            state = state * 1664525u + 1013904223u;
            size_t size = offset == 0 ? 13 : state % a.size() + 1;
            require(size_t(input.tellg()) == offset, "logical stream position");
            auto n = input.read(a.data(), std::streamsize(size)).gcount();
            require(n > 0, "empty stream packet");
            if (reference)
                require(reference->read(b.data(), n) && !std::memcmp(a.data(), b.data(), size_t(n)),
                        "packed data changed");
            offset += size_t(n);
        }
        require(offset == size_t(bytes) && (!reference || reference->peek() == EOF), "incomplete art stream");
        peak = std::max(peak, input.scratch());
        require(input.scratch() <= 131072, "excessive scratch");
        logical += offset;
        disk += fs::file_size(root / asset);
        count += input.packed();
    }
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    std::cout << count << " packed files, " << disk << " stored, " << logical << " decoded, " << peak
              << " peak decoder bytes per stream, " << ms << " ms"
              << (argc > 2 ? " with reference comparison" : "") << "\n";
    return 0;
}
