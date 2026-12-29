#include "World.h"
#include "Viaduct.h"
#include "Forecourt.h"
#include "Practice.h"
#include "Landscape.h"
#include <iostream>
#include <set>
#include <stdexcept>
using namespace tide;
namespace {
void check(bool valid, const char* why) {
    if (!valid)
        throw std::runtime_error(why);
}
} // namespace
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? argv[1] : std::filesystem::path("Game/data"));
    using Anchor = std::pair<double, double>;
    int posts = 0, paint = 0, spaces = 0, trunks = 0, edgeChecks = 0, tall = 0, unchanged = 0;
    const int count = argc > 2 && std::string(argv[2]) == "--all" ? 512 : 12;
    for (int n = -4; n < count; ++n) {
        Game g;
        startExercise(g, n < 0 ? Exercise(int(Exercise::Country) + n) : Exercise::Country,
                      unsigned(std::max(n, 0)));
        V eye = g.car.pos;
        auto signs = vergeMarkers(eye, 260.);
        std::set<Anchor> slots;
        for (const auto& s : signs) {
            V p = s.point;
            check(slots.emplace(p.x, p.z).second, "duplicate marker");
            check(length(p - eye) < 261. && std::abs(earthFloor(p.x, p.z) - p.y) < 1.e-5, "suspended marker");
            check(!roadSample(p).paved(.74) && !hardstanding(p, .43), "marker on driveway");
            check(std::abs(length(s.across) - 1.) < 1.e-7, "blade basis");
            ++posts;
        }
        for (const auto& s : vergeMarkers(eye + forward(g.car.yaw) * 31., 172.)) {
            check(slots.count({s.point.x, s.point.z}) != 0, "marker drift");
            ++unchanged;
        }
        const int i = int(floor(eye.x / 32.)), j = int(floor(eye.z / 32.));
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x) {
                Landscape::Tile t;
                t.origin = {(i + x) * 32, (j + y) * 32, 2};
                auto data = Landscape::build(t);
                for (int k = 0; k < int(data.size()); ++k) {
                    float phase = -data[k].normal.y;
                    check(phase >= -1.f && phase <= 1.f, "terrain channel range");
                    if (phase <= 0.)
                        continue;
                    check(data.roads[k][2] > 8, "line on unpaved terrain");
                    int u = t.origin.x + 2 * (k % 17), v = t.origin.z + 2 * (k / 17);
                    Pavement p;
                    earthKnot(u, v, &p, true);
                    check(p.paved(-1.44) && std::abs(p.width - countryWidth) < 1.e-5 &&
                              std::abs(.2f + .8f * p.stripe - phase) < 1.e-5f,
                          "incorrect paint phase");
                    paint += phase > .72;
                    spaces += phase < .49;
                }
                for (auto& shoot : t.grass) {
                    V p(t.origin.x + shoot.x * .001, shoot.y, t.origin.z + shoot.z * .001);
                    check(!hardstanding(p, .53) && !roadSample(p).paved(2.41), "overgrown road");
                }
                for (auto& prop : t.props) {
                    if (prop.type != Prop::Pine && prop.type != Prop::Aspen)
                        continue;
                    V p = prop.p;
                    double edge = 100.;
                    check(!developed(p.x, p.z, 3.6, &edge), "tree on pavement");
                    if (edge < 11.) {
                        check(fieldObstacle(p + V(0., .57, 0.), .1), "invisible trunk");
                        ++trunks;
                    }
                    ++tall;
                }
                auto a = t.origin;
                Landscape::Tile next;
                next.origin = {a.x + 32, a.z, 2};
                auto q = Landscape::build(next);
                for (int z = 0; z < 17; ++z) {
                    check(q[z * 17].normal.y == data[z * 17 + 16].normal.y &&
                              q.roads[z * 17] == data.roads[z * 17 + 16],
                          "tile seam");
                    ++edgeChecks;
                }
            }
    }
    std::cout << posts << " blades (" << unchanged << " repeated), " << paint << " stripes and " << spaces
              << " gaps, " << trunks << " roadside trees of " << tall << ", " << edgeChecks
              << " shared samples\n";
    check(posts > 62 && unchanged > 37 && paint > 76 && spaces > 76 && trunks > 3,
          "insufficient road coverage");
}