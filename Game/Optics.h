#pragma once
#include "World.h"
namespace tide {
constexpr int columns = 2048, angles = 512;
std::vector<float> opticalTable();
// The travelling observer uses a universal null-orbit atlas. Two patches
// meet at the critical impact parameter. Each column contains a turning
// radius and a pair of inverse functions linking azimuth and radius.
constexpr int lensHalf = 768, lensSegments = 256, lensWidth = lensHalf * 2, lensHeight = 2 * lensSegments + 3;
std::vector<float> rayAtlas();
constexpr int skyWidth = 3072, skyHeight = 1536;
using Sidereal = std::vector<uint8_t>;
constexpr int cellCount = 1024;
Sidereal sharpSources(const Catalog& catalog);
Sidereal loadSidereal(const std::filesystem::path& folder);
std::vector<uint8_t> celestial(const Catalog& catalog, int side, int w, int h, const Sidereal& field,
                               Sidereal pixels = {});
double unobscured(double gap, double light, double screen);
struct Sunlight {
    V axis;
    double angular, visible, glare, reflected;
};
struct SkyAdaptation {
    double last = -1.e20, gain = 1.;
    double update(double time, double light);
};
Sunlight meterSun(const Game& g, const EarthFrame& earth, V localEyeKm, V x, V y, V z, double sx, double sy,
                  V beta);
std::vector<uint8_t> waves(int w);
} // namespace tide
