#include "ArtInput.h"
#include "vendor/lz4/lz4.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace tide {
ArtInput::ArtInput(const std::filesystem::path& path, Requirement requirement) : std::istream(nullptr) {
    auto& file = data.file;
    file.open(path, std::ios::binary);
    if (!file && requirement == Optional)
        return;
    char tag[8];
    if (!file.read(tag, 8))
        throw std::runtime_error("Missing or short art file: " + path.filename().string());
    if (std::memcmp(tag, "FTLZ4B01", 8) != 0) {
        file.seekg(0);
        rdbuf(file.rdbuf());
    } else {
        if (!file.read(reinterpret_cast<char*>(&data.size), 4) || !data.size || data.size > (64u << 20))
            throw std::runtime_error("Invalid art size: " + path.filename().string());
        data.remaining = data.size;
        rdbuf(&data);
    }
    exceptions(std::ios::badbit);
}
std::streamoff ArtInput::logicalSize() {
    if (packed())
        return data.size;
    if (!*this)
        return -1;
    auto at = tellg();
    seekg(0, std::ios::end);
    auto size = tellg();
    seekg(at);
    return size;
}
void ArtInput::Blocks::decode(char* to, uint32_t count) {
    // The caller chooses the output extent. A packet can never allocate
    // memory based on a frame length or on the size of the whole file.
    uint32_t stored;
    if (!file.read(reinterpret_cast<char*>(&stored), 4) || stored > count)
        throw std::runtime_error("Invalid art block length");
    if (!stored) {
        std::memset(to, 0, count);
    } else if (stored == count) {
        if (!file.read(to, count))
            throw std::runtime_error("Truncated literal art block");
    } else {
        if (source.empty())
            source.resize(capacity);
        if (!file.read(source.data(), stored) ||
            LZ4_decompress_safe(source.data(), to, int(stored), int(count)) != int(count))
            throw std::runtime_error("Invalid compressed art block");
    }
    remaining -= count;
    if (!remaining && (file.peek() != EOF || file.bad()))
        throw std::runtime_error("Unexpected art trailer");
}
ArtInput::Blocks::int_type ArtInput::Blocks::underflow() {
    if (gptr() && gptr() < egptr())
        return traits_type::to_int_type(*gptr());
    if (!remaining)
        return traits_type::eof();
    if (partial.empty())
        partial.resize(capacity);
    auto n = std::min(capacity, remaining);
    decode(partial.data(), n);
    setg(partial.data(), partial.data(), partial.data() + n);
    return traits_type::to_int_type(*gptr());
}
std::streamsize ArtInput::Blocks::xsgetn(char* to, std::streamsize count) {
    std::streamsize done = 0;
    while (done < count) {
        if (gptr() && gptr() < egptr()) {
            auto n = std::min<std::streamsize>(count - done, egptr() - gptr());
            std::memcpy(to + done, gptr(), size_t(n));
            gbump(int(n));
            done += n;
        } else if (!remaining) {
            break;
        } else if (auto n = std::min(capacity, remaining); count - done >= n) {
            // Large reads go straight into the loader's existing mip or
            // vertex buffer, with no extra copy of those 64 KiB.
            decode(to + done, n);
            done += n;
        } else {
            underflow();
        }
    }
    return done;
}
ArtInput::Blocks::pos_type ArtInput::Blocks::seekoff(off_type off, std::ios_base::seekdir dir,
                                                     std::ios_base::openmode mode) {
    // Report logical position for tests. Indexed readers use ordinary files.
    if (!off && dir == std::ios_base::cur && (mode & std::ios_base::in))
        return pos_type(off_type(size - remaining) - (gptr() ? egptr() - gptr() : 0));
    return pos_type(off_type(-1));
}
} // namespace tide
