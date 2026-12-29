#include "Weather.h"
#include <stdexcept>
namespace tide {
namespace {
double turnFraction(double v) {
    return v - std::floor(v);
}
double blend(double a, double b, double t) {
    return a + (b - a) * t;
}
} // namespace
std::vector<uint8_t> cloudCells() {
    // A seamless 64^3 R8 field, shared across all daytime and cloud
    // types. Eight cells per axis, one jittered site in each. Fold
    // coarse turbulence into the radii before quantising. The caller
    // frees this small staging buffer immediately after upload.
    constexpr int n = cloudResolution;
    constexpr int side = 8;
    static_assert(n % side == 0);
    Random rng{0x4dbc93e3u};
    std::array<F, side * side * side> sites;
    for (auto& p : sites) {
        p.x = float(rng.range(.117, .883));
        p.y = float(rng.range(.117, .883));
        p.z = float(rng.range(.117, .883));
    }
    std::vector<uint8_t> out(n * n * n);
    auto idx = [](int x, int y, int z) { return ((z & 7) * side + (y & 7)) * side + (x & 7); };
    constexpr int pitch = n / side;
    for (int k = 0; k < side; ++k)
        for (int j = 0; j < side; ++j)
            for (int i = 0; i < side; ++i) {
                F local[27];
                int count = 0;
                for (int dz = -1; dz <= 1; ++dz)
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx) {
                            local[count++] =
                                sites[idx(i + dx, j + dy, k + dz)] + F(float(dx), float(dy), float(dz));
                        }
                auto val = [&](int x, int y, int z) { return sites[idx(i + x, j + y, k + z)].x; };
                for (int z = 0; z < pitch; ++z)
                    for (int y = 0; y < pitch; ++y)
                        for (int x = 0; x < pitch; ++x) {
                            F v((x + .5f) / pitch, (y + .5f) / pitch, (z + .5f) / pitch);
                            float distance = 2.f;
                            for (auto& a : local)
                                distance = std::min(distance, (v - a).GetSquaredLength());
                            double u = smooth(v.x), vv = smooth(v.y), w = smooth(v.z);
                            auto bilinear = [&](int l) {
                                return blend(blend(val(0, 0, l), val(1, 0, l), u),
                                             blend(val(0, 1, l), val(1, 1, l), u), vv);
                            };
                            double low = blend(bilinear(0), bilinear(1), w);
                            double d = .516 + (.494 - std::sqrt(distance)) * 1.089 + .589 * (low - .5);
                            out[((k * pitch + z) * n + j * pitch + y) * n + i * pitch + x] =
                                uint8_t(255. * saturate(d) + .5);
                        }
            }
    return out;
}
double Weather::phase(double seconds) {
    return turnFraction(seconds / driftPeriod);
}
void CloudAtlas::initialise(const std::vector<uint8_t>& packed) {
    if (packed.size() != bytes)
        throw std::invalid_argument("Unexpected cloud mip size");
    blocks = packed;
}
double CloudAtlas::texel(int x, int y) const {
    x &= width - 1;
    y = std::clamp(y, 0, height - 1);
    const uint8_t* p = blocks.data() + 8 * ((y / 4) * (width / 4) + x / 4);
    unsigned bit = ((x & 3) + 4 * (y & 3)) * 3;
    // RGTC1 selectors are little endian. Do not over-read the final
    // byte for the sixteenth texel or assume any particular alignment.
    unsigned i = 2 + bit / 8;
    unsigned code = ((p[i] | (i == 7 ? 0 : p[i + 1] << 8)) >> (bit & 7)) & 7;
    double a = p[0] / 255., b = p[1] / 255.;
    if (code < 2)
        return code == 0 ? a : b;
    if (a > b)
        return blend(a, b, (code - 1) / 7.);
    return code < 6 ? blend(a, b, (code - 1) / 5.) : double(code == 7);
}
double CloudAtlas::column(Geo g, double seconds) const {
    if (blocks.empty())
        return 0.;
    double u = width * turnFraction(.5 + g.lon / (2. * pi) - Weather::phase(seconds)) - .5;
    double v = height * saturate(.5 + g.lat / pi) - .5;
    int i = int(std::floor(u)), j = int(std::floor(v));
    double a = blend(texel(i, j), texel(i + 1, j), u - i);
    double b = blend(texel(i, j + 1), texel(i + 1, j + 1), u - i);
    return blend(a, b, v - j);
}
Weather CloudAtlas::site(V eye, double seconds) const {
    Weather w;
    const auto loc = geography(eye);
    const auto land = regionAt(eye.x, eye.z);
    const double global = column(loc, seconds);
    // A low-frequency weather front follows the same Earth-relative
    // phase as the orbital cloud map. Smaller clouds advect in projected
    // metres. The two layers have independent velocities and periods.
    const double humid = saturate(.36 + .45 * land.forest + .23 * land.crops - .46 * land.surfaceDryness());
    w.cover = saturate(.038 + 1.17 * global + .098 * humid);
    const double ceiling = 1840. + 710. * land.surfaceDryness() - 646. * w.cover + std::max(0., land.mean);
    w.height = std::max(1., ceiling - eye.y);
    w.visible = smooth((w.height - 18.) / 552.);
    w.u = turnFraction(.2630 + eye.x / Weather::width - 9.75 * seconds / Weather::width);
    w.v = turnFraction(.5879 + eye.z / Weather::width + 2.26 * seconds / Weather::width);
    w.highU = turnFraction(.7923 + eye.x / (2. * Weather::width) - 22.14 * seconds / (2. * Weather::width));
    w.highV = turnFraction(.3551 + eye.z / (2. * Weather::width) - .91 * seconds / (2. * Weather::width));
    w.threshold = .656 - .331 * w.cover;
    // Air and water colour are stylistic approximations, not sensor data.
    // Forest and urban cover come from the continuously interpolated biome.
    double lowland = smooth((448. - land.mean) / 460.);
    double plains = 1. - smooth(land.roughness);
    double wet = saturate(humid * .45 + lowland * .25 + land.urban * .22);
    w.mist =
        saturate(.07 + .13 * wet + .13 * land.urban + .73 * w.cover * w.cover + .08 * land.surfaceDryness());
    w.sediment = saturate(.12 + lowland * (.42 * plains + .43 * land.urban + .27 * land.crops) +
                          .05 * std::abs(std::sin(loc.lat)));
    return w;
}
V CloudWindow::Snapshot::shift(const Weather& now) const {
    const double altitude = now.height + 325.;
    return V(std::remainder(now.u - field.u, 1.) * Weather::width / altitude, (field.height + 325.) / altitude,
             std::remainder(now.v - field.v, 1.) * Weather::width / altitude);
}
CloudWindow::Strip CloudWindow::advance(int resolution, const Weather& w, V light, double seconds) {
    const double dt = std::abs(seconds - previous);
    previous = seconds;
    auto& last = image[current];
    const double coverChange = std::abs(last.field.cover - w.cover);
    V movement = last.shift(w) - V{0., 1., 0.};
    double error = length(movement) * (w.height + 325.);
    // Sudden travel or a restored save should never inherit a skyline
    // from a previous location, even when the clock has not advanced.
    if (side != resolution || error > 490. || coverChange > .182 || std::abs(seconds - last.seconds) > 54. ||
        last.sun.Dot(light) < .989) {
        side = resolution;
        writing = 0;
        transition = 0.;
        image[0] = image[1] = {w, light, seconds};
        current = 0;
        return {0, 0, side};
    }
    if (transition > 0.) {
        transition += std::clamp(dt * 3.5, 1. / 56., .24);
        if (transition >= 1.) {
            current = 1 - current;
            transition = 0.;
        }
        return {};
    }
    auto& next = image[1 - current];
    if (!writing) {
        if (error < 27. && coverChange < .011 && last.sun.Dot(light) > .999995 &&
            std::abs(seconds - last.seconds) < 8.)
            return {};
        next = {w, light, seconds};
    }
    int rows = std::min(side - writing, side / 24);
    Strip strip{1 - current, writing, rows};
    writing += rows;
    if (writing == side) {
        writing = 0;
        transition = .001;
    }
    return strip;
}
} // namespace tide
