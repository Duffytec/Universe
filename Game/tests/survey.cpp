#include "Survey.h"
#include <iostream>

using namespace tide;
int main() {
    int hits = 0;
    double latest = 0.;
    for (int j = -512; j <= 512; ++j) {
        double lat = j * pi / 1024.;
        for (int i = -1024; i <= 1024; ++i) {
            double lon = i * pi / 1024.;
            double t = Mapper::firstImage({lon, lat});
            if (t < 0. || t > 1.)
                return 1;
            double reference = 2.;
            // Exhaustive ordered intersections on the ascending and
            // descending legs, independent of the shader's inverse.
            for (int pass = 0; pass < 10 && reference > 1.; ++pass) {
                for (double shift : {.25 + lat / (2 * pi), .75 - lat / (2 * pi)}) {
                    double at = (pass + shift) / 10.;
                    double target = .5 * pi + (shift > .5 ? pi : 0.) - at * 2. * pi;
                    if (std::abs(wrap(lon - target)) <= Mapper::arc(lat)) {
                        reference = at;
                        break;
                    }
                }
            }
            if (std::abs(reference - t) > 1.e-6) {
                if (std::abs(std::abs(wrap(lon - atan2(Mapper::track(t).z, Mapper::track(t).x))) -
                             Mapper::arc(lat)) > 1.e-8)
                    return 2;
            }
            latest = std::max(t, latest);
            hits++;
        }
    }
    for (int i = 0; i < 6000; i++) {
        auto a = Mapper::track(double(i) / 6000.), b = Mapper::track(double(i + 1) / 6000.);
        if (std::abs(length(a) - 1.) > 1.e-9 || length(a - b) > .01056)
            return 3;
        if (Mapper::firstImage({atan2(a.z, a.x), asin(a.y)}) > double(i) / 6000. + 1.e-7)
            return 4;
    }
    std::cout << hits << " sampled time-of-first-coverage checks. Last scheduled image at " << latest
              << " of mission. Polar paths are continuous.\n";
}
