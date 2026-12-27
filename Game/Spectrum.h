#pragma once
#include <algorithm>
#include <array>
#include <cmath>
namespace tide {
// RGB chromaticity and log2 luminance for one white-balanced display.
// CPU generated once. No wavelength loop in the draw path.
struct Emission {
    float r, g, b, logY;
};
constexpr int thermalSamples = 513;
constexpr double solarKelvin = 5772.;
inline std::array<Emission, thermalSamples> makeSpectrum() {
    struct Band {
        double weight, x, y, z, exponent;
    };
    std::array<Band, 81> bands{};
    // Piecewise Gaussian fit, Wyman, Sloan & Shirley (2013), eq. 4, table 1.
    for (int j = 0; j < int(bands.size()); ++j) {
        double nm = 380. + 5. * j;
        auto lobe = [=](double centre, double left, double right) {
            double v = (nm - centre) * (nm < centre ? left : right);
            return std::exp(-.5 * v * v);
        };
        double x = .362 * lobe(442., .0624, .0374) + 1.056 * lobe(599.8, .0264, .0323) -
                   .065 * lobe(501.1, .049, .0382);
        double y = .821 * lobe(568.8, .0213, .0247) + .286 * lobe(530.9, .0613, .0322);
        double z = 1.217 * lobe(437., .0845, .0278) + .681 * lobe(459., .0385, .0725);
        bands[j] = {std::pow(550. / nm, 5) * (j == 0 || j == 80 ? .5 : 1.), x, y, z, 1.438776877e7 / nm};
    }
    std::array<Emission, thermalSamples> lut{};
    for (int j = 0; j < thermalSamples; ++j) {
        double temperature = solarKelvin * std::exp2(9. * j / (thermalSamples - 1) - 4.5);
        double x = 0., y = 0., z = 0.;
        for (auto wavelength : bands) {
            double b = wavelength.weight / std::expm1(wavelength.exponent / temperature);
            x += b * wavelength.x;
            y += b * wavelength.y;
            z += b * wavelength.z;
        }
        double r = 3.2404542 * x - 1.5371385 * y - .4985314 * z;
        double g = -.969266 * x + 1.8760108 * y + .041556 * z;
        double b = .0556434 * x - .2040259 * y + 1.0572252 * z;
        double peak = std::max({r, g, b});
        auto toCode = [peak](double v) { return float(std::pow(std::max(v / peak, 0.), 1. / 2.2)); };
        lut[j] = {toCode(r), toCode(g), toCode(b), float(std::log2(y))};
    }
    float reference = lut[thermalSamples / 2].logY;
    for (auto& v : lut)
        v.logY -= reference;
    return lut;
}
static_assert(sizeof(Emission) == 4 * sizeof(float));
} // namespace tide
