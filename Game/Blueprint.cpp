#include "Blueprint.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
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
constexpr size_t maxSource = 500000;
void ensure(bool ok, const char* msg) {
    if (!ok)
        throw std::runtime_error(msg);
}
constexpr auto limit = "模型超过 50 万面   /   请先减面";
constexpr auto invalid = "文件格式或坐标无效";
constexpr auto openShell = "网格未封闭或边方向不一致";
struct Text {
    std::vector<Tri>& triangles;
    bool stl;
    void read(std::ifstream& f) {
        std::string line, kind, value;
        std::vector<F> p;
        Tri tri;
        int next = 0;
        while (std::getline(f, line)) {
            ensure(line.size() < 16384, invalid);
            std::istringstream tokens(line);
            if (!(tokens >> kind))
                continue;
            if ((stl && kind == "vertex") || (!stl && kind == "v")) {
                F q;
                ensure(bool(tokens >> q.x >> q.y >> q.z), invalid);
                if (stl) {
                    // STL convention here is millimetres and Z-up, OBJ is metres and Y-up.
                    tri.p[next++] = F(q.x, q.z, -q.y) * .001f;
                    if (next == 3) {
                        triangles.push_back(tri);
                        next = 0;
                    }
                } else {
                    ensure(p.size() < 750000, limit);
                    p.push_back(q);
                }
            } else if (!stl && kind == "f") {
                int n = 0;
                while (tokens >> value) {
                    if (value.front() == '#')
                        break;
                    auto end = value.find('/');
                    int i = 0;
                    const char* last = value.data() + (end == std::string::npos ? value.size() : end);
                    auto result = std::from_chars(value.data(), last, i);
                    ensure(result.ec == std::errc() && result.ptr == last && i != 0, invalid);
                    i = i < 0 ? i + int(p.size()) : i - 1;
                    ensure(i >= 0 && i < int(p.size()), invalid);
                    tri.p[std::min(n, 2)] = p[i];
                    if (++n >= 3) {
                        triangles.push_back(tri);
                        tri.p[1] = tri.p[2];
                    }
                }
                ensure(n >= 3, invalid);
            }
            ensure(triangles.size() <= maxSource, limit);
        }
        ensure(next == 0, invalid);
    }
};
V double3(F p) {
    return {p.x, p.y, p.z};
}
struct Mesh {
    std::vector<Tri> src;
    V min{1.e30}, max{-1.e30}, size, origin;
    double volume = 0., orientation = 1.;
    void decode(const File& file, bool obj, bool bridge, bool step) {
        std::ifstream f(file, std::ios::binary);
        uintmax_t bytes = fs::file_size(file);
        ensure(f && bytes >= 16 && bytes <= 32 * 1024 * 1024, "网格为空或超过 32 MiB");
        uint32_t count = 0;
        if (bridge) {
            char magic[4];
            ensure(f.read(magic, 4) && !memcmp(magic, "FTB1", 4) &&
                       f.read(reinterpret_cast<char*>(&count), 4) &&
                       f.read(reinterpret_cast<char*>(&volume), 8),
                   invalid);
            ensure(count <= maxSource && bytes == 16 + count * sizeof(Tri), limit);
            ensure(step ? volume > 0. : volume == 0., invalid);
            src.resize(count);
            ensure(bool(f.read(reinterpret_cast<char*>(src.data()), sizeof(Tri) * count)), invalid);
            return;
        }
        if (!obj && bytes >= 84) {
            f.seekg(80);
            ensure(bool(f.read(reinterpret_cast<char*>(&count), 4)), invalid);
            if (bytes == 84 + 50ull * count) {
                ensure(count <= maxSource, limit);
                src.resize(count);
                char block[50];
                for (auto& tri : src) {
                    ensure(bool(f.read(block, sizeof(block))), invalid);
                    std::memcpy(&tri, block + 12, sizeof(Tri));
                    for (auto& q : tri.p)
                        q = F(q.x, q.z, -q.y) * .001f;
                }
                return;
            }
            f.clear();
            f.seekg(0);
        }
        Text{src, !obj}.read(f);
    }
    V normalized(F q) const { return (double3(q) - min) / size; }
    void validate(std::atomic<bool>& stop) {
        ensure(src.size() >= 4, openShell);
        for (auto& tri : src)
            for (auto q : tri.p)
                for (int i = 0; i < 3; ++i) {
                    ensure(std::isfinite(q[i]) && std::abs(q[i]) < 1.e7, invalid);
                    min[i] = std::min(min[i], double(q[i]));
                    max[i] = std::max(max[i], double(q[i]));
                }
        size = max - min;
        origin = (min + max) * .5;
        for (int i = 0; i < 3; ++i)
            ensure(size[i] > 1.e-7 && size[i] <= 250., "模型尺寸异常   /   检查单位");
        // 21 bits per axis make seams with repeated STL endpoints share one key.
        // Every undirected edge must occur exactly twice, in opposite directions.
        using Edge = std::pair<uint64_t, uint64_t>;
        std::vector<Edge> edges;
        if (!volume)
            edges.reserve(3 * src.size());
        double six = 0., error = 0.;
        for (auto& face : src) {
            V p[3];
            uint64_t id[3];
            for (int j = 0; j < 3; j++) {
                p[j] = double3(face.p[j]) - origin;
                auto u = normalized(face.p[j]) * 2097151.;
                id[j] = uint64_t(u.x + .5) << 42 | uint64_t(u.y + .5) << 21 | uint64_t(u.z + .5);
            }
            if (id[0] == id[1] || id[1] == id[2] || id[2] == id[0])
                continue;
            if (!volume)
                for (int j = 0; j < 3; ++j) {
                    auto a = id[j], b = id[(j + 1) % 3];
                    edges.emplace_back(std::min(a, b), (std::max(a, b) << 1) | uint64_t(a > b));
                }
            double d = p[0].Dot(p[1].Cross(p[2])) - error;
            double total = six + d;
            error = (total - six) - d;
            six = total;
        }
        ensure(!stop, "已取消导入");
        if (!volume) {
            std::sort(edges.begin(), edges.end());
            ensure(edges.size() >= 12 && edges.size() % 2 == 0, openShell);
            for (size_t i = 0; i < edges.size(); i += 2) {
                auto [a, b] = edges[i];
                ensure(!(b & 1) && edges[i + 1] == Edge(a, b + 1), openShell);
                if (i + 2 < edges.size())
                    ensure(edges[i + 2] != edges[i], openShell);
            }
            volume = std::abs(six) * (1000. / 6.);
        }
        orientation = six < 0. ? -1. : 1.;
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
            for (auto& f : src) {
                V q[3];
                for (int j = 0; j < 3; ++j) {
                    V r = normalized(f.p[j]);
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
        ensure(fs::file_size(file) <= (blender ? 96u : 32u) * 1024 * 1024,
               "文件过大   /   网格或 STEP 32 MiB   BLEND 96 MiB");
        Temporary temp;
        if (bridge) {
            stage = 2;
            temp.create();
            convert(file, assets, temp.file, blender);
        }
        stage = 3;
        Mesh model;
        model.decode(bridge ? temp.file : file, ext == ".obj", bridge, step);
        model.validate(stop);
        stage = 4;
        Blueprint design;
        design.name = file.stem().u8string();
        if (design.name.empty() || design.name.size() > 120)
            design.name = "CAD";
        design.litres = model.volume;
        design.size = model.size;
        design.faces = uint32_t(model.src.size());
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
