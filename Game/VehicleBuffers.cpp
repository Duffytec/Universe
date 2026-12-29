#include "ArtInput.h"
#include "Render.h"
#include "Signs.h"
#include "BlockTexture.h"
#include "Stock.h"
#include <fstream>
#include <cstring>
#include <stdexcept>

namespace tide {
void Render::loadWalls(const fs::path& assets) {
    ArtInput input(assets / "data" / "walls.bin");
    char tag[8];
    uint32_t header[3];
    if (!input.read(tag, 8) || std::string(tag, 8) != "FTWALL01" ||
        !input.read(reinterpret_cast<char*>(header), 12) || header[0] != 18 || header[1] != 512 ||
        header[2] != 256)
        throw std::runtime_error("Missing or invalid walls.bin");
    std::ifstream board(assets / "data" / "shops.bin", std::ios::binary);
    // Eight shop elevations use the same two samplers and mip layout.
    // Appending both arrays keeps the lettering index relative to wallColor.
    ArtInput shops(assets / "data" / "arcades.bin");
    if (!shops.read(tag, 8) || std::string(tag, 8) != "FTDELI01")
        throw std::runtime_error("Missing or invalid arcades.bin");
    // Share the BC4 sampler with glass and lettering. Colour layers and
    // original lettering indices stay in place.
    ArtInput roofs(assets / "data" / "roofing.bin");
    if (!roofs.read(tag, 8) || std::string(tag, 8) != "FTRFBC41")
        throw std::runtime_error("Missing or invalid roofing.bin");
    constexpr unsigned finishes = 4;
    const auto places = Signs::header(board);
    board.seekg(places, std::ios_base::cur);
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
        const int layers = int(header[0] + Signs::titles);
        for (int side = int(header[1 + channel]), mip = 0; side; side >>= 1, ++mip) {
            int width = std::max(4, side);
            size_t slice = size_t(width) * width / 2;
            size_t walls = slice * header[0], shopBytes = slice * Signs::titles;
            blocks.resize(walls + shopBytes);
            if (!input.read(reinterpret_cast<char*>(blocks.data()), std::streamsize(walls)))
                throw std::runtime_error("Short wall mip");
            if (channel)
                Signs::expand(shops, blocks.data() + walls, shopBytes);
            else if (!shops.read(reinterpret_cast<char*>(blocks.data() + walls), std::streamsize(shopBytes)))
                throw std::runtime_error("Short shop elevation mip");
            const auto depth = layers + (channel ? int(Signs::sheets + finishes) : 0);
            if (channel) {
                const size_t offset = blocks.size(), extra = size_t(width) * width * Signs::sheets / 2;
                blocks.resize(offset + extra + slice * finishes);
                Signs::expand(board, blocks.data() + offset, extra);
                if (!roofs.read(reinterpret_cast<char*>(blocks.data() + offset + extra),
                                std::streamsize(slice * finishes)))
                    throw std::runtime_error("Short roof material mip");
            }
            if (channel || useDxt1)
                glCompressedTexImage3D(array, mip,
                                       channel ? GL_COMPRESSED_RED_RGTC1 : GL_COMPRESSED_RGB_S3TC_DXT1_EXT,
                                       side, side, depth, 0, GLsizei(blocks.size()), blocks.data());
            else {
                unpackBlocks(expanded, blocks.data(), side, layers);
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
    if (shops.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Unexpected bytes in arcades.bin");
    if (roofs.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Unexpected roof material data");
    if (board.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Unexpected lettering data");
    glActiveTexture(GL_TEXTURE0);
    checkGL("building materials");
}
void Render::loadVehicles(const fs::path& assets) {
    ArtInput input(assets / "data" / "vehicles.bin");
    auto expect = [](bool ok) {
        if (!ok)
            throw std::runtime_error("Missing or invalid vehicles.bin");
    };
    auto read = [&](void* data, size_t n) {
        expect(bool(input.read(static_cast<char*>(data), std::streamsize(n))));
    };
    stockmesh::Reader depot;
    depot.open(input);
    expect(depot.file.count == FirstDesign - firstVehicle);
    uint32_t layers = depot.file.layers, side = depot.file.side;
    constexpr auto stride = stockmesh::stride;
    auto& buffer = depot.vertices;
    auto& indices = depot.indices;
    for (int i = firstVehicle; i < FirstDesign; i++) {
        depot.next(input);
        const auto& record = depot.current;
        expect(std::strcmp(record.name, vehicleInfo[i - firstVehicle].name) == 0);
        const auto base = record.close, mid = record.medium, far = record.far;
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
    GLint alignment = 4;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    std::vector<uint8_t> expanded;
    for (int mip = 0; side; side >>= 1, mip++) {
        auto size = std::max(side, 4u);
        buffer.resize(size * size * layers / 2);
        read(buffer.data(), buffer.size());
        if (useDxt1)
            glCompressedTexImage3D(array, mip, GL_COMPRESSED_RGB_S3TC_DXT1_EXT, side, side, layers, 0,
                                   GLsizei(buffer.size()), buffer.data());
        else {
            unpackBlocks(expanded, buffer.data(), int(side), int(layers));
            glTexImage3D(array, mip, GL_RGB8, side, side, layers, 0, GL_RGB, GL_UNSIGNED_BYTE, expanded.data());
        }
    }
    expect(input.peek() == std::char_traits<char>::eof());
    glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
    glActiveTexture(GL_TEXTURE0);
    checkGL("vehicle meshes");
}
} // namespace tide
