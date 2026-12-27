#include "Optics.h"
#include <iostream>
using namespace tide;
#define CHECK(exp)                                                                                             \
    do {                                                                                                       \
        if (!(exp)) {                                                                                          \
            std::cerr << __LINE__ << " failed: " << #exp << "\n";                                              \
            return 1;                                                                                          \
        }                                                                                                      \
    } while (0)
int main(int argc, char** argv) {
    CHECK(argc == 2);
    Catalog cat;
    cat.read(argv[1]);
    CHECK(cat.spectrum.size() == cat.stars.size());
    CHECK(std::string(cat.spectralClass(0)) == "G2V" && fabs(cat.colorTemperature(0) - 5770.) < 100.);
    CHECK(std::string(cat.spectralClass(cat.lookup("Vega"))) == "A0Vvar");
    CHECK(std::string(cat.spectralClass(cat.lookup("70666"))) == "M5Ve");
    int unknown = 0;
    for (size_t i = 0; i < cat.stars.size(); ++i) {
        if (!cat.hasColor(i)) {
            CHECK(cat.colorTemperature(i) == 0.);
            ++unknown;
        }
    }
    CHECK(unknown == 859);
    std::cout << cat.stars.size() << " HYG spectra, " << unknown << " unset colour values preserved\n";
    const auto map = loadSidereal(argv[1]);
    auto mean = [&](double ra, double dec, int radius) {
        int x = int(fmod(ra / 360. + .5, 1.) * skyWidth);
        int y = int((dec / 180. + .5) * skyHeight);
        double sum = 0.;
        for (int j = y - radius; j <= y + radius; j++)
            for (int i = x - radius; i <= x + radius; i++)
                sum += map[j * skyWidth + (i + skyWidth) % skyWidth];
        return sum / ((radius * 2 + 1) * (radius * 2 + 1));
    };
    double sag = mean(266.417, -29.008, 27), pole = mean(192.859, 27.128, 27);
    CHECK(sag > 28. && sag > 15. * pole);
    CHECK(mean(10.6848, 41.269, 1) > 100.);
    CHECK(mean(81., -69., 27) > 15.);
    auto stars = sharpSources(cat);
    int distinct = 0;
    for (size_t i = 2; i < stars.size(); i += 4)
        distinct += stars[i] != 0;
    CHECK(distinct >= 35000);
    auto close = celestial(cat, 0, skyWidth, skyHeight, map);
    CHECK(close.size() == size_t(skyWidth * skyHeight * 4));
    for (size_t i = 0; i < map.size() / 9 * 8; i++)
        CHECK(close[4 * i + 3] == map[i]);
    auto remote = celestial(cat, 1, skyWidth, skyHeight, map);
    CHECK(remote.size() == size_t(skyWidth * skyHeight * 3));
    int changed = 0;
    for (size_t i = 0; i < remote.size() / 3; i++)
        changed += std::abs(int(close[4 * i]) - int(remote[3 * i])) > 12;
    CHECK(changed > 10000);
    CHECK(unobscured(0., 1., 1.) == 0.);
    CHECK(unobscured(0., 1., .5) == .75);
    CHECK(unobscured(2., 1., 1.) == 1.);
    CHECK(std::abs(unobscured(1., 1., 1.) - (1. / 3. + sqrt(3.) / (2. * pi))) < 1.e-10);
    Game g;
    g.mode = Mode::Ship;
    g.phase = Phase::Cruise;
    g.cruisePos = {0., 0., au};
    auto meter = [&](V view, V beta = V{}) {
        auto x = unit(view.Cross(V(0, 1, 0)));
        return meterSun(g, earthFrame(0.), V{}, x, x.Cross(view), view, 1.245, .7, beta);
    };
    V z{0, 0, -1};
    CHECK(meter(z).glare > .95 && meter(z).visible > .99);
    CHECK(meter(-z).glare == 0.);
    CHECK(meter(z).angular < .0047 && meter(z).angular > .0046);
    V earth = positionOf(3, 0.);
    g.cruisePos = earth + unit(earth) * 26000.;
    auto occulted = meter(-unit(earth));
    CHECK(occulted.visible < .0001 && occulted.glare < .0001);
    g.cruisePos = {0., 0., au};
    CHECK(meter(z, {.95, 0., 0.}).glare < .25);
    g.flight.valid = true;
    Random rng{531123u};
    int checked = 0;
    for (int k = 0; k < 160; ++k) {
        g.phase = k % 2 == 0 ? Phase::Cruise : Phase::Space;
        g.flight.epoch = k * 701.;
        g.velocity = g.deep() ? lightSpeed * rng.next() * .95 : 7.67;
        g.cruiseVector = forward(rng.next() * 6., rng.next() * 2. - 1.) * g.velocity;
        g.flight.velocity = unit(g.cruiseVector) * 7.67;
        g.flight.attitude = Quaternion::view(rng.next() * 6., rng.next() * 2. - 1.);
        auto q = g.flight.attitude;
        g.nextField(1);
        auto [yaw, pitch] = g.sightAngles();
        V v = q.turn(forward(yaw, pitch));
        CHECK(length(g.catalogueAxis(v) - g.sightTarget) < 1.e-8);
        CHECK(length(g.flight.attitude.v - q.v) < 1.e-10);
        ++checked;
    }
    g.magnify(200.);
    CHECK(g.magnification == 6.);
    auto f = g.sightAngles();
    g.look(.06, 0.);
    CHECK(g.sightLabel.empty() && std::abs(wrap(g.gazeYaw - f.first) - .01) < 1.e-9);
    g.observe(false);
    CHECK(g.magnification == 1. && !g.freeLook);
    std::cout << "Gaia Sgr / pole " << sag << " / " << pole << " M31 " << mean(10.6848, 41.269, 1)
              << " HYG optical cells " << distinct << ", changed pixels " << changed << ", locked axes "
              << checked << ", eclipse and flare OK\n";
    return 0;
}
