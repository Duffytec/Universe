#include "Stock.h"
#include "vendor/meshoptimizer/meshoptimizer.h"
#include <algorithm>
#include <stdexcept>

namespace tide::stockmesh {
namespace {
void require(bool ok) {
    if (!ok)
        throw std::runtime_error("Missing or invalid vehicles.bin");
}
void read(std::istream& in, void* p, size_t n) {
    require(bool(in.read(static_cast<char*>(p), std::streamsize(n))));
}
} // namespace
size_t Header::textureBytes() const {
    size_t bytes = 0;
    for (auto d = side; d; d >>= 1) {
        size_t width = std::max(4u, d);
        bytes += width * width * layers / 2;
    }
    return bytes;
}
void Reader::open(std::istream& in) {
    read(in, &file, sizeof(file));
    require((file.packed() || !std::memcmp(file.tag, "FVR1", 4)) && file.count > 0 && file.count <= 512 &&
            file.layers > 0 && file.layers <= 64 && file.side == 1024);
}
void Reader::next(std::istream& in) {
    auto& r = current;
    read(in, &r, sizeof(r));
    require(r.name[23] == '\0' && r.count >= 3 && r.count <= 65535 && r.close >= 3 && r.close < 650000 &&
            r.medium <= r.close && r.far <= r.close && r.close % 3 == 0 && r.medium % 3 == 0 && r.far % 3 == 0);
    size_t n = r.count, all = r.close + r.medium + r.far;
    vertices.resize(n * stride);
    indices.resize(all);
    if (!file.packed()) {
        read(in, vertices.data(), vertices.size());
        read(in, indices.data(), all * 2);
    } else {
        uint32_t vb, ib;
        read(in, &vb, 4);
        read(in, &ib, 4);
        require(vb > 0 && vb <= meshopt_encodeVertexBufferBound(n, stride) && ib > 0 &&
                ib <= meshopt_encodeIndexBufferBound(all, n));
        scratch.resize(vb);
        read(in, scratch.data(), vb);
        require(!meshopt_decodeVertexBuffer(vertices.data(), n, stride, scratch.data(), vb));
        scratch.resize(ib);
        read(in, scratch.data(), ib);
        require(!meshopt_decodeIndexBuffer(indices.data(), all, 2, scratch.data(), ib));
        // The triangle codec may rotate a face cyclically. Restore the exact
        // original last vertex for flat attributes such as the material id.
        scratch.resize((all / 3 + 3) / 4);
        read(in, scratch.data(), scratch.size());
        for (size_t t = 0; t < all / 3; ++t) {
            int shift = (scratch[t / 4] >> ((t % 4) * 2)) & 3;
            auto* v = indices.data() + t * 3;
            if (shift) {
                require(shift <= 2);
                uint16_t a = v[0], b = v[1];
                v[0] = v[shift];
                v[1] = shift == 1 ? v[2] : a;
                v[2] = shift == 1 ? a : b;
            }
        }
    }
    require(*std::max_element(indices.begin(), indices.end()) < n);
    for (size_t p = 0; p < vertices.size(); p += stride)
        require(vertices[p + 16] <= file.layers);
}
} // namespace tide::stockmesh
