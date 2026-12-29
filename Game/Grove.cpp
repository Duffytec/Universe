#include "Render.h"
#include "BlockTexture.h"
#include <fstream>
#include <stdexcept>

namespace tide {
void Grove::init(const fs::path& data) {
    std::ifstream file(data / "grove.bin", std::ios::binary);
    auto read = [&](void* dst, size_t bytes) {
        if (!file.read(static_cast<char*>(dst), bytes))
            throw std::runtime_error("Invalid grove.bin");
    };
    char tag[8];
    read(tag, 8);
    if (std::string(tag, 8) != "FTTREE02")
        throw std::runtime_error("Unrecognized grove mesh set");
    glGenVertexArrays(5, vao);
    glGenBuffers(5, groups);
    glGenBuffers(4, geometry);
    glGenBuffers(4, faces);
    std::vector<uint8_t> scratch, expanded;
    for (int i = 0; i < 5; ++i) {
        glBindVertexArray(vao[i]);
        glBindBuffer(GL_ARRAY_BUFFER, groups[i]);
        for (int j = 0; j < 2; ++j) {
            glVertexAttribPointer(5 + j, 4, GL_FLOAT, GL_FALSE, sizeof(Plant),
                                  reinterpret_cast<void*>(size_t(j * 16)));
            glEnableVertexAttribArray(5 + j);
            glVertexAttribDivisor(5 + j, 1);
        }
        if (i == 4)
            break;
        uint32_t nv, ni;
        read(&nv, 4);
        read(&ni, 4);
        if (nv < 3 || nv > 65535 || ni < 3 || ni > 60000 || ni % 3)
            throw std::runtime_error("Grove mesh size");
        scratch.resize(nv * 16);
        read(scratch.data(), scratch.size());
        glBindBuffer(GL_ARRAY_BUFFER, geometry[i]);
        glBufferData(GL_ARRAY_BUFFER, scratch.size(), scratch.data(), GL_STATIC_DRAW);
        auto vertex = [&](int id, int components, GLenum type, bool normalized, size_t offset) {
            glVertexAttribPointer(id, components, type, normalized, 16, reinterpret_cast<void*>(offset));
            glEnableVertexAttribArray(id);
        };
        vertex(0, 3, GL_SHORT, true, 0);
        vertex(1, 3, GL_BYTE, true, 6);
        vertex(2, 1, GL_UNSIGNED_BYTE, false, 9);
        vertex(3, 2, GL_UNSIGNED_SHORT, true, 10);
        vertex(4, 1, GL_UNSIGNED_BYTE, true, 14);
        std::vector<uint16_t> index(ni);
        read(index.data(), ni * 2);
        if (*std::max_element(index.begin(), index.end()) >= nv)
            throw std::runtime_error("Grove index");
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, faces[i]);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, ni * 2, index.data(), GL_STATIC_DRAW);
        count[i] = int(ni);
    }
    glBindVertexArray(0);
    std::array<uint8_t, 63 * 4> crop{};
    read(crop.data(), crop.size());
    for (size_t i = 0; i < crop.size(); i += 4) {
        if (crop[i] >= crop[i + 2] || crop[i + 1] >= crop[i + 3] || crop[i + 2] > 192 || crop[i + 3] > 192)
            throw std::runtime_error("Forest view bounds");
        for (int j = 0; j < 4; ++j)
            rects[i + j] = crop[i + j] / 192.f;
    }
    glGenTextures(2, textures);
    for (int i = 0; i < 2; ++i) {
        int n = i ? 192 : 512, layers = i ? 63 : 5;
        constexpr GLenum target = GL_TEXTURE_2D_ARRAY;
        glActiveTexture(GL_TEXTURE4 + i);
        glBindTexture(target, textures[i]);
        glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        for (int level = 0; n; n /= 2, ++level) {
            int pitch = (n + 3) & ~3;
            scratch.resize(pitch * pitch * layers);
            read(scratch.data(), scratch.size());
            if (GLEW_EXT_texture_compression_s3tc)
                glCompressedTexImage3D(target, level, GL_COMPRESSED_RGBA_S3TC_DXT5_EXT, n, n, layers, 0,
                                       GLsizei(scratch.size()), scratch.data());
            else {
                unpackBlocks<true>(expanded, scratch.data(), n, layers);
                glTexImage3D(target, level, GL_RGBA8, n, n, layers, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                             expanded.data());
            }
        }
    }
    if (file.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Unexpected bytes in grove.bin");
    glActiveTexture(GL_TEXTURE0);
    checkGL("vegetation buffers");
}
void Grove::gather(const Landscape::Tile& tile, const View& view, V origin, int quality) {
    const double scale = quality == 2 ? 1. : quality ? .716 : .468;
    const double radius = tile.radius + 33.;
    if ((tile.centre - view.pos).GetSquaredLength() > (radius + 2254. * scale) * (radius + 2254. * scale) ||
        !view.visible(tile.centre, radius))
        return;
    V corner = V(tile.origin.x, 0., tile.origin.z) - view.pos;
    V delta = view.pos - origin;
    const double start = quality == 2 ? 178. : quality ? 145. : 94.;
    for (const auto& group : tile.forest) {
        V rel = corner + V(group.x / 32., group.y, group.z / 32.);
        double d2 = rel.GetSquaredLength();
        double max = group.reach * scale;
        double min = start * (.72 + .00194 * group.phase);
        if (d2 >= max * max || d2 < min * min || !view.visible(view.pos + rel + V(0, 10., 0), 31.))
            continue;
        // Sink through the ground, with a separate phase per stand. No
        // random frame jitter and no transparent sorting pass in the forest.
        double fade = smooth((d2 / (min * min) - 1.) * .58) * smooth((1. - d2 / (max * max)) * 2.12);
        if (fade < .036)
            continue;
        float h = group.scale * (24.f / 181.f);
        rel.y -= h * (1. - fade) * .91;
        stands.push_back({floats(rel + delta), h, group.dx / 127.f, group.dz / 127.f, group.tone / 255.f,
                          float(group.kind)});
    }
}
void Grove::draw(const View& view, const Scene& scene, int pass, Stats& stats, const Program& program, V center,
                 double span, double seaLevel) {
    auto& field = scene.plants;
    for (auto& list : visible)
        list.clear();
    // Reflections and shadow maps sample the same silhouette at reduced
    // geometry density. A blade never enters the reflection pass.
    for (auto p : field) {
        int species = int(p.kind);
        V c = scene.moving.origin + V(p.base.x, p.base.y + .5 * p.h, p.base.z);
        double d2 = (c - view.pos).GetSquaredLength();
        if (pass == 2) {
            if ((c - center).GetSquaredLength() > 2.39 * span * span || (species == 3 && d2 > 3. * 3.))
                continue;
        } else {
            if (pass == 1) {
                if (species == 3 || d2 > 287. * 287.)
                    continue;
                c.y = 2. * seaLevel - c.y;
            }
            if (!view.visible(c, p.h * .87))
                continue;
        }
        double near = (pass == 0   ? (stats.quality == 2 ? 4.15
                                      : stats.quality    ? 2.45
                                                         : 1.18)
                       : pass == 2 ? 1.85
                                   : 1.2);
        double threshold = std::clamp(near * p.h * (.91 + .18 * p.tone), 3., 43.);
        int group = (species != 3 && d2 > threshold * threshold) ? 4 : species;
        visible[group].push_back(p);
    }
    if (!pass)
        visible[4].insert(visible[4].end(), stands.begin(), stands.end());
    glDisable(GL_CULL_FACE);
    GLint mode = program.get("sliced");
    for (int i = 0; i < 5; ++i) {
        auto& list = visible[i];
        if (list.empty())
            continue;
        glBindVertexArray(vao[i]);
        glBindBuffer(GL_ARRAY_BUFFER, groups[i]);
        glBufferData(GL_ARRAY_BUFFER, list.size() * sizeof(Plant), list.data(), GL_STREAM_DRAW);
        glUniform1i(mode, i == 4);
        if (i == 4)
            glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(list.size()));
        else
            glDrawElementsInstanced(GL_TRIANGLES, count[i], GL_UNSIGNED_SHORT, nullptr, GLsizei(list.size()));
        if (!pass)
            stats.visible += int(list.size());
        ++stats.calls;
    }
    glEnable(GL_CULL_FACE);
}
Grove::~Grove() {
    glDeleteBuffers(5, groups);
    glDeleteBuffers(4, geometry);
    glDeleteBuffers(4, faces);
    glDeleteTextures(2, textures);
    glDeleteVertexArrays(5, vao);
}
} // namespace tide
