#include "StreetAtlas.h"
#include <cstring>
#include <iostream>
#include <stdexcept>
using namespace tide;
namespace {
using Pixel = StreetAtlas::Pixel;
constexpr int edge = StreetAtlas::edge;
void require(bool ok, const char* why) {
    if (!ok)
        throw std::runtime_error(why);
}
// A flat, full-image reference independent of the rolling layout.
void paint(std::vector<Pixel>& dst, V centre, const CityPage& page) {
    for (int bin = 0; bin < 1024; ++bin) {
        if (!page.park(bin))
            continue;
        Parkland park(page, bin);
        auto pos = park.origin - centre;
        int start = int(pos.x / 8.) + edge / 2 - 6, top = int(pos.z / 8.) + edge / 2 - 6;
        if (start < 0 || top < 0 || start + 12 > edge || top + 12 > edge)
            continue;
        auto at = [&](int i, int j) -> Pixel& { return dst[start + i + (top + j) * edge]; };
        for (int z = 0; z < 12; ++z)
            for (int x = 0; x < 12; ++x) {
                V p{8. * x - 44., 0., 8. * z - 44.};
                bool lane = (x == 0 && (park.roads & 1)) || (x == 11 && (park.roads & 2)) ||
                            (z == 0 && (park.roads & 4)) || (z == 11 && (park.roads & 8));
                at(x, z)[0] = uint8_t(lane ? 218 : 57 + int(52. * saturate(.68 - .147 * park.gap(p))));
            }
        for (int j = 0; j < 9; ++j)
            for (int i = 0; i < 9; ++i) {
                Parkland::Tree t;
                if (!park.tree(i, j, t))
                    continue;
                auto p = t.p - park.origin;
                auto& q = at(int(std::floor(p.x / 8.)) + 6, int(std::floor(p.z / 8.)) + 6);
                q[1] = std::max(q[1], uint8_t(t.h * 1.54));
            }
    }
    for (auto& b : page.blocks) {
        auto loc = page.origin(b.cell) - centre;
        int col = int(loc.x / 8.) + edge / 2, row = int(loc.z / 8.) + edge / 2;
        if (col < 6 || row < 6 || col + 6 > edge || row + 6 > edge)
            continue;
        unsigned roads = page.edges(b.cell);
        auto ground = b.layout == 0 ? 137 : 57 + b.seed % 43u;
        auto get = [&](int x, int z) -> Pixel& { return dst[(row + z) * edge + col + x]; };
        for (int z = -6; z < 6; ++z)
            for (int x = -6; x < 6; ++x) {
                bool lane = (x == -6 && (roads & 1)) || (x == 5 && (roads & 2)) || (z == -6 && (roads & 4)) ||
                            (z == 5 && (roads & 8));
                get(x, z)[0] = uint8_t(lane ? 218 : ground);
            }
        for (int i = 0; i < 4; ++i) {
            auto& plot = b.plots[i];
            if (!plot.storeys)
                continue;
            auto lot = b.lot({}, i);
            Pixel value{149, uint8_t(std::min(255., std::round(lot.size.y * 2.)))};
            for (int z = int(std::floor((lot.base.z - lot.size.z * .5) / 8.));
                 z < (lot.base.z + lot.size.z * .5) / 8.; ++z)
                for (int x = int(std::floor((lot.base.x - lot.size.x * .5) / 8.));
                     x < (lot.base.x + lot.size.x * .5) / 8.; ++x)
                    get(x, z) = value;
        }
    }
}
void nearPaving() {
    YardWindow ring;
    constexpr int dim = YardWindow::extent, side = YardWindow::span;
    std::vector<Pixel> image(dim * dim, Pixel{255, 255});
    std::vector<V> targets{{32592., 0., -47120.}, {-1243536., 0., -2634704.}, {339792., 0., 1690960.}};
    for (auto& b : berths())
        if (b.port == 951 || b.port == 1074)
            targets.push_back(b.start);
    size_t probes = 0, incremental = 0, full = 0;
    for (auto site : targets) {
        V start{round(site.x / 64.) * 64., 0., round(site.z / 64.) * 64.};
        for (int i = 0; i < 38; ++i) {
            V centre = start + V(64. * (i % 11), 0., 64. * ((i * 2) % 13));
            if (i >= 32)
                centre = start + V(0., 0., -64. * std::min(4, i - 32));
            auto pages = cityPages(centre, 580.);
            YardCover reference;
            reference.reset(centre);
            for (auto& p : pages)
                reference.paint(*p);
            for (auto& b : berths())
                if (b.nearby(centre.x, centre.z, 960.))
                    reference.paint(b);
            size_t bytes = 0;
            bool scroll = ring.live && flat(ring.centre, centre) < 182.;
            ring.update(pages, centre, [&](int x, int y, int w, int h, const Pixel* data) {
                require(x >= 0 && y >= 0 && w > 0 && h > 0 && x + w <= dim && y + h <= dim && w * h <= 32768,
                        "bad yard transfer");
                for (int j = 0; j < h; ++j)
                    std::copy_n(data + j * w, w, image.data() + (j + y) * dim + x);
                bytes += w * h * 2;
            });
            if (scroll) {
                incremental += bytes;
                full += side * side * 2;
            }
            if (i == 37)
                require(bytes == 0, "stationary yard update");
            for (int y = 0; y < dim; ++y) {
                int z = (y - 1 + side - ring.z) % side;
                for (int x = 0; x < dim; ++x) {
                    int u = (x - 1 + side - ring.x) % side;
                    if (image[y * dim + x] != reference.pixels[z * side + u]) {
                        std::cerr << std::fixed << "at " << centre.x + u - side / 2 << ","
                                  << centre.z + z - side / 2 << " step " << i << " pixel " << x << "," << y
                                  << "\n";
                        throw std::runtime_error("yard wrap");
                    }
                }
            }
            probes += dim * dim;
        }
    }
    require(full > 0 && incremental < .37 * full, "yard transfer budget");
    std::cout << probes << " yard and gutter samples, " << incremental << "/" << full
              << " incremental/full bytes on short moves\n";
}
} // namespace
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    nearPaving();
    StreetAtlas view;
    std::vector<Pixel> image(edge * StreetAtlas::rows, Pixel{255, 255});
    std::vector<Pixel> full(edge * edge);
    size_t uploaded = 0, compared = 0, base = 0, increment = 0;
    for (V anchor : {V(32592., 0., -47120.), V(-1243536., 0., -2634704.), V(339792., 0., 1690960.),
                     V(5135760., 0., -6656048.)}) {
        V center{round(anchor.x / 384.) * 384., 0., round((anchor.z - townOffset) / 384.) * 384. + townOffset};
        for (int step = 0; step < 29; ++step) {
            V eye = center + V(step % 8 * 384., 0., (step % 6 - 3) * 384.);
            if (step == 26 || step == 27)
                eye = center;
            auto pages = cityPages(eye, step == 24 ? 2200. : 4518.);
            if (step == 28)
                pages.clear();
            std::fill(full.begin(), full.end(), Pixel{});
            for (auto& page : pages)
                paint(full, eye, *page);
            size_t bytes = 0;
            view.update(pages, eye, [&](int x, int y, int w, int h, const Pixel* data) {
                require(x >= 0 && y >= 0 && w > 0 && h > 0 && x + w <= edge && y + h <= StreetAtlas::rows,
                        "out of bounds");
                bytes += size_t(w) * h * 2;
                for (int j = 0; j < h; ++j)
                    std::copy_n(data + j * w, w, image.data() + (y + j) * edge + x);
            });
            uploaded += bytes;
            if (step == 27)
                require(!bytes, "repeated upload");
            if (step > 0 && step < 24 && step % 6 != 0 && step % 8 != 0) {
                base += edge * edge * 2;
                increment += bytes;
            }
            require(!std::memcmp(image.data(), image.data() + edge * edge, edge * 2) &&
                        !std::memcmp(image.data() + edge, image.data() + (edge + 1) * edge, edge * 2),
                    "missing gutter");
            int shiftX = int(std::lround(view.phaseX() * edge)),
                shiftZ = int(std::lround(view.phaseZ() * edge));
            for (int z = 0; z < edge; ++z) {
                auto row = image.data() + ((z + shiftZ) % edge + 1) * edge;
                auto ref = full.data() + z * edge;
                require(!std::memcmp(row + shiftX, ref, (edge - shiftX) * 2) &&
                            !std::memcmp(row, ref + edge - shiftX, shiftX * 2),
                        "incorrectly rolled pixels");
            }
            compared += edge * edge;
        }
    }
    std::cout << compared << " samples, " << uploaded << " bytes, " << increment << "/" << base
              << " incremental/full bytes on diagonal moves\n";
    return increment >= base * .32 || increment < 10000;
}
