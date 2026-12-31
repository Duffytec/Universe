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
namespace {
// Split only the highest LOD into rigid subranges, once at upload. The
// original draw of the combined index buffer still serves all parked bikes.
// Components, not single vertex cuts, keep tyres and spokes intact.
void splitRunningGear(stockmesh::Reader& d, Shape shape, std::array<int, Scene::CycleRig::Parts>& ranges) {
    static_assert(int(Scene::CycleRig::Parts) == Scene::AxleRig::groups);
    using R = Scene::CycleRig;
    const auto count = d.current.count, total = d.current.close;
    struct Island {
        V lo{1.e5}, hi{-1.e5};
        int parent = 0, group = 0;
    };
    std::vector<Island> islands(count);
    for (unsigned k = 0; k < count; ++k)
        islands[k].parent = int(k);
    auto root = [&](int i) {
        while (i != islands[i].parent) {
            islands[i].parent = islands[islands[i].parent].parent;
            i = islands[i].parent;
        }
        return i;
    };
    auto& idx = d.indices;
    for (unsigned k = 0; k < total; k += 3) {
        int a = root(idx[k]);
        for (int j = 1; j < 3; ++j)
            islands[root(idx[k + j])].parent = a;
    }
    const auto& rig = stock(shape);
    for (unsigned k = 0; k < count; ++k) {
        int16_t q[3];
        std::memcpy(q, d.vertices.data() + stockmesh::stride * k, sizeof(q));
        V p = rig.centre + V(q[0] * rig.span.x, q[1] * rig.span.y, q[2] * rig.span.z) / 65534.;
        auto& r = islands[root(int(k))];
        r.lo = V(std::min(r.lo.x, p.x), std::min(r.lo.y, p.y), std::min(r.lo.z, p.z));
        r.hi = V(std::max(r.hi.x, p.x), std::max(r.hi.y, p.y), std::max(r.hi.z, p.z));
    }
    for (auto& r : islands) {
        V a = r.lo, b = r.hi, c = (a + b) * .5;
        if (shape != StreetCycle) {
            // Select complete islands using the original GLB hardpoints.
            // Rear bus wheels are duals, both rotate about the same shaft.
            if (b.y < a.y)
                continue;
            int wheel = (c.x > 0. ? 1 : 0) + (c.z > 0. ? 2 : 0);
            V hub = Scene::AxleRig::hub(shape, wheel);
            double width = shape == LowFloorBus && wheel >= 2 ? .344 : .165;
            auto inside = [](double lo, double hi, double mid, double width) {
                return lo >= mid - width && hi <= mid + width;
            };
            if (inside(a.x, b.x, hub.x, width) && inside(a.z, b.z, hub.z, hub.y + .008) &&
                inside(a.y, b.y, hub.y, hub.y + .008))
                r.group = wheel + 1;
            continue;
        }
        if (b.y < .711 && std::max(std::abs(a.x), std::abs(b.x)) < .033 &&
            std::abs(std::abs(c.z) - .56) < .268 && std::abs(c.y - .352) < .318)
            r.group = c.z < 0. ? R::Front : R::Rear;
        else if ((c.z < -.376 && b.z < -.12) || (a.y > .74 && b.z < .032))
            r.group = R::Bars;
        else if (a.y > .179 && b.y < .394 && a.z > -.127 && b.z < .30 && (a.x > .038 || b.x < -.038))
            r.group = R::Crank;
    }
    ranges.fill(0);
    std::vector<uint16_t> all;
    all.reserve(total);
    for (int group = 0; group < R::Parts; ++group) {
        for (unsigned i = 0; i < total; i += 3)
            if (islands[root(idx[i])].group == group)
                all.insert(all.end(), idx.begin() + i, idx.begin() + i + 3);
        ranges[group] = int(all.size());
    }
    std::copy(all.begin(), all.end(), idx.begin());
}

// At upload only, identify the source plate, cleat and two chain links by
// their cross-sections. Preserve all source indices and every coarser LOD.
// A different mesh or a missing shoe automatically keeps the static model.
void splitShoes(stockmesh::Reader& d, std::array<int, 2>& ranges) {
    using C = Crawler;
    const auto total = d.current.close;
    auto& shape = stock(EarthMover);
    std::vector<unsigned char> kind(d.current.count);
    for (unsigned i = 0; i < kind.size(); ++i) {
        int16_t q[3];
        std::memcpy(q, d.vertices.data() + stockmesh::stride * i, sizeof(q));
        auto p = shape.centre + V(q[0] * shape.span.x, q[1] * shape.span.y, q[2] * shape.span.z) / 65534.;
        double x = std::abs(std::abs(p.x) - .99);
        if (std::min({std::abs(x - .28), std::abs(x - .2744), std::abs(x - .14), std::abs(x - .09)}) > .001)
            continue;
        double y = p.y - C::height, z = p.z - std::clamp(p.z, C::front, C::back);
        double r2 = y * y + z * z;
        if (r2 < .309 * .309 || r2 > .482 * .482)
            continue;
        kind[i] = (p.x > 0. && p.y < .15 && std::abs(p.z - C::sample) < .1) ? 2 : 1;
    }
    auto& idx = d.indices;
    const int expected = 48 * 3;
    std::array<unsigned, 3> size{};
    auto segment = [&](unsigned i) {
        int k = std::min({kind[idx[i]], kind[idx[i + 1]], kind[idx[i + 2]]});
        return k == 2 ? 1 : k == 1 ? 2 : 0;
    };
    for (unsigned i = 0; i < total; i += 3)
        size[segment(i)] += 3;
    ranges = {};
    if (size[1] != expected || size[1] + size[2] != 2 * C::links * expected)
        return;
    ranges = {int(size[0]), int(size[1])};
    std::array<unsigned, 3> write{0, size[0], size[0] + size[1]};
    std::vector<uint16_t> sorted(total);
    for (unsigned i = 0; i < total; i += 3) {
        auto& cursor = write[segment(i)];
        std::copy_n(idx.begin() + i, 3, sorted.begin() + cursor);
        cursor += 3;
    }
    std::copy(sorted.begin(), sorted.end(), idx.begin());
}
} // namespace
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
        vertexCount[i - firstVehicle] = uint16_t(record.count);
        const auto base = record.close, mid = record.medium, far = record.far;
        if (i == StreetCycle)
            splitRunningGear(depot, Shape(i), cycleRanges);
        else if (int kit = Scene::AxleRig::index(i); kit >= 0)
            splitRunningGear(depot, Shape(i), axleRanges[kit]);
        else if (i == EarthMover)
            splitShoes(depot, shoeRanges);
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
void Render::Press::release() {
    if (!source)
        return;
    glDeleteVertexArrays(2, array);
    glDeleteVertexArrays(1, &source);
    glDeleteBuffers(2, buffer);
    type = -1;
    source = 0;
    bytes = 0;
}
void Render::updatePanels(const Game& game, const Scene& scene) {
    const auto& damage = game.panels[game.coach];
    if (scene.bent[0].shape >= 0)
        stampDamage(press, scene.bent, damage);
    else if (press.source && (!damage.peak() || game.system || game.work.stripped || game.cycling()))
        press.release();
    for (unsigned i = 0; i < nearbyPress.size(); ++i) {
        if (i < scene.nearbyCount) {
            const auto& a = scene.nearbyDents[i];
            stampDamage(nearbyPress[i], a.parts, a.panels);
        } else
            nearbyPress[i].release();
    }
}
void Render::stampDamage(Press& cache, const std::array<Scene::CarPart, 2>& parts, const Bodywork& damage) {
    if (cache.type == parts[0].shape && cache.state.dent == damage.dent)
        return;
    if (!cache.source) {
        glGenVertexArrays(1, &cache.source);
        glGenBuffers(2, cache.buffer);
        glGenVertexArrays(2, cache.array);
    }
    const auto& shell = stock(Shape(parts[0].shape));
    auto& stamp = press.shader;
    stamp.use();
    stamp.set("singleBody", int(parts[1].shape < 0));
    stamp.set("origin", shell.centre);
    stamp.set("extent", shell.span);
    float dent[8];
    for (int i = 0; i < 8; ++i)
        dent[i] = damage.dent[i] / 255.f;
    glUniform4fv(stamp.get("ends"), 1, dent);
    glUniform4fv(stamp.get("sides"), 1, dent + 4);
    glEnable(GL_RASTERIZER_DISCARD);
    cache.bytes = 0;
    // One replacement stream per selected damaged shell. All three index
    // levels, UVs, materials, transforms, and wheels stay in the depot.
    auto attr = [](GLuint a, int n, GLenum type, bool normalized, int stride, size_t offset) {
        glVertexAttribPointer(a, n, type, normalized ? GL_TRUE : GL_FALSE, stride,
                              reinterpret_cast<void*>(offset));
        glEnableVertexAttribArray(a);
    };
    const bool switching = cache.type != parts[0].shape;
    for (int i = 0; i < 2; ++i) {
        const int k = parts[i].shape;
        if (k < 0) {
            if (switching && cache.type >= 0) {
                // Release the previous glazing stream on a single-piece shell.
                glBindBuffer(GL_TRANSFORM_FEEDBACK_BUFFER, cache.buffer[i]);
                glBufferData(GL_TRANSFORM_FEEDBACK_BUFFER, 0, nullptr, GL_STATIC_COPY);
            }
            break;
        }
        auto count = vertexCount[k - firstVehicle];
        auto bytes = GLsizeiptr(count) * Press::stride;
        cache.bytes += size_t(bytes);
        auto& info = stock(Shape(k));
        stamp.set("partCentre", info.centre);
        stamp.set("partSpan", info.span);
        glBindVertexArray(cache.source);
        glBindBuffer(GL_ARRAY_BUFFER, mesh[k]);
        attr(0, 3, GL_SHORT, true, stockmesh::stride, 0);
        attr(1, 3, GL_BYTE, true, stockmesh::stride, 6);
        attr(7, 3, GL_UNSIGNED_BYTE, true, stockmesh::stride, 9);
        glBindBuffer(GL_TRANSFORM_FEEDBACK_BUFFER, cache.buffer[i]);
        glBufferData(GL_TRANSFORM_FEEDBACK_BUFFER, bytes, nullptr, GL_STATIC_COPY);
        glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, cache.buffer[i]);
        glBeginTransformFeedback(GL_POINTS);
        glDrawArrays(GL_POINTS, 0, count);
        glEndTransformFeedback();
        glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, 0);
        if (!switching)
            continue;
        glBindVertexArray(cache.array[i]);
        // Same bytes as the stock formats, with room for the moved
        // vertices to extend beyond the original bounding box.
        glBindBuffer(GL_ARRAY_BUFFER, cache.buffer[i]);
        attr(0, 3, GL_FLOAT, false, Press::stride, 0);
        attr(1, 3, GL_BYTE, true, Press::stride, 12);
        attr(7, 3, GL_UNSIGNED_BYTE, true, Press::stride, 16);
        glBindBuffer(GL_ARRAY_BUFFER, mesh[k]);
        attr(8, 2, GL_HALF_FLOAT, false, stockmesh::stride, 12);
        attr(9, 4, GL_UNSIGNED_BYTE, false, stockmesh::stride, 16);
        glBindBuffer(GL_ARRAY_BUFFER, instances[k]);
        for (int j = 0; j < 5; ++j) {
            attr(2 + j, j == 4 ? 4 : 3, GL_FLOAT, false, sizeof(Instance), sizeof(F) * j);
            glVertexAttribDivisor(2 + j, 1);
        }
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, faces[k]);
    }
    glDisable(GL_RASTERIZER_DISCARD);
    glBindVertexArray(0);
    cache.type = parts[0].shape;
    cache.state = damage;
    ++cache.generations;
}
} // namespace tide
