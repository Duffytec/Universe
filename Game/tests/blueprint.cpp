#include "Blueprint.h"
#include "World.h"
#include <fstream>
#include <chrono>
#include <thread>
#include <iostream>
#include <iomanip>

using namespace tide;
namespace fs = std::filesystem;
#define TEST(q)                                                                                                \
    do {                                                                                                       \
        if (!(q)) {                                                                                            \
            std::cerr << __LINE__ << " " << #q << " failed\n";                                                 \
            return 1;                                                                                          \
        }                                                                                                      \
    } while (0)
int main(int argc, char** argv) {
    File base = File(argv[1]).parent_path(), fixtures = base / "data" / "designs";
    bool cad = argc >= 3 && std::string(argv[2]) == "--studio";
    Importer importer;
    Game g;
    g.work.store = components(3000., 864.);
    const double litres = .326057494515178;
    auto tmp = fs::current_path() /
               fs::u8path("CAD test 空格 " +
                          std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp);
    for (auto ext : {".obj", ".stl", ".step", ".blend"}) {
        if (!cad && (ext == std::string(".step") || ext == std::string(".blend")))
            continue;
        auto file = tmp / fs::u8path(std::string("底座 7") + ext);
        fs::copy_file(fixtures / (std::string("Saddle") + ext), file);
        TEST(importer.start(file, base));
        TEST(!importer.start(file, base));
        Conversion result;
        int frames = 0;
        double worst = 0.;
        while (!importer.poll(result)) {
            auto start = std::chrono::steady_clock::now();
            g.step({});
            ++frames;
            worst = std::max(
                worst,
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        fs::remove(file);
        if (!result.error.empty())
            std::cerr << ext << " " << result.error << "\n";
        TEST(result.error.empty() && result.design.valid());
        auto& d = result.design;
        std::cout << std::setprecision(10) << ext << " " << d.faces << " triangles, " << d.litres << " L, "
                  << result.seconds << " s in background with " << frames << " simulation ticks (max " << worst
                  << " ms)\n";
        TEST(std::abs(d.litres - litres) < (ext == std::string(".step") ? 1.e-7 : .0005));
        TEST(length(d.size - V(.2, .048, .096)) < 1.e-5);
        TEST(g.work.addDesign(d) >= Custom);
    }
    Order a;
    a.product = Custom;
    a.feed = Feed::Aluminium;
    double original = g.work.store.mass();
    TEST(g.print(a));
    auto file = tmp / "roundtrip.sav";
    Game clone;
    TEST(g.save(file) && clone.load(file));
    fs::remove(file);
    TEST(clone.work.find(1) && clone.work.library[0].valid());
    TEST(clone.dismantle(1) && std::abs(clone.work.store.mass() - original) < 1.e-8);
    File obj = tmp / "defective.obj";
    for (auto invalid : {"v 0 0 0\nv 0 1 0\nv 0 0 1\nf 1 2 3\n",
                         "v 0 0 0\nv 0 1 0\nv 0 0 1\nv 1 1 0\nf 1 2 -4\nf 1 2 3\nf 1 3 4\nf 2 3 4\n",
                         "v 0 0 0\nv 0 1 0\nv nan 0 1\nf 1 2 3\n", "v 0 0 0\nv 0 1 0\nv 0 0 1\nf 1 2 32765\n",
                         "v 0 0 0\nv 0 1 0\nv 0 0 1\nv 1 0 0\nf 1 2 3\nf 1 2 4\nf 3 4 2\nf 1 3 4\n"}) {
        std::ofstream(obj) << invalid;
        TEST(!importer.read(obj, base).design.valid());
    }
    std::ofstream(obj).seekp(34 << 20).put('x');
    TEST(!importer.read(obj, base).design.valid());
    // Exactly closed, regularly subdivided box. Full resolution volume must
    // survive a drastic reduction in triangles submitted to the GPU.
    std::ofstream dense(obj);
    int index = 1;
    for (int axis = 0; axis < 3; ++axis)
        for (int sign : {0, 1}) {
            int n = 130;
            for (int i = 0; i <= n; ++i)
                for (int j = 0; j <= n; ++j) {
                    V p;
                    p[axis] = sign;
                    p[(axis + 1) % 3] = double(i) / n;
                    p[(axis + 2) % 3] = double(j) / n;
                    dense << "v " << p.x << " " << p.y << " " << p.z << "\n";
                }
            for (int i = 0; i < n; ++i)
                for (int j = 0; j < n; ++j) {
                    int s = index + i * (n + 1) + j, a = s + n + 1, b = s + 1;
                    if (!sign)
                        std::swap(a, b);
                    dense << "f " << s << " " << a << " " << s + n + 2 << " " << b << "\n";
                }
            index += (n + 1) * (n + 1);
        }
    dense.close();
    auto big = importer.read(obj, base);
    if (!big.error.empty())
        std::cerr << big.error << std::endl;
    TEST(big.design.valid());
    double value = big.design.litres;
    std::cout << "Reduction: " << big.design.faces << " -> " << big.design.mesh->indices.size() / 3
              << " triangles, " << value << " L, " << big.seconds << " s\n";
    TEST(std::abs(value - 1000.) < 1.e-6 && big.design.mesh->indices.size() <= 3 * maxFacets);
    TEST(importer.start(fixtures / "Saddle.obj", base));
    importer.task.wait();
    importer.stop = true;
    Conversion result;
    TEST(importer.poll(result) && !result.design.valid() && result.error == "已取消导入");
    g.luna.landed = true;
    for (bool mars : {false, true}) {
        g.luna.mars = mars;
        TEST(!g.print(Order{}));
    }
    fs::remove(obj);
    fs::remove(tmp);
    return 0;
}
