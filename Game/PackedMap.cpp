#include "Render.h"
#include <fstream>
#include <cstring>
#include <stdexcept>

// OpenGL 3.3 does not imply BPTC. Keep a small CPU fallback for drivers
// without the extension. A mip is unpacked on load, never during gameplay.
#define BCDECDEF static inline
#define BCDEC_IMPLEMENTATION
#include "vendor/bcdec.inc"

namespace tide {
GLuint Render::packedMap(const fs::path& path, int w, int h, int levels, bool repeat) {
    std::ifstream input(path, std::ios::binary);
    const auto expect = [&](bool valid) {
        if (!valid)
            throw std::runtime_error("Invalid surface data: " + path.filename().string());
    };
    auto read = [&](void* out, size_t bytes) {
        expect(bool(input.read(static_cast<char*>(out), std::streamsize(bytes))));
    };
    char tag[8];
    uint32_t dims[3];
    read(tag, 8);
    read(dims, sizeof(dims));
    expect(std::memcmp(tag, "FTBPTC01", 8) == 0 && dims[0] == unsigned(w) && dims[1] == unsigned(h) &&
           dims[2] == unsigned(levels));
    GLuint result;
    glGenTextures(1, &result);
    glBindTexture(GL_TEXTURE_2D, result);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, levels - 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    std::vector<uint64_t> blocks;
    std::vector<uint8_t> pixels;
    for (int mip = 0; mip < levels; ++mip) {
        int cols = (w + 3) / 4, rows = (h + 3) / 4;
        uint32_t active;
        read(&active, 4);
        expect(active <= unsigned(rows));
        blocks.resize(size_t(rows) * cols * 2);
        read(blocks.data(), size_t(active) * cols * 16);
        // A mode 6 block with all zero endpoints is transparent black.
        for (size_t p = size_t(active) * cols * 2; p < blocks.size(); p += 2) {
            blocks[p] = 64;
            blocks[p + 1] = 0;
        }
        if (useBptc) {
            glCompressedTexImage2D(GL_TEXTURE_2D, mip, GL_COMPRESSED_RGBA_BPTC_UNORM, w, h, 0, cols * rows * 16,
                                   blocks.data());
        } else {
            pixels.resize(size_t(cols) * rows * 16 * 4);
            for (int y = 0; y < rows; ++y)
                for (int x = 0; x < cols; ++x)
                    bcdec_bc7(blocks.data() + (y * cols + x) * 2, pixels.data() + (y * 4 * cols + x) * 16,
                              cols * 16);
            // For the last non-square mips width may be 1, 2 or 3 pixels.
            GLint previous;
            glGetIntegerv(GL_UNPACK_ROW_LENGTH, &previous);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, cols * 4);
            glTexImage2D(GL_TEXTURE_2D, mip, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            glPixelStorei(GL_UNPACK_ROW_LENGTH, previous);
        }
        w = std::max(1, w / 2);
        h = std::max(1, h / 2);
    }
    expect(input.peek() == std::char_traits<char>::eof());
    checkGL("packed surface");
    return result;
}
} // namespace tide
