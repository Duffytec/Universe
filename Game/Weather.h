#pragma once
#include "Geography.h"

namespace tide {
// Drive all terrestrial passes with the same small set of parameters.
// XY in turns so each periodic noise layer can wrap without rebasing.
struct Weather {
    static constexpr double width = 57344., driftPeriod = 3456000.;
    double u = 0., v = 0., height = 0., threshold = 0.;
    double cover = 0., mist = 0., sediment = 0., visible = 0.;
    double highU = 0., highV = 0.;
    static double phase(double seconds);
};

constexpr int cloudResolution = 64;
std::vector<uint8_t> cloudCells();

// Two direction maps are alternately sampled and rebuilt. The inactive
// image is never displayed until every strip refers to the same moment.
struct CloudWindow {
    struct Snapshot {
        Weather field{};
        V sun{};
        double seconds = 0.;
        V shift(const Weather& now) const;
    };
    struct Strip {
        int layer = 0, from = 0, rows = 0;
    };
    Snapshot image[2];
    int current = 0, writing = 0, side = 0;
    double transition = 0., previous = 0.;
    Strip advance(int resolution, const Weather& w, V light, double seconds);
};

// Keep only one compressed mip from the orbital atlas. No additional
// read, uncompressed image or texture allocation on the rendering path.
class CloudAtlas {
  public:
    static constexpr int level = 3, width = 4096 >> level, height = width / 2, bytes = width * height / 2;
    void initialise(const std::vector<uint8_t>& packed);
    double column(Geo g, double seconds) const;
    Weather site(V eye, double seconds) const;

  private:
    std::vector<uint8_t> blocks;
    double texel(int x, int y) const;
};
} // namespace tide
