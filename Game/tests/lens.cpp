#include "Optics.h"
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <iomanip>

using namespace tide;

namespace {
// Bilinear sampling and reconstruction matching travellingLens in the GPU.
struct Ray {
    const std::vector<float>& field;
    int i;
    double mix, peak, stop, start;
    bool incoming, turn;
    explicit Ray(const std::vector<float>& data, double r, double alpha) : field(data) {
        constexpr double critical = 5.196152422706632;
        double b = r * sin(alpha) / sqrt(1. - 2. / r);
        incoming = alpha < pi * .5;
        turn = b > critical;
        double q = turn ? critical / b : b / critical;
        double t = sqrt(q) / (sqrt(q) + sqrt(1. - q));
        t = std::clamp(t, .5 / lensHalf, 1. - .5 / lensHalf);
        double x = (turn ? t : 2. - t) * lensHalf - .5;
        i = std::clamp(int(floor(x)), 0, lensWidth - 2);
        mix = x - i;
        peak = sample(0.);
        stop = sample(1. + lensSegments);
        double s = 1. / r;
        double diff = peak + s - 2. * (peak * peak + s * peak + s * s);
        double root = turn ? fabs(cos(alpha)) * sqrt(peak * (1. - 2. * peak) / std::max(1.e-9, diff))
                           : sqrt(std::max(0., 1. - s / peak));
        start = sample(1. + lensSegments * (1. - std::min(1., root)));
    }
    double sample(double y) const {
        int j = std::clamp(int(floor(y)), 0, lensHeight - 2);
        auto row = [&](int k) {
            return field[k * lensWidth + i] * (1. - mix) + field[k * lensWidth + i + 1] * mix;
        };
        return row(j) * (1. - y + j) + row(j + 1) * (y - j);
    }
    double at(double phi) const {
        double p = start + (incoming ? phi : -phi);
        if (turn)
            p = std::min(p, 2. * stop - p);
        return p <= 0. ? 0. : p >= stop ? 1. / 3. : sample(2. + lensSegments + lensSegments * p / stop);
    }
    double angle() const { return !incoming ? start : turn ? 2. * stop - start : -1.; }
};

void verify(const std::vector<float>& field, double radius) {
    double angular = 0., radial = 0., sum = 0.;
    int nr = 0, na = 0;
    double shadow = asin(3. * sqrt(3.) * sqrt(1. - 2. / radius) / radius);
    for (int i = 0; i < 1024; i++) {
        double alpha = pi * (i + .5) / 1024.;
        Ray ray(field, radius, alpha);
        // Separate integration from the camera, rather than the infinity
        // boundary used to tabulate the atlas. Ignore the infinitesimal
        // critical band where the source has infinitely many windings.
        if (fabs(alpha - shadow) < .002)
            continue;
        double u = 1. / radius, v = u * sqrt(1. - 2. * u) / tan(alpha);
        constexpr double h = .003;
        auto a = [](double u) { return 3. * u * u - u; };
        for (int k = 0; k < 4200; k++) {
            if (k % 71 == 0 && u <= .19 && u > .075) {
                radial = std::max(radial, fabs(ray.at(h * k) - u));
                ++nr;
            }
            double a1 = a(u), v2 = v + h * a1 * .5;
            double a2 = a(u + h * v * .5), v3 = v + h * a2 * .5;
            double a3 = a(u + h * v2 * .5), v4 = v + h * a3;
            double a4 = a(u + h * v3);
            double next = u + h * (v + 2. * v2 + 2. * v3 + v4) / 6.;
            v += h * (a1 + 2. * a2 + 2. * a3 + a4) / 6.;
            if (next <= 0.) {
                auto error = fabs(ray.angle() - h * (k + u / (u - next)));
                angular = std::max(angular, error);
                sum += error * error;
                ++na;
                break;
            }
            if (next >= .5) {
                if (ray.angle() > 0.)
                    throw std::runtime_error("horizon");
                break;
            }
            u = next;
        }
    }
    std::cout << radius << " M  theta max " << angular << "  RMS " << sqrt(sum / na) << "  disk u max "
              << radial << " samples " << na << " + " << nr << "\n";
    if (na < 100 || nr < 100 || angular > .00065 || radial > .0001 || !std::isfinite(sum))
        throw std::runtime_error("lens atlas");
}
} // namespace
int main() {
    std::cout << std::unitbuf;
    auto start = std::chrono::steady_clock::now();
    auto data = rayAtlas();
    std::cout << "Lens atlas " << data.size() * 4 << " bytes, "
              << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count()
              << " ms\n";
    for (auto x : data)
        if (!std::isfinite(x) || x < 0.)
            throw std::runtime_error("bad atlas value");
    for (double radius : rings)
        verify(data, radius);
}
