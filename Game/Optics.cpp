#include "ArtInput.h"
#include "Optics.h"
#include <fstream>
#include <stdexcept>
namespace tide {
// In the plane of each null geodesic, u = M/r obeys u'' + u = 3 u².
// RK4 over azimuth. Stop at the horizon (u=1/2) or infinity (u=0).
std::vector<float> opticalTable() {
    constexpr double h = 2 * pi / (angles - 1);
    std::vector<float> table((angles + 1) * columns);
    auto accel = [](double u) { return 3 * u * u - u; };
    for (int i = 0; i < columns; ++i) {
        double alpha = pi * (i + .5) / columns;
        double u = 1. / orbitM;
        double v = u * sqrt(1. - 2 * u) / tan(alpha);
        double escape = -1.;
        for (int j = 0; j < angles; ++j) {
            table[j * columns + i] = float(u);
            double k1 = accel(u), a = v + .5 * h * k1, k2 = accel(u + .5 * h * v);
            double b = v + .5 * h * k2, k3 = accel(u + .5 * h * a), c = v + h * k3, k4 = accel(u + h * b);
            double next = u + h / 6 * (v + 2 * (a + b) + c);
            v += h / 6 * (k1 + 2 * (k2 + k3) + k4);
            if (next <= 0) {
                escape = h * (j + u / (u - next));
                break;
            }
            if (next >= .5) {
                for (int k = j + 1; k < angles; ++k)
                    table[k * columns + i] = .5f;
                break;
            }
            u = next;
        }
        table[angles * columns + i] = float(escape);
    }
    return table;
}
std::vector<float> rayAtlas() {
    std::vector<float> table(lensWidth * lensHeight);
    constexpr int subs = 4, total = lensSegments * subs;
    constexpr double critical = 5.196152422706632;
    for (int x = 0; x < lensWidth; ++x) {
        bool escape = x < lensHalf;
        double s = ((escape ? x : lensWidth - 1 - x) + .5) / lensHalf;
        // Quadratic spacing at both normal incidence and the critical ray.
        double q = s * s / (s * s + (1. - s) * (1. - s));
        double impact = escape ? critical / q : critical * q;
        double inv = 1. / (impact * impact);
        double peak = 1. / 3.;
        if (escape) {
            // First root of 1/b²-u²(1-2u)=0 outside the photon sphere.
            double low = 0., high = peak;
            for (int k = 0; k < 52; ++k) {
                double u = (low + high) * .5;
                (u * u * (1. - 2. * u) < inv ? low : high) = u;
            }
            peak = (low + high) * .5;
        }
        table[x] = float(peak);
        // u=peak*(1-(1-t)^2) removes the square-root singularity at the
        // turning point. On the captured branch we need only r >= 3 M,
        // since neither the observer nor the emitting disk is inside it.
        auto radius = [&](double t) { return peak * t * (2. - t); };
        auto rate = [&](double t) {
            double u = radius(t);
            if (escape)
                return 2. * sqrt(peak / (peak + u - 2. * (peak * peak + peak * u + u * u)));
            return 2. * peak * (1. - t) / sqrt(inv - u * u * (1. - 2. * u));
        };
        std::array<double, total + 1> phase{};
        constexpr double h = 1. / total;
        for (int j = 1; j <= total; ++j) {
            double m = h * (j - .5), k = h * .288675134594812882;
            phase[j] = phase[j - 1] + .5 * h * (rate(m - k) + rate(m + k));
        }
        int k = 1;
        for (int j = 0; j <= lensSegments; ++j) {
            // Row 257 stores Phi_max. The inverse uses the same fraction
            // of Phi_max on every ray, even when its physical length is tiny.
            table[(1 + j) * lensWidth + x] = float(phase[j * subs]);
            double phi = phase[total] * j / lensSegments;
            while (k < total && phase[k] < phi)
                ++k;
            double t = (k - 1 + (phi - phase[k - 1]) / (phase[k] - phase[k - 1])) * h;
            table[(2 + lensSegments + j) * lensWidth + x] = float(radius(t));
        }
    }
    return table;
}
// The Gaia background can be shared by all three paths at this resolution.
// The orbital views keep their own nearby star colours and parallax.
Sidereal loadSidereal(const std::filesystem::path& folder) {
    ArtInput src(folder / "milky.bin");
    Sidereal field(skyWidth * skyHeight * 9 / 8);
    if (!src.read(reinterpret_cast<char*>(field.data()), field.size()) ||
        src.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Invalid Milky Way data");
    return field;
}
static void diffuse(const Sidereal& field, int w, int h, uint8_t* pixels, bool luminance, int y0, int lines) {
    constexpr int stride = skyWidth / 4;
    auto chroma = reinterpret_cast<const int8_t*>(field.data() + skyWidth * skyHeight);
    auto clip = [](int n) { return uint8_t(std::clamp(n, 0, 255)); };
    // Full-resolution views share one pair of offsets for each group of
    // four samples. Other sizes only need one horizontal lookup per column.
    std::vector<int> column;
    if (w != skyWidth) {
        column.resize(w);
        for (int i = 0; i < w; ++i)
            column[i] = (2 * i + 1) * skyWidth / (2 * w);
    }
    for (int y = y0; y < y0 + lines; ++y) {
        int v = (y * 2 + 1) * skyHeight / (2 * h);
        const uint8_t* line = field.data() + v * skyWidth;
        const int8_t* uv = chroma + (v / 4) * stride * 2;
        auto sample = [&](int l, int r, int g, int b) {
            *pixels++ = clip(l + r);
            *pixels++ = clip(l - g);
            *pixels++ = clip(l + b);
            if (luminance)
                *pixels++ = uint8_t(l);
        };
        if (column.empty()) {
            for (int i = 0; i < stride; ++i) {
                int r = uv[i * 2], b = uv[i * 2 + 1], g = (r + b) / 2;
                for (int k = 0; k < 4; ++k)
                    sample(line[i * 4 + k], r, g, b);
            }
        } else {
            for (int u : column) {
                int r = uv[(u / 4) * 2], b = uv[(u / 4) * 2 + 1];
                sample(line[u], r, (r + b) / 2, b);
            }
        }
    }
}
// A sparse bright-source layer for optical zoom in the Solar System. Keep
// subpixel direction, magnitude and B-V in the most luminous entry per
// cell. Close doubles remain in the filtered chart used for the wings.
Sidereal sharpSources(const Catalog& catalog) {
    Sidereal grid(cellCount * (cellCount / 2) * 4);
    for (auto& s : catalog.stars) {
        V p(s.x, s.z, s.y);
        double d = length(p);
        if (d < .001)
            continue;
        double mag = s.absmag + 5. * log10(d) - 5.;
        if (mag > 8.5)
            continue;
        double u = (atan2(p.z, p.x) / (2. * pi) + .5) * cellCount;
        double v = (asin(p.y / d) / (2. * pi) + .25) * cellCount;
        int ix = int(u) % cellCount, iy = std::min(cellCount / 2 - 1, int(v));
        auto* cell = grid.data() + (iy * cellCount + ix) * 4;
        int intensity = 1 + int(std::round(saturate((8.5 - mag) / 10.5) * 254.));
        if (intensity <= cell[2])
            continue;
        cell[0] = uint8_t(std::round((u - floor(u)) * 255.));
        cell[1] = uint8_t(std::round((v - iy) * 255.));
        cell[2] = uint8_t(intensity);
        cell[3] = uint8_t(std::round(saturate((s.ci + .4) / 2.8) * 255.));
    }
    return grid;
}
// Reproject the same catalogue
// once per observer, including the change in apparent magnitude with distance.
SkyBands::SkyBands(const Catalog& catalog, int side)
    : w(side == 2 ? 2048 : skyWidth), channels(side == 0 ? 4 : 3) {
    static_assert(skyHeight % rows == 0 && 1024 % rows == 0);
    if (side < 0 || side > 2)
        throw std::runtime_error("Invalid observer");
    int h = height();
    for (const Star& s : catalog.stars) {
        V p = V(s.x, s.z, s.y) - V(origin[side].x, origin[side].z, origin[side].y);
        double d = length(p);
        if (d < .001)
            continue;
        double mag = s.absmag + 5 * log10(d) - 5;
        if (mag > 8.5)
            continue;
        double u = (atan2(p.z, p.x) / pi * .5 + .5) * w - .5;
        double v = (asin(p.y / d) / pi + .5) * h - .5;
        double lum = std::min(3.52, .066 * pow(1.73, 8. - mag));
        V col = mix(V(.61, .77, 1), V(1, .978, .932), saturate((s.ci + .25) / .89));
        col = mix(col, V(1, .54, .268), saturate((s.ci - .64) / 1.52));
        const bool halo = mag < 3;
        const int extent = halo ? 7 : 2;
        // Alpha Centauri A+B are exceptionally bright in the Proxima sky.
        // Keep the finite core, with the excess flux in broad PSF wings.
        const double bright = side == 2 ? std::clamp(-mag - 2., 0., 5.) : 0.;
        const double variance = .345 + .149 * lum + .102 * bright;
        // The Gaussian core and the halo are both separable. The catalogue
        // is composited in its original order, with the same byte precision.
        double core[15], wing[15];
        int first = int(u) - extent;
        for (int i = 0; i <= 2 * extent; ++i) {
            double x = u - (first + i);
            core[i] = exp(-x * x / variance);
            if (halo)
                wing[i] = exp(-x * x * .122);
        }
        for (int j = std::max(0, int(v) - extent); j <= std::min(h - 1, int(v) + extent); ++j) {
            double y = v - j;
            double row = exp(-y * y / variance);
            // Each channel is <= 1. A fractional increment below 1/255
            // cannot be represented by this additive 8-bit atlas.
            if (!halo && row * lum < 1. / 255.)
                continue;
            double glow = halo ? (.061 + .044 * bright) * exp(-y * y * .122) : 0.;
            for (int i = 0; i <= 2 * extent; ++i) {
                double value = lum * (row * core[i] + (halo ? glow * wing[i] : 0.));
                if (value < 1. / 255.)
                    continue;
                int k = channels * ((j % rows) * w + (first + i + w) % w);
                Spot dot{uint32_t(k), {}};
                for (int m = 0; m < 3; m++)
                    dot.rgb[m] = uint8_t(std::min(255., value * col[m] * 255));
                dots[j / rows].push_back(dot);
            }
        }
    }
}
void SkyBands::compose(const Sidereal& field, int band, Sidereal& pixels) const {
    if (band < 0 || band >= count() || field.size() != skyWidth * skyHeight * 9 / 8)
        throw std::runtime_error("Invalid star strip");
    pixels.resize(stride() * rows);
    diffuse(field, w, height(), pixels.data(), channels == 4, band * rows, rows);
    // Positive, saturating byte addition is independent of the strip
    // boundary. All parts of a halo keep the original angular centre.
    for (auto& dot : dots[band]) {
        auto p = pixels.data() + dot.offset;
        for (int c = 0; c < 3; ++c)
            p[c] = uint8_t(std::min(255, int(p[c]) + dot.rgb[c]));
    }
}
size_t SkyBands::storage() const {
    size_t sum = sizeof(*this);
    for (auto& group : dots)
        sum += sizeof(Spot) * group.capacity();
    return sum;
}
// Fraction of a uniformly lit source left after a circular occultation.
// Disc overlap in the tangent plane, including total and annular eclipses.
double unobscured(double gap, double light, double screen) {
    if (gap >= light + screen)
        return 1.;
    if (gap <= std::abs(screen - light))
        return screen >= light ? 0. : 1. - screen * screen / (light * light);
    auto sector = [](double r, double other, double d) {
        double u = std::clamp((r * r + d * d - other * other) / (2. * r * d), -1., 1.);
        return r * r * (acos(u) - u * sqrt(std::max(0., 1. - u * u)));
    };
    return saturate(1. - (sector(light, screen, gap) + sector(screen, light, gap)) / (pi * light * light));
}
namespace {
// Meter reflected daylight on the detector, not on the observer's side of the
// terminator. An observer in shadow can still see a bright crescent.
// All radii and directions are in the stationary local frame. Only objects
// which can be resolved need this pass. It never reads pixels from the GPU.
double discLight(V centre, double radius, V sun, V x, V y, V z, double sx, double sy, V beta) {
    double r = length(centre);
    if (r < 1.e-5)
        return 0.;
    V dir = centre / r;
    double sine = std::min(1., radius / r);
    double cosine = sqrt(std::max(0., 1. - sine * sine));
    const auto cone = observedCone(dir, cosine, beta);
    double b = sqrt(std::max(0., 1. - cone.cosine * cone.cosine));
    if (b < .0005 * std::min(sx, sy))
        return 0.;
    double forward = z.Dot(cone.axis);
    double tilt = std::max((std::abs(x.Dot(cone.axis)) - sx * forward) / sqrt(1. + sx * sx),
                           (std::abs(y.Dot(cone.axis)) - sy * forward) / sqrt(1. + sy * sy));
    if (cone.cosine > 0. && (forward < -b || tilt > b))
        return 0.;
    // Tiny distant planets use the integral of a Lambert phase function.
    // Blending across the crossover avoids a flickering sparse grid at range.
    double extent = b / std::max(.001, std::min(sx, sy)), analytic = 0.;
    if (cone.cosine > 0. && extent < .24) {
        double phase = acos(std::clamp(-dir.Dot(sun), -1., 1.));
        double lit = std::max(0., (sin(phase) + (pi - phase) * cos(phase)) / pi);
        double edge = smooth(saturate(.5 - .5 * tilt / b));
        double area = pi * b * b / (4. * sx * sy * std::max(.13, forward * forward * forward));
        analytic = saturate(area) * edge * lit * .67;
        if (extent <= .11)
            return analytic;
    }
    constexpr int columns = 17, rows = 11;
    double total = 0., b2 = beta.Dot(beta);
    double gamma = 1. / sqrt(std::max(.00001, 1. - b2));
    // The contact point normal comes from the near ray-sphere root. A soft
    // angular edge spans a single metering cell, independent of screen size.
    double feather = std::min(sx / columns, sy / rows) * b;
    for (int j = 0; j < rows; j++) {
        V row = z + y * (sy * ((2. * j + 1.) / rows - 1.));
        for (int i = 0; i < columns; i++) {
            V ray = unit(row + x * (sx * ((2. * i + 1.) / columns - 1.)));
            if (b2 > 1.e-10)
                ray = unit(ray + beta * ((gamma - 1.) * ray.Dot(beta) / b2 - gamma));
            double mu = dir.Dot(ray);
            if (mu <= cosine - feather)
                continue;
            double limb = sqrt(std::max(0., mu * mu - cosine * cosine));
            V normal = unit(ray * (mu - limb) - dir);
            double weight = smooth(saturate(.5 + .5 * (mu - cosine) / std::max(feather, 1.e-8)));
            total += weight * std::max(0., normal.Dot(sun));
        }
    }
    return analytic + (total / (rows * columns) - analytic) * smooth(saturate((extent - .11) / .13));
}
} // namespace
double SkyAdaptation::update(double time, double light) {
    double target = 1. / (1. + 850. * light);
    double dt = time - last;
    last = time;
    // Snapshot / camera cuts start metered. During flight a shutter closes
    // quickly, while the simulated observer takes longer to regain sensitivity.
    if (dt <= 0. || dt >= 3.)
        gain = target;
    else
        gain += (target - gain) * (-expm1(-dt / (target < gain ? .058 : 1.26)));
    return gain;
}
Sunlight meterSun(const Game& g, const EarthFrame& earth, V localEyeKm, V x, V y, V z, double sx, double sy,
                  V beta) {
    // All occultation tests are in the rest frame, before frustum culling.
    // An off-screen foreground planet can still attenuate stray light.
    V home = positionOf(3, g.earth);
    V eye = g.deep() ? g.cruisePos : (g.nearMars() ? positionOf(4, g.earth) : home) + earth.global(localEyeKm);
    double range = length(eye);
    double solar = std::clamp(bodies[0].radiusKm / std::max(1., range), 1.e-9, 1.);
    V dir = -unit(eye);
    double reflected = 0.;
    double amount = 1.;
    const double alpha = asin(solar);
    for (int i = 0; i < systemSize(0); ++i) {
        int id = systemMember(0, i);
        if (!id)
            continue;
        V other = (id == 3 ? home : positionOf(id, g.earth)) - eye;
        double r = length(other);
        const double radius = bodies[id].radiusKm;
        if (radius > .00015 * r || beta.Dot(beta) > .04) {
            V centre = g.deep() ? other : earth.local(other);
            V source = unit(-(other + eye));
            V sun = g.deep() ? source : earth.local(source);
            double light = discLight(centre, radius, sun, x, y, z, sx, sy, beta);
            reflected += light * (id == moonId ? .4 : 1.) *
                         std::min(4., au * au / std::max(1., (other + eye).Dot(other + eye)));
        }
        if (r > range || r < 1.e-6 || amount <= 0.)
            continue;
        double b = std::min(1., bodies[id].radiusKm / r);
        double co = dir.Dot(other) / r;
        if (co < sqrt(std::max(0., (1. - b * b) * (1. - solar * solar))) - b * solar)
            continue;
        amount *= unobscured(acos(std::clamp(co, -1., 1.)), alpha, asin(b));
    }
    V axis = g.deep() ? dir : earth.local(dir);
    const auto frame = observedCone(axis, cos(alpha), beta);
    // Meter the actual rectangular visor. Roll and relativistic aberration
    // change which portion of the Sun falls in the view. Soft shoulders
    // avoid an abrupt jump at the boundary of the window.
    double fwd = z.Dot(frame.axis);
    double edge = std::max((std::abs(x.Dot(frame.axis)) - sx * fwd) / sqrt(1. + sx * sx),
                           (std::abs(y.Dot(frame.axis)) - sy * fwd) / sqrt(1. + sy * sy));
    double disk = sqrt(std::max(0., 1. - frame.cosine * frame.cosine));
    double fill = smooth(saturate((.335 + disk - edge) / .445));
    double strength = std::clamp(pow(std::max(1.e-8, disk) / .00465, .47), .014, 1.);
    return {axis, solar, amount, fill * strength * sqrt(amount), reflected};
}
std::vector<uint8_t> waves(int w) {
    Random rng{96543u};
    std::vector<double> grid(w * w), sum(w * w);
    std::vector<uint8_t> pixels(w * w * 4);
    for (double& n : grid)
        n = rng.next();
    auto idx = [w](int x, int y) { return (x & (w - 1)) + w * (y & (w - 1)); };
    auto lerp = [](double a, double b, double t) { return a + (b - a) * t; };
    for (int y = 0; y < w; ++y)
        for (int x = 0; x < w; ++x) {
            int k = idx(x, y);
            double weight = .49;
            for (int s = 32; s; s /= 2) {
                // The field and octave widths are powers of two.
                int a = x / s, b = y / s, mask = (w / s) - 1;
                auto at = [&](int i, int j) { return grid[(i & mask) + w * (j & mask)]; };
                double u = smooth((x & (s - 1)) / double(s)), v = smooth((y & (s - 1)) / double(s));
                sum[k] +=
                    weight * lerp(lerp(at(a, b), at(a + 1, b), u), lerp(at(a, b + 1), at(a + 1, b + 1), u), v);
                weight *= .52;
            }
            pixels[k * 4] = uint8_t(255 * grid[k]);
            pixels[k * 4 + 1] = uint8_t(255 * saturate(sum[k]));
        }
    for (int y = 0; y < w; ++y)
        for (int x = 0; x < w; ++x) {
            int k = idx(x, y) * 4;
            pixels[k + 2] = uint8_t(255 * saturate(.5 + 4.2 * (sum[idx(x - 1, y)] - sum[idx(x + 1, y)])));
            pixels[k + 3] = uint8_t(255 * saturate(.5 + 4.2 * (sum[idx(x, y - 1)] - sum[idx(x, y + 1)])));
        }
    return pixels;
}
} // namespace tide
