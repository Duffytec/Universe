#pragma once
#include "BlockTexture.h"
#include <GL/glew.h>
#include <istream>
#include <stdexcept>

namespace tide {
// Write the already-bound texture array in file order. Keep the original
// GPU format and sampler layout, including the optional RGB/RGBA fallback.
// At 1024x1024x32 we never allocate a complete 16 MiB BC1 or 96 MiB RGB mip.
class TextureUpload {
    static constexpr GLenum array = GL_TEXTURE_2D_ARRAY;
    std::vector<uint8_t> blocks, expanded;
    GLint alignment = 4;
    GLenum format = 0;
    int mip = 0, side = 0, left = 0, depth = 0;
    bool rgb() const { return format == GL_RGB8; }
    bool rgba() const { return format == GL_RGBA8; }
    int blockSize() const {
        return rgba() || format == GL_COMPRESSED_RGBA_S3TC_DXT5_EXT || format == GL_COMPRESSED_RG_RGTC2 ? 16
                                                                                                        : 8;
    }
    int budget() const {
        if (format == GL_COMPRESSED_RED_RGTC1)
            return 512 * 1024; // sparse lettering mask fits one transfer
        return rgb() || rgba() ? 128 * 1024 : 256 * 1024;
    }
    void submit(BlockSpan s) {
        int z = depth - left + s.first;
        if (rgb() || rgba()) {
            if (rgba())
                unpackBlocks<true>(expanded, blocks.data(), side, s.layers, s.height);
            else
                unpackBlocks(expanded, blocks.data(), side, s.layers, s.height);
            glTexSubImage3D(array, mip, 0, s.y, z, side, s.height, s.layers, rgba() ? GL_RGBA : GL_RGB,
                            GL_UNSIGNED_BYTE, expanded.data());
        } else
            glCompressedTexSubImage3D(array, mip, 0, s.y, z, side, s.height, s.layers, format, s.bytes,
                                      blocks.data());
    }

  public:
    TextureUpload() {
        glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
        if (alignment != 1)
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    }
    TextureUpload(const TextureUpload&) = delete;
    ~TextureUpload() {
        if (alignment != 1)
            glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
    }
    void level(GLenum storage, int lod, int size, int layers) {
        if (left || size < 1 || size > 1024 || layers < 1 || layers > 64)
            throw std::runtime_error("Invalid surface extent");
        format = storage;
        mip = lod;
        side = size;
        depth = left = layers;
        // Give the driver the complete allocation up front so that writing
        // another mip does not force a shadow copy of preceding levels.
        if ((GLEW_VERSION_4_2 || GLEW_ARB_texture_storage) && glTexStorage3D) {
            if (!mip) {
                int levels = 0;
                for (int w = side; w; w /= 2)
                    ++levels;
                glTexStorage3D(array, levels, format, side, side, depth);
            }
            return;
        }
        if (rgb() || rgba())
            glTexImage3D(array, mip, format, side, side, depth, 0, rgba() ? GL_RGBA : GL_RGB, GL_UNSIGNED_BYTE,
                         nullptr);
        else {
            int w = (side + 3) / 4;
            glCompressedTexImage3D(array, mip, format, side, side, depth, 0, w * w * depth * blockSize(),
                                   nullptr);
        }
    }
    void read(std::istream& file, int layers) {
        if (layers <= 0 || layers > left)
            throw std::runtime_error("Invalid surface layers");
        blockSpans(side, layers, blockSize(), budget(), [&](BlockSpan s) {
            blocks.resize(s.bytes);
            if (!file.read(reinterpret_cast<char*>(blocks.data()), s.bytes))
                throw std::runtime_error("Truncated surface");
            submit(s);
        });
        left -= layers;
    }
    // Compressed shop masks precede all nonzero blocks in these layers.
    // Their entire set fits in a single upload (largest is 384 KiB).
    void masked(std::istream& file, int layers, void (*restore)(std::istream&, uint8_t*, size_t)) {
        int w = (side + 3) / 4;
        if (layers <= 0 || layers > left || format != GL_COMPRESSED_RED_RGTC1 || w * w * layers * 8 > budget())
            throw std::runtime_error("Invalid sign mask");
        int bytes = w * w * layers * 8;
        blocks.resize(bytes);
        restore(file, blocks.data(), bytes);
        submit({0, layers, 0, side, bytes});
        left -= layers;
    }
    void load(std::istream& file, GLenum storage, int lod, int size, int layers) {
        level(storage, lod, size, layers);
        read(file, layers);
    }
};
} // namespace tide
