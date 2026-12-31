#pragma once
#include "Echo.h"
namespace tide {
// Past-directed viewing angle in the local non-rotating frame. The
// direction in the sky plane is specified by its projection on east.
// Gralla & Lupsasca, arXiv:1910.12881 eqs. 6-9, 1910.12873 section II.
struct CriticalCurve {
    double angle, sphere, lambda, carter;
    CriticalCurve(const EchoObserver& f, double along) {
        const double r = f.radius, a = f.a, a2 = a * a, mu = f.normal.y;
        const double sigma = r * r + a2 * mu * mu, delta = r * r - 2. * r + a2;
        const double span = r * f.eastScale;
        const double m = sigma + (span * span - sigma) * along * along;
        const double h = span * sqrt(std::max(0., 1. - mu * mu)) * along;
        if (std::abs(a) < 1.e-8) {
            sphere = 3.;
            lambda = -h * sqrt(27. / m);
            carter = 27. - lambda * lambda;
        } else {
            // The radial quartic has a double root at the bound photon
            // orbit. Solve for that radius, not an unstable grazing ray.
            // Newton on t=r-1 with an analytic derivative. For the game's
            // spin range this converges to full precision in <6 iterations.
            double b = 1. - a2, v = h / sqrt(m);
            double t = 2. - .48 * a2 + 1.21 * a * v;
            const double horizon = sqrt(b);
            for (int i = 0; i < 8; ++i) {
                double inv = 1. / t, k = b * inv * inv;
                double l = 3. - a2 - t * t + 2. * t * k;
                double speed =
                    sqrt(std::max(1.e-18, 4. * (t + 1.) * (t + 1.) * (1. - k) + 2. * l - a2 * (1. - mu * mu)));
                double derivative = (1. + k * inv) * (-2. * t + 2. * a * v * (t + 2.) / speed);
                double step = (l + a * v * speed) / derivative;
                t = std::clamp(t - step, horizon, 3.);
                if (std::abs(step) < 5.e-13)
                    break;
            }
            sphere = 1. + t;
            double d = sphere * sphere - 2. * sphere + a2;
            lambda = (sphere * sphere + a2 - 2. * sphere * d / (sphere - 1.)) / a;
            carter = 4. * sphere * sphere * d / ((sphere - 1.) * (sphere - 1.)) - (lambda - a) * (lambda - a);
        }
        double q = sqrt(std::max(0., (carter + lambda * lambda + a2 * mu * mu) / m));
        // R=(r-s)²(r²+2sr-a² Q/s²). This form keeps the correct
        // sign at 90° inside the counter-rotating photon orbit.
        double radial =
            (r - sphere) *
            sqrt(std::max(0., (r * r + 2. * sphere * r - a2 * carter / (sphere * sphere)) / (sigma * delta)));
        angle = atan2(q, radial);
    }
};
struct ShadowExtent {
    double radius;
    V axis;
    explicit ShadowExtent(const EchoObserver& f) {
        const double east = CriticalCurve(f, 1.).angle, west = CriticalCurve(f, -1.).angle;
        double offset = .5 * (east - west);
        radius = .5 * (east + west);
        // A pointing cone fits the two horizontal tangencies. Radiance and
        // capture use the complete curve, not this approximate circle.
        axis = -f.normal * cos(offset) + f.east * sin(offset);
    }
};
} // namespace tide
