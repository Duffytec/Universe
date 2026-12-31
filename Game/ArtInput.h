#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

namespace tide {
// Sequential art and startup map streams only. Random-access altimeters
// and saves stay in their original formats. The raw offline outputs remain
// directly readable in the editor, tests and uncompressed installations.
class ArtInput final : public std::istream {
    struct Blocks final : std::streambuf {
        static constexpr uint32_t capacity = 65536;
        std::ifstream file;
        std::vector<char> source, partial;
        uint32_t size = 0, remaining = 0;
        void decode(char* to, uint32_t count);
        std::streamsize xsgetn(char* to, std::streamsize count) override;
        int_type underflow() override;
        pos_type seekoff(off_type off, std::ios_base::seekdir dir, std::ios_base::openmode mode) override;
    } data;

  public:
    enum Requirement { Required, Optional };
    explicit ArtInput(const std::filesystem::path& path, Requirement requirement = Required);
    std::streamoff logicalSize();
    size_t scratch() const { return data.source.capacity() + data.partial.capacity(); }
    bool packed() const { return data.size != 0; }
};
} // namespace tide
