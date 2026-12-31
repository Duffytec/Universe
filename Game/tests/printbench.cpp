#include "Blueprint.h"
#include "World.h"
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <fstream>
#include <cstring>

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
