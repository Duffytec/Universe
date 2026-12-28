#include "Uplands.h"
#include "Basis.h"
#include <istream>
#include <stdexcept>
#include <array>

namespace tide {
namespace {
constexpr char problem[] = "Damaged uplands data";
// The lookup is shared by all the terrain and road probes on this thread.
// Six slots cover overlapping urban charts without a global lock. The
// buffers are allocated only when a city is actually sampled.
const int16_t* pixels(const Uplands& m) {
    struct Page {
        const Uplands* owner = nullptr;
        uint64_t last = 0;
        std::vector<int16_t> heights;
    };
    struct Working {
        std::array<Page, 6> pages;
        uint64_t tick = 0;
        int active = 0;
    };
    thread_local Working table;
    auto& current = table.pages[table.active];
    if (current.owner == &m)
        return current.heights.data();
    int k = 0;
    for (int j = 0; j < int(table.pages.size()); ++j) {
        if (table.pages[j].owner == &m) {
            k = j;
            break;
        }
        if (table.pages[j].last < table.pages[k].last)
            k = j;
    }
    auto& slot = table.pages[k];
    if (slot.owner != &m) {
        m.expand(slot.heights);
        slot.owner = &m;
    }
    table.active = k;
    slot.last = ++table.tick;
    return slot.heights.data();
}
// Clamp the cubic to each interval so there are no new coastal pits or peaks.
double sample4(double a, double b, double c, double d, double t) {
    double s = b + .5 * t * ((c - a) + t * ((2. * a - 5. * b + 4. * c - d) + t * (3. * (b - c) + d - a)));
    return std::clamp(s, std::min(b, c), std::max(b, c));
}
} // namespace
void Uplands::read(std::istream& f) {
    uint16_t bytes = 0;
    f.read(reinterpret_cast<char*>(&edge), 1);
    f.read(reinterpret_cast<char*>(&first), 2);
    f.read(reinterpret_cast<char*>(&bytes), 2);
    if (!f || (edge != 25 && edge != 49 && edge != 97) || first < -500 || first > 9000)
        throw std::runtime_error(problem);
    int codes = (edge * edge - 1) / 16;
    if (bytes < codes || bytes > codes * 31)
        throw std::runtime_error(problem);
    packed.resize(bytes);
    if (!f.read(reinterpret_cast<char*>(packed.data()), bytes))
        throw std::runtime_error(problem);
    int data = codes;
    for (int i = 0; i < codes; ++i)
        data += (packed[i] & 15) + (packed[i] >> 4);
    if (data != bytes)
        throw std::runtime_error(problem);
}
void Uplands::expand(std::vector<int16_t>& h) const {
    // Every 8-sample run uses exactly b bytes. Its bit width b is in [0,15],
    // and the sum of widths has been checked against the record length.
    const int total = edge * edge;
    h.resize(total);
    h[0] = first;
    int k = 1, col = 1;
    auto src = packed.data() + (total - 1) / 16;
    for (int i = 0; k < total; ++i) {
        unsigned b = (packed[i >> 1] >> ((i & 1) * 4)) & 15u;
        unsigned mask = (1u << b) - 1;
        unsigned bits = 0, n = 0;
        for (int j = 0; j < 8; ++j) {
            while (n < b) {
                bits |= unsigned(*src++) << n;
                n += 8;
            }
            unsigned u = bits & mask;
            bits >>= b;
            n -= b;
            int residual = (u & 1u) ? -int((u + 1u) >> 1) : int(u >> 1);
            int pred;
            if (!col)
                pred = h[k - edge];
            else if (k < edge)
                pred = h[k - 1];
            else {
                int x = h[k - 1], z = h[k - edge], p = x + z - h[k - edge - 1];
                pred = std::clamp(p, std::min(x, z), std::max(x, z));
            }
            h[k++] = int16_t(std::clamp(pred + residual, -500, 9000));
            if (++col == edge)
                col = 0;
        }
    }
}
double Uplands::sample(double east, double south, double coarse, double& weight) const {
    weight = 0.;
    if (!edge)
        return coarse;
    double d = std::max(std::abs(east), std::abs(south));
    double step = pitch();
    // Always leave a border for the 4x4 footprint. Blend back to ETOPO
    // before this chart ends, independent of the loaded neighbourhood.
    double extent = 9216. - step;
    if (d >= extent)
        return coarse;
    weight = 1. - smooth((d - extent + 2260.) / 2260.);
    auto h = pixels(*this);
    double u = east / step + edge / 2, v = south / step + edge / 2;
    int x = std::clamp(int(u), 1, edge - 3), z = std::clamp(int(v), 1, edge - 3);
    const int16_t* r = h + (z - 1) * edge + x - 1;
    auto col = [&](int i) {
        auto p = r + i * edge;
        return sample4(p[0], p[1], p[2], p[3], u - x);
    };
    double height = sample4(col(0), col(1), col(2), col(3), v - z);
    // The DSM has a zero-valued ocean. Preserve the charted seabed.
    if (coarse < -1. && height < 2.)
        height += (coarse - height) * (1. - smooth((height - .25) / 1.75));
    return coarse + weight * (height - coarse);
}
} // namespace tide
