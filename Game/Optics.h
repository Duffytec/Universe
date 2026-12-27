#pragma once
#include "World.h"
namespace tide {
constexpr int columns = 2048, angles = 512;
std::vector<float> opticalTable();
constexpr int skyWidth = 3072, skyHeight = 1536;
using Sidereal = std::vector<uint8_t>;
constexpr int cellCount = 1024;
Sidereal sharpSources(const Catalog& catalog);
Sidereal loadSidereal(const std::filesystem::path& folder);
std::vector<uint8_t> celestial(const Catalog& catalog, int side, int w, int h, const Sidereal& field);
double unobscured(double gap, double light, double screen);
struct Sunlight {
    V axis;
    double angular, visible, glare;
};
Sunlight meterSun(const Game& g, const EarthFrame& earth, V localEyeKm, V x, V y, V z, double sx, double sy,
                  V beta);
std::vector<uint8_t> waves(int w);
} // namespace tide
