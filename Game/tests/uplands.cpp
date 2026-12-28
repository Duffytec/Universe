#include "Coast.h"
#include "Districts.h"
#include "Uplands.h"
#include <chrono>
#include <iostream>
#include <sstream>
#include <fstream>
using namespace tide;
int main(int argc, char** argv) {
    auto root = argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::path("Game/data");
    loadRelief(root);
    std::ifstream f(root / "uplands.bin", std::ios::binary);
    f.seekg(8);
    uint32_t count = 0;
    f.read(reinterpret_cast<char*>(&count), 4);
    if (count != 994)
        return 1;
    std::vector<Uplands> objects(count);
    double worst = 0.;
    size_t values = 0, probes = 0;
    std::array<int, 3> hist{};
    auto start = std::chrono::steady_clock::now();
    std::vector<int16_t> heights;
    for (uint32_t i = 0; i < count; ++i) {
        uint16_t id = 0;
        f.read(reinterpret_cast<char*>(&id), 2);
        auto& city = townSites().at(id);
        auto& terrain = objects[i];
        terrain.read(f);
        auto data = coastalSurvey(city.pos.x, city.pos.z);
        if (!f || city.field != int(i) || data.detail < .999 || data.detail > 1.00001) {
            std::cerr << city.name << " profile " << data.detail << "\n";
            return 2;
        }
        terrain.expand(heights);
        int n = terrain.edge;
        ++hist[n == 97 ? 0 : n == 49 ? 1 : 2];
        values += heights.size();
        int d = terrain.pitch();
        for (int z = 0; z < n; ++z)
            for (int x = 0; x < n; ++x) {
                double k = 0., u = d * (x - n / 2), v = d * (z - n / 2);
                double val = terrain.sample(u, v, 13., k);
                double expected = 13. + (heights[x + n * z] - 13.) * k;
                if (!std::isfinite(val) || val < -500. || val > 9000. || k < 0. || k > 1.)
                    return 3;
                worst = std::max(worst, std::abs(val - expected));
                if (k > .0)
                    ++probes;
            }
        for (double s : {-1., 1.}) {
            double weight = 0., edge = 9216. - d;
            double h = terrain.sample(s * std::nextafter(edge, 0.), 0., 29., weight);
            if (std::abs(h - 29.) > 1.e-8)
                return 4;
        }
    }
    if (f.peek() != std::char_traits<char>::eof())
        return 5;
    for (std::string bytes : {std::string(5, char(0)), std::string(8, char(97)), std::string(182, char(25))}) {
        std::istringstream q(bytes);
        Uplands data;
        try {
            data.read(q);
            return 6;
        } catch (const std::runtime_error&) {
        }
    }
    std::cout << count << " surveyed profiles, 192/384/768 m " << hist[0] << "/" << hist[1] << "/" << hist[2]
              << " samples " << values << " interpolated " << probes << " errors " << worst << " m in "
              << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() << " s\n";
    return worst > 1.e-6 || values < 2500000 || hist[0] < 100;
}
