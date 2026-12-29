#include "Optics.h"
#include <iostream>
#include <stdexcept>
using namespace tide;
#define CHECK(exp)                                                                                             \
    do {                                                                                                       \
        if (!(exp)) {                                                                                          \
            std::cerr << __LINE__ << " failed: " << #exp << "\n";                                              \
            return 1;                                                                                          \
        }                                                                                                      \
    } while (0)
// Only this reference test assembles a whole sky on the CPU.
static Sidereal assemble(const Catalog& cat, int side, const Sidereal& map) {
    SkyBands layers(cat, side);
    Sidereal out, strip;
    out.reserve(layers.stride() * layers.height());
    for (int i = 0; i < layers.count(); ++i) {
        layers.compose(map, i, strip);
        out.insert(out.end(), strip.begin(), strip.end());
    }
    size_t scratch = strip.capacity() + layers.storage();
    if (scratch > 5 * 1024 * 1024 || strip.size() != size_t(layers.stride() * SkyBands::rows))
        throw std::runtime_error("Excessive sky staging");
    std::cout << "observer " << side << " rows " << SkyBands::rows << " scratch bytes " << scratch << "\n";
    return out;
}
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
    for (int side : {1, 2}) {
        double period = bodies[home(side)].periodDays * 86400.;
        auto ref = remoteFrame(side, 0.);
        auto loop = remoteFrame(side, period);
        auto half = remoteFrame(side, .5 * period);
        CHECK(length(loop.global(lightSource(side)) - ref.global(lightSource(side))) < 1.e-9);
        CHECK(length(half.global(lightSource(side)) + ref.global(lightSource(side))) < 1.e-9);
        V direction = unit({-.58, .79, .194});
        for (int k = 0; k < 25; ++k) {
            double t = k * period / 24.;
            auto frame = remoteFrame(side, t);
            auto ray = frame.global(direction);
            CHECK(std::abs(length(ray) - 1.) < 1.e-12 && length(frame.local(ray) - direction) < 1.e-10);
            CHECK(length(frame.x.Cross(frame.y) - frame.z) < 1.e-10);
            CHECK(length(frame.global(lightSource(side)) + unit(positionOf(home(side), t))) < 1.e-11);
            Game local;
            local.system = side;
            local.earth = t;
            local.mode = Mode::Ship;
            local.phase = Phase::Space;
            CHECK(length(local.catalogueAxis(direction) - ray) < 1.e-10);
            CHECK(length(local.observedAxis(ray) - direction) < 1.e-10);
        }
    }
    Game red;
    red.system = 2;
    red.stage = 5;
    red.dock();
    auto day = red.localLight();
    red.body.pos = red.mapPoint({pi, 0.});
    auto night = red.localLight();
    CHECK(day.y > .13 && night.y < -.13);
    CHECK(length(surveyTangent(red.location()).global(night) - redDwarf) < 1.e-12);
    auto starVector = red.catalogueAxis(night);
    CHECK(length(starVector + unit(positionOf(12, red.earth))) < 1.e-10);
    CHECK(length(red.observedAxis(starVector) - night) < 1.e-10);
    auto magn = [&](const char* id) {
        const auto& s = cat.stars.at(*id == '0' ? 0 : cat.lookup(id));
        return s.absmag + 5. * log10(length(V(s.x, s.y, s.z) - origin[2])) - 5.;
    };
    CHECK(std::abs(magn("0") - .413) < .002);
    CHECK(std::abs(magn("71453") + 5.46) < .004);
    CHECK(std::abs(magn("71456") + 6.82) < .005);
    std::cout << "HYG from Proxima: Sun " << magn("0") << ", Alpha A/B " << magn("71456") << " / "
              << magn("71453") << "\n";
    auto stars = sharpSources(cat);
    int distinct = 0;
    for (size_t i = 2; i < stars.size(); i += 4)
        distinct += stars[i] != 0;
    CHECK(distinct >= 35000);
    auto close = assemble(cat, 0, map);
    CHECK(close.size() == size_t(skyWidth * skyHeight * 4));
    for (size_t i = 0; i < map.size() / 9 * 8; i++)
        CHECK(close[4 * i + 3] == map[i]);
    auto remote = assemble(cat, 1, map);
    CHECK(remote.size() == size_t(skyWidth * skyHeight * 3));
    CHECK(assemble(cat, 2, map).size() == size_t(2048 * 1024 * 3));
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
    // Same optics above the bright and dark faces, and then looking away.
    V s = unit(-earth);
    g.cruisePos = earth + s * 6800.;
    auto lit = meter(-s);
    CHECK(lit.reflected > .6 && lit.glare < .001);
    auto transverse = unit(s.Cross({0., 1., 0.}));
    CHECK(meter(transverse).reflected > .1);
    g.cruisePos = earth - s * 6800.;
    CHECK(meter(s).reflected < .001 && meter(s).visible < .001);
    CHECK(meter(-s).reflected < .001 && meter(-s).glare < .001);
    SkyAdaptation aid;
    CHECK(aid.update(1., lit.reflected) < .01);
    double low = aid.update(1.25, 0.);
    CHECK(low > .04 && low < .3);
    for (int i = 1; i <= 90; i++)
        aid.update(1.25 + i * .08, 0.);
    CHECK(aid.gain > .99);
    CHECK(aid.update(8.75, lit.reflected) < .01);
    CHECK(aid.update(0., 0.) == 1.);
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
