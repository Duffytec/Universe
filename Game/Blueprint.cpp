#include "Blueprint.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <numeric>
#include <string_view>
#include <charconv>
#include <stdexcept>
#include <cstring>
#include <cctype>
#include <map>
#include <random>

namespace tide {
namespace {
namespace fs = std::filesystem;
struct Tri {
    F p[3];
};
static_assert(sizeof(Tri) == 9 * sizeof(float));
constexpr size_t maxPositions = 1500000;
constexpr uint64_t bridgeBytes = 16 + 36 * uint64_t(maxSourceFacets);
constexpr auto limit = "设计过密   /   上限 200 万面、150 万顶点";
constexpr auto invalid = "文件格式或坐标无效";
constexpr auto openShell = "网格未封闭或边方向不一致";
constexpr auto cancelled = "已取消导入";
void ensure(bool ok, const char* msg) {
    if (!ok)
        throw std::runtime_error(msg);
}
V double3(F p) {
    return {p.x, p.y, p.z};
}
uint32_t hashKey(uint64_t x) {
    x ^= x >> 30;
    x *= UINT64_C(0xbf58476d1ce4e5b9);
    x ^= x >> 27;
    x *= UINT64_C(0x94d049bb133111eb);
    return uint32_t(x ^ (x >> 31));
}
uint32_t coordinates(F q) {
    uint32_t c[3];
    for (int k = 0; k < 3; ++k) {
        float a = q[k] == 0.f ? 0.f : q[k];
        std::memcpy(c + k, &a, 4);
    }
    return hashKey(((uint64_t(c[1]) << 32) | c[0]) ^ uint64_t(c[2]) * UINT64_C(0x243f6a8885a308d3));
}
struct Fields {
    const char* p;
    const char* end;
    std::string_view read() {
        while (p < end && static_cast<unsigned char>(*p) <= 32)
            ++p;
        auto start = p;
        while (p < end && static_cast<unsigned char>(*p) > 32)
            ++p;
        return {start, size_t(p - start)};
    }
    float number() {
        auto s = read();
        if (!s.empty() && s.front() == '+')
            s.remove_prefix(1);
        float v = 0.;
        auto result = std::from_chars(s.data(), s.data() + s.size(), v);
        ensure(result.ec == std::errc() && result.ptr == s.data() + s.size() && std::isfinite(v), invalid);
        return v;
    }
};
struct Mesh {
    // Use face indices even for STL, where all three endpoints are repeated.
    // The table holds offsets, not second copies of the coordinates.
    std::vector<F> points;
    std::vector<uint32_t> triangles, table;
    V min{1.e30}, max{-1.e30}, size, origin;
    double volume = 0., orientation = 1.;
    uint32_t original = 0;
    std::atomic<bool>& stop;
    explicit Mesh(std::atomic<bool>& abort) : stop(abort) {}
    void reserve(size_t n) {
        ensure(n <= maxSourceFacets, limit);
        triangles.reserve(3 * n);
        points.reserve(n / 2 + 32);
    }
    uint32_t weld(F q) {
        ensure(std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z) && std::abs(q.x) < 1.e7f &&
                   std::abs(q.y) < 1.e7f && std::abs(q.z) < 1.e7f,
               invalid);
        if (points.size() * 3 >= table.size() * 2) {
            table.assign(std::max<size_t>(2048, table.size() * 2), 0);
            uint32_t mask = uint32_t(table.size() - 1);
            for (size_t i = 0; i < points.size(); ++i) {
                uint32_t slot = coordinates(points[i]) & mask;
                while (table[slot])
                    slot = (slot + 1) & mask;
                table[slot] = uint32_t(i + 1);
            }
        }
        uint32_t mask = uint32_t(table.size() - 1), slot = coordinates(q) & mask;
        while (table[slot]) {
            uint32_t before = table[slot] - 1;
            if (points[before] == q)
                return before;
            slot = (slot + 1) & mask;
        }
        ensure(points.size() < maxPositions, limit);
        for (int k = 0; k < 3; ++k) {
            min[k] = std::min(min[k], double(q[k]));
            max[k] = std::max(max[k], double(q[k]));
        }
        points.push_back(q);
        table[slot] = uint32_t(points.size());
        return uint32_t(points.size() - 1);
    }
    void emit(uint32_t a, uint32_t b, uint32_t c) {
        ensure(triangles.size() < 3 * maxSourceFacets, limit);
        triangles.push_back(a);
        triangles.push_back(b);
        triangles.push_back(c);
    }
    static F millimetres(F p) { return F(p.x, p.z, -p.y) * .001f; }
    void textMesh(std::ifstream& f, bool stl, size_t bytes) {
        reserve(std::min<size_t>(maxSourceFacets, bytes / (stl ? 225 : 52)));
        std::vector<F> v;
        if (!stl)
            v.reserve(std::min<size_t>(maxPositions, bytes / 89));
        char line[16384];
        uint32_t tri[3];
        size_t next = 0;
        while (f.getline(line, sizeof(line))) {
            ensure(!stop.load(std::memory_order_relaxed), cancelled);
            Fields fields{line, line + f.gcount()};
            auto name = fields.read();
            if (name == (stl ? "vertex" : "v")) {
                F q{fields.number(), fields.number(), fields.number()};
                if (stl) {
                    tri[next++] = weld(millimetres(q));
                    if (next == 3) {
                        emit(tri[0], tri[1], tri[2]);
                        next = 0;
                    }
                } else {
                    ensure(v.size() < maxPositions, limit);
                    v.push_back(q);
                }
            } else if (!stl && name == "f") {
                int n = 0;
                for (;;) {
                    auto s = fields.read();
                    if (s.empty() || s.front() == '#')
                        break;
                    int i;
                    auto last = s.data() + std::min(s.size(), s.find('/'));
                    auto r = std::from_chars(s.data(), last, i);
                    ensure(r.ec == std::errc() && r.ptr == last && i != 0, invalid);
                    i = i < 0 ? i + int(v.size()) : i - 1;
                    ensure(i >= 0 && size_t(i) < v.size(), invalid);
                    tri[std::min(2, n)] = weld(v[i]);
                    if (++n >= 3) {
                        emit(tri[0], tri[1], tri[2]);
                        tri[1] = tri[2];
                    }
                }
                ensure(n >= 3, invalid);
            }
        }
        ensure(f.eof() && !f.bad() && next == 0, invalid);
    }
    void decode(const File& file, bool obj, bool bridge, bool step) {
        std::ifstream f(file, std::ios::binary);
        uintmax_t bytes = fs::file_size(file);
        ensure(f && bytes >= 16 && bytes <= (bridge ? bridgeBytes : 128ull * 1024 * 1024), invalid);
        uint32_t count = 0;
        bool binary = bridge;
        if (bridge) {
            char signature[4];
            ensure(f.read(signature, 4) && !memcmp(signature, "FTB1", 4) &&
                       f.read(reinterpret_cast<char*>(&count), 4) &&
                       f.read(reinterpret_cast<char*>(&volume), 8),
                   invalid);
            ensure(bytes == 16 + sizeof(Tri) * uint64_t(count), invalid);
            ensure(step ? volume > 0. && std::isfinite(volume) : volume == 0., invalid);
        } else if (!obj && bytes >= 84) {
            f.seekg(80);
            ensure(bool(f.read(reinterpret_cast<char*>(&count), 4)), invalid);
            binary = bytes == 84 + 50ull * count;
            if (!binary) {
                f.clear();
                f.seekg(0);
            }
        }
        if (binary) {
            reserve(count);
            constexpr int block = 1024;
            char buf[block * 50];
            int stride = bridge ? 36 : 50;
            for (uint32_t offset = 0; offset < count; offset += block) {
                ensure(!stop, cancelled);
                size_t n = std::min<uint32_t>(count - offset, block);
                ensure(bool(f.read(buf, n * stride)), invalid);
                for (size_t i = 0; i < n; ++i) {
                    Tri face;
                    std::memcpy(&face, buf + i * stride + (bridge ? 0 : 12), sizeof(Tri));
                    for (auto& p : face.p)
                        triangles.push_back(weld(bridge ? p : millimetres(p)));
                }
            }
        } else
            textMesh(f, !obj, size_t(bytes));
        original = uint32_t(triangles.size() / 3);
    }
    V normalized(F p) const { return (double3(p) - min) / size; }
    uint64_t key(uint32_t index) const {
        auto v = normalized(points[index]) * 2097151.;
        return (uint64_t(v.x + .5) << 42) | (uint64_t(v.y + .5) << 21) | uint64_t(v.z + .5);
    }
    void seams() {
        // Keep the original 21-bit seam tolerance only for adjacency.
        // Integrate mass on the unrounded source positions below.
        std::fill(table.begin(), table.end(), 0);
        std::vector<uint32_t> alias(points.size());
        uint32_t mask = uint32_t(table.size() - 1);
        for (uint32_t i = 0; i < points.size(); ++i) {
            auto code = key(i);
            uint32_t j = hashKey(code) & mask;
            while (table[j] && key(table[j] - 1) != code)
                j = (j + 1) & mask;
            if (!table[j])
                table[j] = i + 1;
            alias[i] = table[j] - 1;
        }
        std::vector<uint32_t>().swap(table);
        size_t n = 0;
        double six = 0., error = 0.;
        for (size_t i = 0; i < triangles.size(); i += 3) {
            auto p = triangles.data() + i;
            uint32_t a = alias[p[0]], b = alias[p[1]], c = alias[p[2]];
            if (a == b || b == c || c == a)
                continue;
            auto x = double3(points[p[0]]) - origin, y = double3(points[p[1]]) - origin,
                 z = double3(points[p[2]]) - origin;
            double d = x.Dot(y.Cross(z)) - error;
            double total = six + d;
            error = (total - six) - d;
            six = total;
            triangles[n++] = a;
            triangles[n++] = b;
            triangles[n++] = c;
        }
        triangles.resize(n);
        std::vector<uint32_t>().swap(alias);
        ensure(n >= 12, openShell);
        orientation = six < 0. ? -1. : 1.;
        if (!volume) {
            checkEdges();
            volume = std::abs(six) * (1000. / 6.);
        }
    }
    void checkEdges() {
        // Bin by the first endpoint. Only the second endpoint and one
        // orientation bit need storing. Each short fan is sorted locally.
        std::vector<uint32_t> cursor(points.size() + 1);
        auto edges = [&](auto callback) {
            for (size_t i = 0; i < triangles.size(); i += 3) {
                auto a = triangles[i], b = triangles[i + 1], c = triangles[i + 2];
                callback(a, b);
                callback(b, c);
                callback(c, a);
            }
        };
        edges([&](uint32_t a, uint32_t b) { ++cursor[std::min(a, b)]; });
        std::partial_sum(cursor.begin(), cursor.end(), cursor.begin());
        ensure(!stop, cancelled);
        std::vector<uint32_t> fans(triangles.size());
        edges(
            [&](uint32_t a, uint32_t b) { fans[--cursor[std::min(a, b)]] = (std::max(a, b) << 1) | (a > b); });
        for (size_t i = 0; i < points.size(); ++i) {
            if ((i & 16383) == 0)
                ensure(!stop, cancelled);
            auto start = fans.begin() + cursor[i], end = fans.begin() + cursor[i + 1];
            ensure(!((end - start) & 1), openShell);
            std::sort(start, end);
            for (auto it = start; it != end; it += 2)
                ensure(!(*it & 1) && it[1] == *it + 1 && (it == start || it[-2] != *it), openShell);
        }
    }
    void validate() {
        ensure(original >= 4 && points.size() >= 4, openShell);
        size = max - min;
        origin = (min + max) * .5;
        for (int i = 0; i < 3; ++i)
            ensure(size[i] > 1.e-7 && size[i] <= 250., "模型尺寸异常   /   检查单位");
        ensure(!stop, cancelled);
        seams();
        ensure(volume >= 1.e-7 && volume <= size.x * size.y * size.z * 1000.001,
               "体积无效   /   请检查闭合方向");
    }
    std::shared_ptr<Geometry> packed(std::atomic<bool>& stop) const {
        auto mesh = std::make_shared<Geometry>();
        std::map<std::array<int, 6>, uint16_t> shared;
        // Geometry budget is independent of billing. In successive passes
        // coarsen the fixed-point grid and discard collapsed triangles only.
        for (int grid : {65534, 256, 172, 112, 84, 62, 48, 33, 26, 20, 16, 12, 8, 5}) {
            ensure(!stop, "已取消导入");
            auto& v = mesh->vertices;
            auto& idx = mesh->indices;
            v.clear();
            idx.clear();
            shared.clear();
            for (size_t face = 0; face < triangles.size(); face += 3) {
                if ((face & 16383) == 0)
                    ensure(!stop, cancelled);
                V q[3];
                for (int j = 0; j < 3; ++j) {
                    V r = normalized(points[triangles[face + j]]);
                    for (int k = 0; k < 3; ++k)
                        q[j][k] = round((round(r[k] * grid) / grid - .5) * 65534.);
                }
                auto normal = (q[1] - q[0]).Cross(q[2] - q[0]) * orientation;
                if (normal.Dot(normal) < .5)
                    continue;
                auto sn = unit(normal) * 127.;
                for (int j : {0, 1, 2}) {
                    int a = orientation < 0. ? 2 - j : j;
                    std::array<int, 6> key;
                    for (int k = 0; k < 3; ++k) {
                        key[k] = int(q[a][k]);
                        key[k + 3] = int(lround(sn[k]));
                    }
                    auto entry = shared.emplace(key, uint16_t(v.size()));
                    if (entry.second) {
                        PackedVertex pv;
                        for (int k = 0; k < 3; ++k) {
                            pv.p[k] = int16_t(key[k]);
                            pv.n[k] = int8_t(key[k + 3]);
                            pv.rgb[k] = 255;
                        }
                        v.push_back(pv);
                    }
                    idx.push_back(entry.first->second);
                }
                if (idx.size() > 3 * maxFacets)
                    break;
            }
            if (idx.size() >= 12 && idx.size() <= 3 * maxFacets)
                return mesh;
        }
        throw std::runtime_error("无法在显示预算内保留外形   /   请先简化网格");
    }
};
struct Temporary {
    File dir, file;
    void create() {
        std::random_device rng;
        dir = fs::temp_directory_path() / ("universe-" + std::to_string(rng()) + "-" + std::to_string(rng()));
        ensure(fs::create_directory(dir), "无法创建临时目录");
        file = dir / "surface.ftb";
    }
    ~Temporary() {
        if (file.empty())
            return;
        std::error_code ec;
        fs::remove(file, ec);
        fs::remove(dir, ec);
    }
};
} // namespace
Conversion Importer::read(const File& file, const File& assets) {
    auto start = std::chrono::steady_clock::now();
    Conversion r;
    try {
        std::string ext = file.extension().u8string();
        for (char& c : ext)
            c = char(std::tolower(static_cast<unsigned char>(c)));
        bool step = ext == ".step" || ext == ".stp", blender = ext == ".blend", bridge = step || blender;
        ensure(bridge || ext == ".obj" || ext == ".stl", "支持 STL  OBJ  STEP  BLEND");
        ensure(fs::is_regular_file(file), "文件不存在");
        ensure(fs::file_size(file) <= (blender ? 192u
                                       : step  ? 64u
                                               : 128u) *
                                          1024 * 1024,
               "文件过大   /   网格 128 MiB   STEP 64 MiB   BLEND 192 MiB");
        ensure(!stop, cancelled);
        Temporary temp;
        if (bridge) {
            stage = 2;
            temp.create();
            convert(file, assets, temp.file, blender);
        }
        stage = 3;
        Mesh model(stop);
        model.decode(bridge ? temp.file : file, ext == ".obj", bridge, step);
        model.validate();
        stage = 4;
        Blueprint design;
        design.name = file.stem().u8string();
        if (design.name.empty() || design.name.size() > 120)
            design.name = "CAD";
        design.litres = model.volume;
        design.size = model.size;
        design.faces = model.original;
        design.mesh = model.packed(stop);
        ensure(design.valid(), invalid);
        r.design = std::move(design);
    } catch (const std::runtime_error& e) {
        if (dynamic_cast<const fs::filesystem_error*>(&e))
            r.error = "文件读取失败";
        else
            r.error = e.what();
    } catch (...) {
        r.error = "后台处理失败   /   请检查模型";
    }
    r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    return r;
}
} // namespace tide
