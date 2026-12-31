#pragma once
#include "Scene.h"

namespace tide {
// A fitted driving glove, in millimetres about a vertical rim. The right
// and left buffers share the pattern and have opposite winding. These
// sweeps are built once with the other rigid primitives.
inline void cockpitGlove(std::vector<Vertex>& vertices, int sign) {
    struct Station {
        V p;
        double wide, deep;
    };
    constexpr int segments = 10;
    using Ring = std::array<V, segments>;
    auto sweep = [&](V guide, std::initializer_list<Station> sequence) {
        std::array<Ring, 14> rings{}, normals{};
        int n = int(sequence.size());
        auto path = sequence.begin();
        auto point = [&](int i) { return path[std::clamp(i, 0, n - 1)].p; };
        for (int i = 0; i < n; ++i) {
            V dir = unit(point(i + 1) - point(i - 1));
            V second = unit(dir.Cross(guide)), first = second.Cross(dir);
            for (int k = 0; k < segments; ++k) {
                double a = 2. * pi * k / segments;
                rings[i][k] = point(i) + first * (path[i].wide * cos(a)) + second * (path[i].deep * sin(a));
            }
        }
        for (int i = 0; i < n; ++i)
            for (int k = 0; k < segments; ++k) {
                V u = rings[i][(k + 1) % segments] - rings[i][(k + segments - 1) % segments];
                V v = rings[std::min(n - 1, i + 1)][k] - rings[std::max(0, i - 1)][k];
                normals[i][k] = unit(u.Cross(v));
            }
        auto emit = [&](int i, int j) {
            V v = rings[i][j], normal = normals[i][j];
            v.x *= sign;
            normal.x *= sign;
            vertices.push_back({floats(v / 240.), floats(normal)});
        };
        for (int i = 1; i < n; ++i)
            for (int j = 0; j < segments; ++j) {
                int a = sign == 1 ? j : (j + 1) % segments, b = sign == 1 ? (j + 1) % segments : j;
                emit(i - 1, a);
                emit(i - 1, b);
                emit(i, b);
                emit(i - 1, a);
                emit(i, b);
                emit(i, a);
            }
    };
    V y{0., 1., 0.};
    // Wrist, palm, then the curved back of the hand over the metacarpals.
    sweep(y, {{{26, -52, 82}, 30, 24},
              {{26, -47, 73}, 37, 29},
              {{25, -34, 58}, 37, 29},
              {{23, -20, 45}, 43, 27},
              {{22, -9, 34}, 46, 25},
              {{23, -1, 22}, 46, 24},
              {{27, 1, 11}, 44, 19},
              {{28, 1, 4}, 40, 15},
              {{27, 1, -2}, 36, 7}});
    // Fitted fingers wrap round the outside and under the rim. Offset the
    // distal pads by finger length so they do not meet at one flat seam.
    for (int j = 0; j < 4; ++j) {
        double h = 31. - 20.1 * j, r = j == 3 ? 8.7 : j == 1 ? 10.9 : 10.2;
        double end = j == 3 ? 12. : j == 1 ? -1. : 2.;
        sweep(y, {{{31, h - 2, 21}, r, r},
                  {{36, h, 12}, r * 1.06, r * 1.1},
                  {{36, h, 4}, r, r * 1.08},
                  {{33, h, -7}, r * .94, r},
                  {{27, h, -17}, r, r * 1.08},
                  {{19, h, -25}, r * .93, r},
                  {{8 + end * .41, h, -30}, r * .91, r * .94},
                  {{end - 5, h - .6, -30}, r * .86, r * .91},
                  {{end - 13, h - 1, -26}, r * .83, r * .85},
                  {{end - 17, h - 1, -21}, r * .57, r * .61},
                  {{end - 18, h - 1, -19}, .28, .32}});
    }
    // Thumb rests just inside the rim above the horizontal spoke.
    sweep({0., 0., 1.}, {{{17, -18, 48}, 12, 11},
                         {{5, -2, 39}, 16, 15},
                         {{-10, 11, 34}, 15, 14},
                         {{-23, 26, 30}, 14, 13},
                         {{-29, 38, 22}, 12.5, 13},
                         {{-29, 47, 13}, 12, 11.4},
                         {{-26, 54, 5}, 10, 10},
                         {{-23, 57, 1}, 6.5, 7},
                         {{-21, 58, -2}, .32, .32}});
}

inline void cockpitSleeve(std::vector<Vertex>& vertices) {
    // Fraction along the forearm, from the elbow (0) to the glove (1).
    // Slight folds at the closure keep the band from floating over it.
    struct Cut {
        double along, r;
    };
    constexpr Cut profile[] = {{-.04, .061}, {.12, .064},  {.36, .0625}, {.462, .058}, {.514, .061},
                               {.559, .059}, {.593, .060}, {.618, .056}, {.644, .057}, {.724, .056},
                               {.741, .052}, {.773, .050}, {.811, .051}, {.829, .048}, {.849, .047},
                               {.867, .045}, {.884, .045}, {.897, .043}, {.961, .041}, {1.04, .038}};
    constexpr int sides = 18, count = int(std::size(profile));
    for (int i = 0; i < count - 1; ++i) {
        double slope = (profile[i + 1].r - profile[i].r) / (.136 * (profile[i + 1].along - profile[i].along));
        auto point = [&](int j, int k) {
            double a = 2. * pi * k / sides;
            double x = cos(a), z = -sin(a);
            double r = profile[j].r / .136;
            auto along = profile[j].along;
            double band = std::min(1., std::max(.0, (.787 - along) * 8.));
            double fold = 1. + .022 * band * sin(5. * a + along * 6.);
            V v(x * r * fold, along - .5, z * r * fold);
            vertices.push_back({floats(v), floats(unit({x, -slope, z}))});
        };
        for (int j = 0; j < sides; ++j) {
            point(i, j);
            point(i, j + 1);
            point(i + 1, j + 1);
            point(i, j);
            point(i + 1, j + 1);
            point(i + 1, j);
        }
    }
}
} // namespace tide
