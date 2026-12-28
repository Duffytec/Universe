// Offline lossless geometry packer. Textures are already GPU-native blocks.
// FVR1 -> FVM2. Reopen and compare all bytes before publishing the result.
#include "Stock.h"
#include "vendor/meshoptimizer/meshoptimizer.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <algorithm>
#include <array>
#include <stdexcept>

using namespace tide::stockmesh;
namespace fs = std::filesystem;

namespace {
void check(bool ok) {
    if (!ok)
        throw std::runtime_error("Mesh stream mismatch");
}
void emit(std::ostream& out, const void* data, size_t n) {
    check(bool(out.write(static_cast<const char*>(data), std::streamsize(n))));
}
void store(std::ostream& out, const Reader& m) {
    const auto& v = m.vertices;
    const auto& i = m.indices;
    unsigned count = m.current.count;
    std::vector<uint8_t> vb(meshopt_encodeVertexBufferBound(count, stride));
    std::vector<uint8_t> ib(meshopt_encodeIndexBufferBound(i.size(), count));
    std::vector<unsigned> faces(i.begin(), i.end());
    auto a = uint32_t(meshopt_encodeVertexBufferLevel(vb.data(), vb.size(), v.data(), count, stride, 3, 1));
    auto b = uint32_t(meshopt_encodeIndexBuffer(ib.data(), ib.size(), faces.data(), faces.size()));
    check(a && b);
    check(meshopt_decodeIndexBuffer(faces.data(), i.size(), sizeof(unsigned), ib.data(), b) == 0);
    std::vector<uint8_t> rotation((i.size() / 3 + 3) / 4);
    for (size_t t = 0; t < i.size() / 3; ++t) {
        auto* p = &faces[t * 3];
        const auto* ref = &i[t * 3];
        int move = 0;
        for (; move < 3; ++move)
            if (p[move] == ref[0] && p[(move + 1) % 3] == ref[1] && p[(move + 2) % 3] == ref[2])
                break;
        check(move < 3);
        rotation[t / 4] |= uint8_t(move << ((t % 4) * 2));
    }
    emit(out, &a, 4);
    emit(out, &b, 4);
    emit(out, vb.data(), a);
    emit(out, ib.data(), b);
    emit(out, rotation.data(), rotation.size());
}
void transfer(const fs::path& source, const fs::path& path, bool packed) {
    std::ifstream in(source, std::ios::binary);
    Reader m;
    m.open(in);
    check(m.file.packed() != packed);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    Header h = m.file;
    std::memcpy(h.tag, packed ? "FVM2" : "FVR1", 4);
    emit(out, &h, sizeof(h));
    for (unsigned k = 0; k < h.count; ++k) {
        m.next(in);
        emit(out, &m.current, sizeof(Record));
        if (packed)
            store(out, m);
        else {
            emit(out, m.vertices.data(), m.vertices.size());
            emit(out, m.indices.data(), m.indices.size() * 2);
        }
    }
    std::array<char, 65536> buffer{};
    for (size_t left = h.textureBytes(); left;) {
        auto n = std::min(left, buffer.size());
        check(bool(in.read(buffer.data(), std::streamsize(n))));
        emit(out, buffer.data(), n);
        left -= n;
    }
    check(in.peek() == std::char_traits<char>::eof() && bool(out.flush()));
    std::cout << h.count << " objects " << h.layers << " layers " << out.tellp() << " bytes\n";
}
void compare(const fs::path& source, const fs::path& encoded) {
    std::ifstream a(source, std::ios::binary), b(encoded, std::ios::binary);
    Reader x, y;
    x.open(a);
    y.open(b);
    check(x.file.count == y.file.count && x.file.layers == y.file.layers && x.file.side == y.file.side);
    size_t vertices = 0, indices = 0;
    for (unsigned k = 0; k < x.file.count; ++k) {
        x.next(a);
        y.next(b);
        check(!std::memcmp(&x.current, &y.current, sizeof(Record)));
        check(x.vertices == y.vertices && x.indices == y.indices);
        vertices += x.current.count;
        indices += x.indices.size();
    }
    std::array<char, 65536> l{}, r{};
    for (size_t left = x.file.textureBytes(); left;) {
        auto n = std::min(left, l.size());
        check(bool(a.read(l.data(), std::streamsize(n))) && bool(b.read(r.data(), std::streamsize(n))));
        check(!std::memcmp(l.data(), r.data(), n));
        left -= n;
    }
    check(a.peek() == std::char_traits<char>::eof() && b.peek() == std::char_traits<char>::eof());
    std::cout << vertices << " vertices " << indices << " indices " << x.file.textureBytes()
              << " texture bytes, identical\n";
}
} // namespace
int main(int argc, char** argv) {
    try {
        bool decode = argc == 4 && std::string(argv[1]) == "--decode";
        if (argc != 3 && !decode)
            throw std::runtime_error("stock_pack [--decode] source destination");
        fs::path src(argv[argc - 2]), dst(argv[argc - 1]);
        check(!fs::exists(dst));
        transfer(src, dst, !decode);
        compare(src, dst);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << "\n";
        return 1;
    }
}
