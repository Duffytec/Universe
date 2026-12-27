#include "World.h"
#include "Regolith.h"
#include <cstring>
#include <stdexcept>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace tide {
namespace {
constexpr int width = 5760, height = 2880;
constexpr size_t mapBytes = 8 + width * height / 64 * 68;
// The OS can evict any page. No 63 MiB float array on the title screen.
struct Altimeter {
    const uint8_t* raw = nullptr;
    ~Altimeter() { closeFile(); }
    void closeFile() {
        if (!raw)
            return;
#ifdef _WIN32
        UnmapViewOfFile(raw);
#else
        munmap(const_cast<uint8_t*>(raw), mapBytes);
#endif
        raw = nullptr;
    }
    void openFile(const std::filesystem::path& path) {
        closeFile();
#ifdef _WIN32
        HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            LARGE_INTEGER size{};
            if (GetFileSizeEx(file, &size) && size.QuadPart == mapBytes) {
                HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
                if (mapping) {
                    raw = static_cast<const uint8_t*>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, mapBytes));
                    CloseHandle(mapping);
                }
            }
            CloseHandle(file);
        }
#else
        int file = open(path.c_str(), O_RDONLY);
        if (file >= 0) {
            struct stat st{};
            if (fstat(file, &st) == 0 && st.st_size == static_cast<off_t>(mapBytes)) {
                void* p = mmap(nullptr, mapBytes, PROT_READ, MAP_PRIVATE, file, 0);
                if (p != MAP_FAILED)
                    raw = static_cast<const uint8_t*>(p);
            }
            close(file);
        }
#endif
        if (!raw || std::memcmp(raw, "FTLOLA01", 8)) {
            closeFile();
            throw std::runtime_error("Missing or malformed lola.bin");
        }
    }
    double altitude(int x, int y) const {
        x = (x + width) % width;
        const uint8_t* block = raw + 8 + ((y >> 3) * (width / 8) + (x >> 3)) * 68;
        int low = int(block[0]) + (int(block[1]) << 8);
        if (low >= 32768)
            low -= 65536;
        unsigned range = block[2] + (unsigned(block[3]) << 8);
        return .5 * low + range * block[4 + ((y & 7) << 3) + (x & 7)] * (.5 / 255.);
    }
} grid;
double polar[2]{};
inline double lerp(double a, double b, double t) {
    return a + (b - a) * t;
}
inline uint32_t hash(uint32_t n) {
    n = (n ^ (n >> 16)) * 0x7feb352du;
    n = (n ^ (n >> 15)) * 0x846ca68bu;
    return n ^ (n >> 16);
}
// Small unresolved basins are synthesised in 3D body coordinates. One
// compact, randomly displaced profile per lattice cell. No UV or tile seams.
double pit(V p, double spacing, uint32_t seed) {
    p = p / spacing;
    int i = int(floor(p.x)), j = int(floor(p.y)), k = int(floor(p.z));
    unsigned n = hash(uint32_t(i) * 0xd1b54a35u + uint32_t(j) * 0x85ebca6bu + uint32_t(k) * 0x35a7469bu + seed);
    V d{p.x - i - .29 - .42 * ((n >> 0) & 255) / 255., p.y - j - .29 - .42 * ((n >> 8) & 255) / 255.,
        p.z - k - .29 - .42 * ((n >> 16) & 255) / 255.};
    double r = .126 + .161 * (n >> 24) / 255.;
    double t = d.Dot(d) / (r * r);
    if (t >= 1.)
        return 0.;
    double b = 1. - t;
    return spacing * r * b * b * (.96 * t - .236);
}
double hills(V p, double step) {
    p = p / step;
    int x = int(floor(p.x)), y = int(floor(p.y)), z = int(floor(p.z));
    double u = smooth(p.x - x), v = smooth(p.y - y), w = smooth(p.z - z);
    constexpr unsigned dx = 0xbc8f1dabu, dy = 0x8da6b343u, dz = 0xd8163841u;
    unsigned a = uint32_t(x) * dx + uint32_t(y) * dy + uint32_t(z) * dz;
    auto row = [&](unsigned a) { return lerp(hash(a), hash(a + dx), u); };
    double result = lerp(lerp(row(a), row(a + dy), v), lerp(row(a + dz), row(a + dz + dy), v), w);
    return result * (1. / 4294967296.) - .5;
}
} // namespace

void mapAltimeter(const std::filesystem::path& directory) {
    grid.openFile(directory / "lola.bin");
    for (int k = 0; k < 2; k++) {
        double sum = 0.;
        for (int x = 0; x < width; x++)
            sum += grid.altitude(x, k ? height - 1 : 0);
        polar[k] = sum / width;
    }
}
const uint8_t* lolaBlocks() {
    return grid.raw + 8;
}
static_assert(lolaWidth * lolaRows * 4 == mapBytes - 8);
double moonRelief(Geo place) {
    double sx = (place.lon * (.5 / pi) + .5) * width - .5, sy = (.5 - place.lat / pi) * height - .5;
    int i = int(floor(sx)), j = int(floor(sy));
    auto row = [&](int y) { return lerp(grid.altitude(i, y), grid.altitude(i + 1, y), sx - i); };
    if (j < 0)
        return lerp(polar[0], row(0), saturate(2. * sy + 1.));
    if (j >= height - 1)
        return lerp(polar[1], row(height - 1), saturate(2. * (height - sy) - 1.));
    return lerp(row(j), row(j + 1), sy - j);
}
double moonDetail(V n) {
    V p = n * seleneM;
    return hills(p, 532.) * 48. + hills(p, 95.) * 9. + hills(p, 14.) * .93 + hills(p, 2.45) * .105 +
           pit(p, 1398., 1271) + pit(p, 247., 17) + pit(p, 69., 97) + pit(p, 15., 883) + pit(p, 3.7, 409);
}
double MoonGround::floor(double x, double z) const {
    V n = normal(x, z);
    return (seleneM + moonHeight(n)) * n.Dot(frame.y) - centre;
}
V MoonGround::slope(double x, double z, double span) const {
    return unit({floor(x - span, z) - floor(x + span, z), span * 2., floor(x, z - span) - floor(x, z + span)});
}
MoonAxes moonFrame(double earth) {
    V side = unit(moonOffset(earth)) * (-1.);
    V west = unit(side.Cross({0., 1., 0.}));
    return {side, west.Cross(side), west};
}
V lunarSpin(double earth) {
    MoonAxes a = moonFrame(earth - .5), b = moonFrame(earth + .5);
    return (a.x.Cross(b.x) + a.y.Cross(b.y) + a.z.Cross(b.z)) * .5;
}
} // namespace tide
