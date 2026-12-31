#include "Blueprint.h"
#include "World.h"
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <fstream>
#include <cstring>
#include <sstream>

using namespace tide;
namespace fs = std::filesystem;
namespace {
void check(bool ok, const char* label) {
    if (!ok)
        throw std::runtime_error(label);
}
struct Example {
    fs::path name;
    explicit Example(const std::string& ext)
        : name(fs::temp_directory_path() /
               ("universe-design-" +
                std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ext)) {}
    ~Example() {
        std::error_code ec;
        fs::remove(name, ec);
    }
};
void arrayTest(const File& root) {
    // A shallow plate of alternating mirrored tapered posts. Deliberately
    // retriangulate coplanar faces on odd rows, keeping the shell unchanged.
    Example obj(".obj");
    auto make = [&](bool change) {
        std::ofstream out(obj.name);
        for (int k = 0; k < 144; ++k) {
            bool reverse = k & 1;
            int i = k * 8 + 1;
            for (int j = 0; j < 8; ++j) {
                int x = (j & 1) ? 40 : 0;
                if ((j & 2) && (j & 1))
                    x = change && k == 63 ? 26 : 30;
                if (reverse)
                    x = 40 - x;
                out << "v " << (x + 55 * (k % 12)) * .001 << " " << ((j & 2) ? .032 : 0.) << " "
                    << (.055 * (k / 12) + (j & 4 ? .042 : 0.)) << "\n";
            }
            auto quad = [&](int a, int b, int c, int d) {
                if (reverse)
                    std::swap(b, d);
                if (k % 3 == 1) {
                    int t = a;
                    a = b;
                    b = c;
                    c = d;
                    d = t;
                }
                out << "f " << a + i << " " << b + i << " " << c + i << " " << d + i << "\n";
            };
            quad(0, 4, 6, 2);
            quad(1, 3, 7, 5);
            quad(0, 1, 5, 4);
            quad(2, 6, 7, 3);
            quad(0, 2, 3, 1);
            quad(4, 5, 7, 6);
        }
        out.close();
        Importer worker;
        return worker.read(obj.name, root).design;
    };
    auto a = make(false);
    check(a.valid() && a.mesh->copies() == 144 && a.mesh->indices.size() == 36, "coplanar repeated geometry");
    check(std::abs(a.litres - (144 * .035 * .032 * .042 * 1000.)) < .00002, "assembly source volume");
    check(std::count_if(a.mesh->pattern.begin(), a.mesh->pattern.end(), [](auto q) { return q[3] != 0; }) == 72,
          "mirrored instances");
    auto b = make(true);
    check(b.valid() && b.mesh->pattern.empty() && b.mesh->indices.size() == 144 * 36, "mismatched taper");
    Game g;
    check(g.work.addDesign(a) == Custom, "array library");
    Example path(".sav");
    Game h;
    check(g.save(path.name) && h.load(path.name) && h.work.library.at(0).mesh->pattern == a.mesh->pattern,
          "save transforms");
    std::stringstream packet;
    g.work.save(packet);
    auto stream = packet.str();
    stream.resize(stream.size() - 9);
    std::istringstream damaged(stream);
    Workshop reject;
    check(!reject.load(damaged), "truncated geometry");
    // Exercise the pre-v40 raw-geometry loader without writing an old save.
    std::stringstream raw;
    raw << "REFINERY3 1 0 0 0 0 1 0 0\n";
    for (int i = 0; i < Elements; ++i)
        raw << "0 ";
    raw << "\n\"plate\" " << b.litres << " " << b.faces << " " << b.size.x << " " << b.size.y << " " << b.size.z
        << " " << b.mesh->vertices.size() << " " << b.mesh->indices.size() << "\n";
    raw.write(reinterpret_cast<const char*>(b.mesh->vertices.data()),
              b.mesh->vertices.size() * sizeof(PackedVertex));
    raw.write(reinterpret_cast<const char*>(b.mesh->indices.data()), b.mesh->indices.size() * 2);
    raw << '\n';
    Workshop legacy;
    check(legacy.load(raw) && legacy.library[0].mesh->indices == b.mesh->indices, "legacy mesh");
    std::cout << "144 parts, 72 mirrors, changed taper and prior mesh format checked\n";
}
double ring(File file, int m, int n, bool flip = false) {
    uint32_t count = 2 * m * n;
    std::ofstream f(file, std::ios::binary);
    char hdr[80] = {};
    f.write(hdr, sizeof(hdr)).write(reinterpret_cast<const char*>(&count), 4);
    char block[50] = {};
    auto face = [&](F a, F b, F c) {
        if (flip)
            std::swap(b, c);
        F corners[] = {a, b, c};
        std::memcpy(block + 12, corners, 36);
        f.write(block, sizeof(block));
    };
    const double da = 2. * pi / m, db = 2. * pi / n;
    std::vector<F> first(n), second(n);
    for (int i = 0; i <= m; ++i) {
        double x = cos((i % m) * da), y = sin((i % m) * da);
        for (int j = 0; j < n; ++j) {
            double r = 240. + 65. * cos(j * db);
            second[j] = F(float(x * r), float(y * r), float(65. * sin(j * db)));
        }
        if (i)
            for (int j = 0; j < n; ++j) {
                int k = (j + 1) % n;
                face(first[j], second[j], second[k]);
                face(first[j], second[k], first[k]);
            }
        first.swap(second);
    }
    f.close();
    check(bool(f), "ring write");
    return 2000. * pi * pi * .24 * .065 * .065 * (sin(da) / da) * (sin(db) / db);
}
} // namespace
int main(int argc, char** argv) {
    bool full = argc > 2 && std::string(argv[2]) == "--full";
    int m = full ? 1024 : 512, n = full ? 960 : 512;
    Example path(".stl");
    auto expected = ring(path.name, m, n, true);
    Game g;
    Importer input;
    File root = File(argv[1]).parent_path();
    arrayTest(root);
    check(input.start(path.name, root), "start");
    input.stop = true;
    Conversion c;
    while (!input.poll(c))
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    check(!c.design.valid() && !c.error.empty(), "cancel");
    check(input.start(path.name, root), "restart");
    int ticks = 0;
    using Clock = std::chrono::steady_clock;
    double worst = 0.;
    while (!input.poll(c)) {
        auto a = Clock::now();
        g.step({});
        worst = std::max(worst, std::chrono::duration<double, std::milli>(Clock::now() - a).count());
        ++ticks;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    const auto& d = c.design;
    if (!c.error.empty())
        std::cerr << c.error << "\n";
    check(ticks && d.valid() && d.faces == 2u * m * n, "stream import");
    check(std::abs(d.litres - expected) < .000012, "source billing");
    const auto& mesh = *d.mesh;
    check(mesh.indices.size() / 3 <= maxFacets, "bounded index range");
    std::cout << d.faces << " source, " << mesh.indices.size() / 3 << " submitted faces. " << d.litres
              << " L vs " << expected << " L. " << c.seconds << " s, " << ticks << " world ticks, max " << worst
              << " ms\n";
    g.work.store = components(4500., 1400.);
    double mass = g.work.store.mass();
    Order recipe;
    recipe.product = g.work.addDesign(d);
    recipe.feed = Feed::Aluminium;
    check(recipe.product == Custom && g.print(recipe), "print");
    Example save(".sav");
    Game clone;
    check(g.save(save.name) && clone.load(save.name) && clone.work.library.size() == 1, "save");
    check(!mesh.detail[0].empty() && !mesh.detail[1].empty() && mesh.detail[1].size() < mesh.detail[0].size() &&
              mesh.detail[0].size() < mesh.indices.size() &&
              clone.work.library.at(0).mesh->detail == mesh.detail,
          "level persistence");
    check(clone.work.addDesign(d) == Custom && clone.work.library.size() == 1, "one library item");
    check(clone.dismantle(1) && std::abs(clone.work.store.mass() - mass) < 1.e-7, "reclaim");
    std::cout << "Source " << fs::file_size(path.name) << " B, save " << fs::file_size(save.name) << " B\n";
    std::ofstream(path.name, std::ios::binary | std::ios::app).put('!');
    check(!input.read(path.name, root).design.valid(), "wrong length");
    std::ofstream f(path.name, std::ios::binary);
    char header[84] = {};
    uint32_t count = maxSourceFacets + 1;
    std::memcpy(header + 80, &count, 4);
    f.write(header, sizeof(header));
    f.seekp(83ull + count * 50ull);
    f.put(0);
    f.close();
    check(!input.read(path.name, root).design.valid(), "source limit");
    return 0;
}
