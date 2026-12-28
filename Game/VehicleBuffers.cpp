#include "Render.h"
#include <fstream>
#include <cstring>
#include <stdexcept>

namespace tide {
namespace {
// BC1 is supported on the target desktop GPUs but is not part of GL 3.3.
// A software-only or older driver can unpack a mip level at upload time.
void uncompress(std::vector<uint8_t>& pixels, const uint8_t* in, int side, int layers) {
    pixels.resize(size_t(side) * side * layers * 3);
    for (int l = 0; l < layers; l++)
        for (int y = 0; y < side; y += 4)
            for (int x = 0; x < side; x += 4, in += 8) {
                unsigned c[2] = {in[0] + 256u * in[1], in[2] + 256u * in[3]};
                uint8_t rgb[4][3]{};
                for (int i = 0; i < 2; i++) {
                    rgb[i][0] = uint8_t((c[i] >> 11) * 255u / 31);
                    rgb[i][1] = uint8_t(((c[i] >> 5) & 63u) * 255u / 63);
                    rgb[i][2] = uint8_t((c[i] & 31u) * 255u / 31);
                }
                for (int i = 0; i < 3; i++) {
                    rgb[2][i] = c[0] > c[1] ? (2 * rgb[0][i] + rgb[1][i]) / 3 : (rgb[0][i] + rgb[1][i]) / 2;
                    rgb[3][i] = c[0] > c[1] ? (rgb[0][i] + 2 * rgb[1][i]) / 3 : 0;
                }
                for (int t = 0; t < 4 && t + y < side; t++)
                    for (int k = 0; k < 4 && k + x < side; k++) {
                        size_t offset = ((l * side + y + t) * side + x + k) * 3;
                        std::memcpy(pixels.data() + offset, rgb[(in[t + 4] >> (2 * k)) & 3], 3);
                    }
            }
}
} // namespace
void Render::loadWalls(const fs::path& assets) {
    std::ifstream input(assets / "data" / "walls.bin", std::ios::binary);
    char tag[8];
    uint32_t header[3];
    if (!input.read(tag, 8) || std::string(tag, 8) != "FTWALL01" ||
        !input.read(reinterpret_cast<char*>(header), 12) || header[0] != 8 || header[1] != 512 ||
        header[2] != 256)
        throw std::runtime_error("Missing or invalid walls.bin");
    constexpr GLenum array = GL_TEXTURE_2D_ARRAY;
    glGenTextures(2, masonry);
    std::vector<uint8_t> blocks, expanded;
    for (int channel = 0; channel < 2; ++channel) {
        glActiveTexture(GL_TEXTURE8 + channel);
        glBindTexture(array, masonry[channel]);
        glTexParameteri(array, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(array, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        if (GLEW_EXT_texture_filter_anisotropic)
            glTexParameterf(array, GL_TEXTURE_MAX_ANISOTROPY_EXT, 4.f);
        int layers = int(header[0]);
        for (int side = int(header[1 + channel]), mip = 0; side; side >>= 1, ++mip) {
            int width = std::max(4, side);
            blocks.resize(size_t(width) * width * layers / 2);
            if (!input.read(reinterpret_cast<char*>(blocks.data()), std::streamsize(blocks.size())))
                throw std::runtime_error("Short wall mip");
            if (channel || GLEW_EXT_texture_compression_s3tc || GLEW_EXT_texture_compression_dxt1)
                glCompressedTexImage3D(array, mip,
                                       channel ? GL_COMPRESSED_RED_RGTC1 : GL_COMPRESSED_RGB_S3TC_DXT1_EXT,
                                       side, side, layers, 0, GLsizei(blocks.size()), blocks.data());
            else {
                uncompress(expanded, blocks.data(), side, layers);
                GLint old;
                glGetIntegerv(GL_UNPACK_ALIGNMENT, &old);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
                glTexImage3D(array, mip, GL_RGB8, side, side, layers, 0, GL_RGB, GL_UNSIGNED_BYTE,
                             expanded.data());
                glPixelStorei(GL_UNPACK_ALIGNMENT, old);
            }
        }
    }
    if (input.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Unexpected bytes in walls.bin");
    glActiveTexture(GL_TEXTURE0);
    checkGL("building materials");
}
void Render::loadVehicles(const fs::path& assets) {
    std::ifstream input(assets / "data" / "vehicles.bin", std::ios::binary);
    auto expect = [](bool ok) {
        if (!ok)
            throw std::runtime_error("Missing or invalid vehicles.bin");
    };
    auto read = [&](void* data, size_t n) {
        expect(bool(input.read(static_cast<char*>(data), std::streamsize(n))));
    };
    char tag[4];
    uint32_t count = 0, layers = 0, side = 0;
    read(tag, 4);
    read(&count, 4);
    read(&layers, 4);
    read(&side, 4);
    expect(std::memcmp(tag, "FVR1", 4) == 0 && count == FirstDesign - firstVehicle && layers > 0 &&
           layers <= 64 && side == 1024);
    std::vector<uint8_t> buffer;
    std::vector<uint16_t> indices;
    constexpr GLsizei stride = 20;
    for (int i = firstVehicle; i < FirstDesign; i++) {
        char name[24];
        uint32_t n, base, mid, far;
        read(name, 24);
        read(&n, 4);
        read(&base, 4);
        read(&mid, 4);
        read(&far, 4);
        expect(name[23] == '\0' && std::strcmp(name, vehicleInfo[i - firstVehicle].name) == 0);
        expect(n >= 3 && n <= 65535 && base >= 3 && base < 650000 && mid <= base && far <= base &&
               base % 3 == 0 && mid % 3 == 0 && far % 3 == 0);
        buffer.resize(n * stride);
        indices.resize(base + mid + far);
        read(buffer.data(), buffer.size());
        read(indices.data(), indices.size() * 2);
        expect(*std::max_element(indices.begin(), indices.end()) < n);
        for (size_t p = 0; p < buffer.size(); p += stride)
            expect(buffer[p + 16] <= layers);
        glBindVertexArray(vao[i]);
        glBindBuffer(GL_ARRAY_BUFFER, mesh[i]);
        glBufferData(GL_ARRAY_BUFFER, buffer.size(), buffer.data(), GL_STATIC_DRAW);
        auto field = [](GLuint a, GLint size, GLenum type, GLboolean normalized, size_t offset) {
            glVertexAttribPointer(a, size, type, normalized, stride, reinterpret_cast<void*>(offset));
            glEnableVertexAttribArray(a);
        };
        field(0, 3, GL_SHORT, GL_TRUE, 0);
        field(1, 3, GL_BYTE, GL_TRUE, 6);
        field(7, 3, GL_UNSIGNED_BYTE, GL_TRUE, 9);
        field(8, 2, GL_HALF_FLOAT, GL_FALSE, 12);
        field(9, 4, GL_UNSIGNED_BYTE, GL_FALSE, 16);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, faces[i]);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * 2, indices.data(), GL_STATIC_DRAW);
        meshCount[i] = int(base);
        reduced[i][0].count = int(mid);
        reduced[i][0].offset = 2 * base;
        reduced[i][1].count = int(far);
        reduced[i][1].offset = 2 * (base + mid);
    }
    // All paint, hardware and texture pages share one array. A layer index
    // lives in each vertex. No material changes or decompression per draw.
    constexpr GLenum array = GL_TEXTURE_2D_ARRAY;
    glActiveTexture(GL_TEXTURE7);
    glGenTextures(1, &skins);
    glBindTexture(array, skins);
    glTexParameteri(array, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(array, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    if (GLEW_EXT_texture_filter_anisotropic)
        glTexParameterf(array, GL_TEXTURE_MAX_ANISOTROPY_EXT, 4.f);
    bool packed = GLEW_EXT_texture_compression_s3tc || GLEW_EXT_texture_compression_dxt1;
    GLint alignment = 4;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    std::vector<uint8_t> expanded;
    for (int mip = 0; side; side >>= 1, mip++) {
        auto size = std::max(side, 4u);
        buffer.resize(size * size * layers / 2);
        read(buffer.data(), buffer.size());
        if (packed)
            glCompressedTexImage3D(array, mip, GL_COMPRESSED_RGB_S3TC_DXT1_EXT, side, side, layers, 0,
                                   GLsizei(buffer.size()), buffer.data());
        else {
            uncompress(expanded, buffer.data(), int(side), int(layers));
            glTexImage3D(array, mip, GL_RGB8, side, side, layers, 0, GL_RGB, GL_UNSIGNED_BYTE, expanded.data());
        }
    }
    expect(input.peek() == std::char_traits<char>::eof());
    glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
    glActiveTexture(GL_TEXTURE0);
    checkGL("vehicle meshes");
}
} // namespace tide
