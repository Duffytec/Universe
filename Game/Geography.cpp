#include "Geography.h"
#include "Districts.h"
#include "World.h"
#include <fstream>
#include <mutex>
#include <stdexcept>

namespace tide {
namespace {
constexpr int width = 4320, height = 2160;
std::vector<unsigned char> raster;
const V up = harbour.normal();
const V east(-sin(harbour.lon), 0., cos(harbour.lon));
const V north(-cos(harbour.lon) * sin(harbour.lat), cos(harbour.lat), -sin(harbour.lon) * sin(harbour.lat));
const V axisX = east * cos(gridAngle) + north * sin(gridAngle);
const V axisZ = east * sin(gridAngle) - north * cos(gridAngle);
double heightAt(int x, int y) {
    x = (x + width) % width;
    int v = int(raster[std::clamp(y, 0, height - 1) * width + x]) - 128;
    return .75 * v * std::abs(v);
}
Region blend(Region a, Region b, double t) {
    double r = 1. - t;
    return {r * a.mean + t * b.mean, r * a.roughness + t * b.roughness, r * a.snow + t * b.snow,
            r * a.dryness + t * b.dryness};
}
// Geographic trigonometry and climate estimates are amortized over
// thousands of metre-scale terrain vertices in a thread-local lattice.
Region cell(int i, int j) {
    struct Cell {
        int x = 0, z = 0;
        bool full = false;
        Region region{};
    };
    thread_local std::array<Cell, 256> cache;
    auto& c = cache[(i & 15) + 16 * (j & 15)];
    if (!c.full || c.x != i || c.z != j) {
        Geo p = geography({i * 2048., 0., j * 2048.});
        constexpr double step = pi / (180. * 12.);
        double h = relief(p);
        double slope = std::abs(relief({p.lon + step, p.lat}) - relief({p.lon - step, p.lat})) +
                       std::abs(relief({p.lon, p.lat + step}) - relief({p.lon, p.lat - step}));
        double lat = std::abs(p.lat) * 180. / pi;
        // A climatic proxy for biomes, not a historical weather record.
        double snow = 5100. * (1. - smooth((lat - 21.) / 54.)) - 26.;
        double dry = smooth((lat - 9.) / 14.) * smooth((42. - lat) / 12.) * smooth(h / 270.) *
                     smooth((750. - slope) / 670.);
        c = {i, j, true, {h, smooth(slope / 950.), snow, dry}};
    }
    return c.region;
}
} // namespace

Geo geography(V local) {
    local -= initial;
    double d = std::hypot(local.x, local.z);
    if (d < .0001)
        return harbour;
    double a = d / sphereM;
    V v = up * cos(a) + (axisX * local.x + axisZ * local.z) * (sin(a) / d);
    return {atan2(v.z, v.x), asin(std::clamp(v.y, -1., 1.))};
}
V groundPoint(Geo place) {
    V normal = place.normal(), p(normal.Dot(axisX), 0., normal.Dot(axisZ));
    double s = length(p), c = normal.Dot(up);
    if (s < 1.e-12)
        return c >= 0. ? initial : initial + V(pi * sphereM, 0., 0.);
    return initial + p * (sphereM * atan2(s, c) / s);
}
V valleyOrigin() {
    // Align the lift to an even-metre lattice node in the global grid.
    static const V origin = [] {
        V v = groundPoint(valleyGeo);
        return V(2. * round(v.x * .5), 0., 2. * round(v.z * .5));
    }();
    return origin;
}
double valleyDatum() {
    return relief(valleyGeo) - 2.;
}
double gridNorth(V local) {
    if (flat(local, initial) < 100.)
        return gridAngle;
    Geo p = geography(local);
    double arc = std::min(pi * .5 - 1.e-7, std::abs(p.lat));
    double lat = p.lat < 0. ? -arc : arc;
    V n = groundPoint({p.lon, lat + 1.e-7}) - groundPoint({p.lon, lat - 1.e-7});
    return azimuth(n);
}
double flightDistance(Geo a, Geo b) {
    V p = a.normal(), q = b.normal();
    return sphereM * atan2(length(p.Cross(q)), p.Dot(q));
}
void loadRelief(const std::filesystem::path& directory) {
    static std::once_flag once;
    std::call_once(once, [&] {
        std::ifstream in(directory / "relief.bin", std::ios::binary);
        char head[8];
        std::vector<unsigned char> data(width * height);
        if (!in.read(head, 8) || std::string(head, 8) != "FTREL005" ||
            !in.read(reinterpret_cast<char*>(data.data()), data.size()) ||
            in.peek() != std::char_traits<char>::eof())
            throw std::runtime_error("Bad Earth relief grid");
        loadPlaces(directory);
        raster = std::move(data);
    });
}
const unsigned char* elevationData(int& w, int& h) {
    w = width;
    h = height;
    return raster.data();
}
double relief(Geo p) {
    if (raster.empty())
        return 0.;
    double x = (wrap(p.lon) / (2 * pi) + .5) * width - .5;
    double y = (.5 - std::clamp(p.lat, -pi * .5, pi * .5) / pi) * height - .5;
    int i = int(floor(x)), j = int(floor(y));
    double u = x - i, v = y - j;
    return (1. - v) * ((1. - u) * heightAt(i, j) + u * heightAt(i + 1, j)) +
           v * ((1. - u) * heightAt(i, j + 1) + u * heightAt(i + 1, j + 1));
}
double frontier(double x, double z) {
    return smooth((std::max(std::abs(x), std::abs(z)) - 5200.) / 19500.);
}
Region regionAt(double x, double z) {
    double t = frontier(x, z);
    Region coast{12., .38, 142., 0.};
    if (t <= 0. || raster.empty())
        return coast;
    x /= 2048.;
    z /= 2048.;
    int i = int(floor(x)), j = int(floor(z));
    auto a = blend(cell(i, j), cell(i + 1, j), x - i);
    auto b = blend(cell(i, j + 1), cell(i + 1, j + 1), x - i);
    return blend(coast, blend(a, b, z - j), t);
}
} // namespace tide
