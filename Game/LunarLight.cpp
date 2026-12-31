#include "LunarLight.h"
#include "Regolith.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>

namespace tide {
namespace {
constexpr int width = 4096, height = 2048, columns = 5760, rows = 2880;
// Same pixel centres as the WAC luminance atlas. Nine taps cover the
// support of a radius-3 Lanczos downsample at a ratio of 45/32.
struct Filter {
    int first;
    int weight[9]{};
    Filter(int k, int n) {
        const double scale = 45. / 32.;
        const double x = (k + .5) * scale - .5;
        first = std::clamp(int(std::floor(x + .5)) - 4, 0, n - 9);
        double total = 0., raw[9]{};
        for (int i = 0; i < 9; ++i) {
            double t = (first + i - x) * (pi / scale);
            if (std::abs(t) < 3. * pi) {
                double f = t == 0. ? 1. : std::sin(t) * std::sin(t / 3.) * 3. / (t * t);
                total += f;
                raw[i] = f;
            }
        }
        int remain = 8192;
        for (int i = 0; i < 9; ++i) {
            weight[i] = int(std::lround(raw[i] * 8192. / total));
            remain -= weight[i];
        }
        // Preserve a constant height exactly at every phase.
        weight[int(std::floor(x + .5)) - first] += remain;
    }
};
// One row of BC4 blocks. Identical endpoints and nearest-code selection
// as the offline RGTC1 writer. A reciprocal per block replaces 16 integer
// divisions. The numerator never exceeds 1912.
inline void pack(const uint8_t* plane, uint8_t* dest) {
    for (int i = 0; i < width; i += 4) {
        uint8_t lo = 255, hi = 0;
        for (int y = 0; y < 4; ++y)
            for (int x = 0; x < 4; ++x) {
                uint8_t v = plane[i + y * width + x];
                lo = std::min(lo, v);
                hi = std::max(hi, v);
            }
        uint64_t word = hi | (uint64_t(lo) << 8);
        if (hi > lo) {
            unsigned span = hi - lo, reciprocal = ((1u << 20) + span - 1u) / span;
            for (int y = 0; y < 4; ++y)
                for (int x = 0; x < 4; ++x) {
                    uint8_t v = plane[i + y * width + x];
                    unsigned rank = (unsigned(7 * (hi - v) + span / 2) * reciprocal) >> 20;
                    unsigned code = rank == 0 ? 0 : rank == 7 ? 1 : rank + 1;
                    word |= uint64_t(code) << (16 + 3 * (4 * y + x));
                }
        }
        std::memcpy(dest + 2 * i, &word, 8);
    }
}
// No full-size intermediate height field, normals or BC4 atlas. Read the
// memory-mapped lander elevation blocks on a single worker. Nine source
// scanlines, three filtered rows and four output rows per normal axis.
struct LightRows {
    const uint8_t* map;
    using Row = std::array<int, width>;
    std::vector<Filter> kernel;
    std::array<int, columns> input;
    Row filtered[9], sample[3];
    uint8_t east[4 * width], north[4 * width];
    int previous = -1, output = -1;
    explicit LightRows(const uint8_t* source) : map(source) {
        kernel.reserve(width);
        for (int x = 0; x < width; ++x)
            kernel.emplace_back(x, columns);
    }
    void line(int y) {
        // LOLA scanlines run north to south, the texture uses south first.
        int j = rows - 1 - y;
        auto b = map + (j >> 3) * (columns / 8) * 68;
        for (int k = 0; k < columns; k += 8, b += 68) {
            int16_t base;
            uint16_t span;
            std::memcpy(&base, b, 2);
            std::memcpy(&span, b + 2, 2);
            int low = base * 4;
            auto p = b + 4 + (j & 7) * 8;
            for (int i = 0; i < 8; ++i)
                input[k + i] = std::clamp(low + (span * p[i] * 4 + 127) / 255, -131071, 131071);
        }
        auto& dst = filtered[y % 9];
        for (int i = 0; i < width; ++i) {
            auto& f = kernel[i];
            const auto* a = input.data() + f.first;
            int total = 0;
            for (int t = 0; t < 9; ++t)
                total += a[t] * f.weight[t];
            dst[i] = std::clamp((total + 4096) >> 13, -131071, 131071);
        }
    }
    void resample(int y) {
        Filter f(y, rows);
        while (previous < f.first + 8)
            line(++previous);
        auto& d = sample[y % 3];
        d.fill(0);
        for (int k = 0; k < 9; ++k) {
            auto& src = filtered[(f.first + k) % 9];
            const int w = f.weight[k];
            for (int i = 0; i < width; ++i)
                d[i] += w * src[i];
        }
        for (auto& v : d)
            v = std::clamp((v + 4096) >> 13, -131071, 131071);
    }
    void generate(int base, int n, uint8_t* x, uint8_t* y) {
        // Heights in eighths of a metre, Q13 resampling, Q16 grades.
        // Integer work keeps the later patch stream independent of FMA.
        constexpr double gradient = 65536. * 235. / (16. * (2. * pi * seleneM / width));
        for (int row = base; row < base + n; ++row) {
            int before = std::max(0, row - 1), after = std::min(row + 1, height - 1);
            while (output < after)
                resample(++output);
            auto& a = sample[before % 3];
            auto& b = sample[row % 3];
            auto& c = sample[after % 3];
            int du = int(std::lround(gradient / std::max(.08, std::sin((row + .5) * pi / height))));
            int dv = int(std::lround(gradient * (after - before < 2 ? 2. : 1.)));
            auto code = [](int v) { return uint8_t(std::clamp(128 + ((v + 32768) >> 16), 0, 255)); };
            auto dx = east + (row & 3) * width, dy = north + (row & 3) * width;
            for (int i = 0; i < width; ++i) {
                dx[i] = code((b[(i + 1) & (width - 1)] - b[(i - 1) & (width - 1)]) * du);
                dy[i] = code((c[i] - a[i]) * dv);
            }
            if (row % 4 == 3) {
                pack(east, x);
                pack(north, y);
                x += width * 2;
                y += width * 2;
            }
        }
    }
};

// Each 64-byte piece starts with a bitset naming its changed blocks.
// Changed blocks start with a second bitset followed by replacement
// bytes. Avoid touching the other 93% of bytes in the prediction.
bool restore(uint8_t* dst, const std::vector<uint8_t>& patch) {
    auto p = patch.begin();
    for (size_t at = 0; at < LunarNormals::bytes; at += 64) {
        if (p == patch.end())
            return false;
        unsigned a = *p++;
        for (int i = 0; a; i += 8, a >>= 1) {
            if (!(a & 1))
                continue;
            if (p == patch.end())
                return false;
            unsigned b = *p++;
            for (int j = 0; b; ++j, b >>= 1) {
                if (!(b & 1))
                    continue;
                if (p == patch.end())
                    return false;
                dst[at + i + j] = *p++;
            }
        }
    }
    return p == patch.end();
}
} // namespace

struct LunarNormals::Rows : LightRows {
    int base = 0;
    using LightRows::LightRows;
};
LunarNormals::LunarNormals(const uint8_t* elevation) : lines(std::make_unique<Rows>(elevation)) {}
LunarNormals::~LunarNormals() = default;
void LunarNormals::next(uint8_t* dst) {
    if (lines->base >= height)
        throw std::out_of_range("Too many lunar normal strips");
    lines->generate(lines->base, stride, dst, dst + bytes / 2);
    lines->base += stride;
}
uint8_t* LunarLight::Packet::append(int level, int layer, int y, int rows, size_t n) {
    if (count >= int(spans.size()) || n > pixels.size() - size)
        throw std::out_of_range("Invalid lunar strip");
    uint8_t* dst = pixels.data() + size;
    spans[count++] = {level, layer, 4096 >> level, std::max(1, 2048 >> level), y, rows, size, n};
    size += n;
    return dst;
}
LunarLight::LunarLight(const std::filesystem::path& path, const uint8_t* elevation)
    : worker([this, path, elevation] {
          try {
              read(path, elevation);
          } catch (const std::exception&) {
              // A truncated or incompatible stream falls back to the distant
              // Moon. An incomplete texture level is never exposed.
          }
          {
              std::lock_guard<std::mutex> guard(lock);
              done = true;
          }
          ready.notify_all();
      }) {}
LunarLight::~LunarLight() {
    cancel();
    if (worker.joinable())
        worker.join();
}
void LunarLight::cancel() {
    {
        std::lock_guard<std::mutex> guard(lock);
        closing = true;
    }
    ready.notify_all();
}
bool LunarLight::cancelled() const {
    std::lock_guard<std::mutex> guard(lock);
    return closing;
}
bool LunarLight::exhausted() const {
    std::lock_guard<std::mutex> guard(lock);
    return done && (closing || produced == taken);
}
const LunarLight::Packet* LunarLight::poll(bool wait) {
    std::unique_lock<std::mutex> guard(lock);
    if (wait)
        ready.wait(guard, [this] { return closing || done || produced != taken; });
    if (closing || taken == produced)
        return nullptr;
    return &(*slots)[taken % slots->size()];
}
void LunarLight::consume() {
    {
        std::lock_guard<std::mutex> guard(lock);
        ++taken;
    }
    ready.notify_all();
}
bool LunarLight::publish() {
    std::unique_lock<std::mutex> guard(lock);
    if (closing)
        return false;
    ++produced;
    ready.notify_all();
    ready.wait(guard, [this] { return closing || produced - taken < int(slots->size()); });
    if (closing)
        return false;
    auto& next = (*slots)[produced % slots->size()];
    next.count = 0;
    next.size = 0;
    return true;
}
uint64_t LunarLight::checksum(const uint8_t* pixels, size_t size) {
    uint64_t hash = 14695981039346656037ull;
    for (size_t i = 0; i < size; i += sizeof(uint64_t)) {
        uint64_t word;
        std::memcpy(&word, pixels + i, sizeof word);
        hash = (hash ^ word) * 1099511628211ull;
    }
    return hash;
}
void LunarLight::read(const std::filesystem::path& path, const uint8_t* elevation) {
    slots.reset(new Pool);
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in)
        return;
    bool packed = in.tellg() != std::streampos(full);
    in.seekg(0);
    if (packed) {
        char tag[8];
        if (!elevation || !in.read(tag, 8) || std::memcmp(tag, magic, 8))
            return;
    }
    auto valid = [&in](const uint8_t* pixels, size_t bytes) {
        uint64_t expected;
        return in.read(reinterpret_cast<char*>(&expected), sizeof expected) &&
               checksum(pixels, bytes) == expected;
    };
    auto bucket = [this]() -> Packet& { return (*slots)[produced % slots->size()]; };
    for (int level = 12; level >= 0; --level) {
        int w = 4096 >> level, h = std::max(1, 2048 >> level);
        int layers = packed && level == 0 ? 1 : 3;
        for (int layer = 0; layer < layers; ++layer)
            for (int y = 0; y < h; y += 128) {
                int rows = std::min(128, h - y);
                size_t n = blockBytes(w, rows);
                if (bucket().size + n > budget && !publish())
                    return;
                uint8_t* dest = bucket().append(level, layer, y, rows, n);
                if (!in.read(reinterpret_cast<char*>(dest), n) || (packed && !valid(dest, n)))
                    return;
            }
    }
    if (packed) {
        if (!publish())
            return;
        static_assert(LunarNormals::bytes == budget);
        LunarNormals prediction(elevation);
        std::vector<uint8_t> patch;
        for (int y = 0; y < LunarNormals::height; y += LunarNormals::stride) {
            uint32_t n;
            if (!in.read(reinterpret_cast<char*>(&n), 4) || n < budget / 64 || n > budget * 73 / 64)
                return;
            patch.resize(n);
            if (!in.read(reinterpret_cast<char*>(patch.data()), n))
                return;
            auto& batch = bucket();
            uint8_t* dest = batch.append(0, 1, y, LunarNormals::stride, budget / 2);
            batch.append(0, 2, y, LunarNormals::stride, budget / 2);
            prediction.next(dest);
            if (!restore(dest, patch) || !valid(dest, budget))
                return;
            if (y + LunarNormals::stride < LunarNormals::height && !publish())
                return;
        }
    }
    if (in.peek() == EOF)
        publish();
}
} // namespace tide
