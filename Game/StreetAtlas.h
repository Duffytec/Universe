#pragma once
#include "Forecourt.h"
#include "Parkland.h"
#include "Wharf.h"

namespace tide {
// A 96 m lot takes up a 12 by 12 square in the distant pavement and
// shadow atlas. Keep the square in its original slot while the view
// moves, reusing an outgoing slot only for a newly exposed block.
struct StreetAtlas {
    using Pixel = std::array<uint8_t, 2>;
    static constexpr int cells = 80, tile = 12, edge = cells * tile, rows = edge + 2;
    static constexpr double metres = CityPage::step / tile;
    static int wrap(int n) { return n < 0 ? (n % cells + cells) % cells : n % cells; }
    int startX = 0, startZ = 0;
    bool ready = false;
    std::array<uint8_t, cells * cells> filled{};
    float phaseX() const { return float(wrap(startX)) / cells; }
    float phaseZ() const { return float(wrap(startZ)) / cells; }

    static void paint(Pixel* dst, int stride, const Quarter& block, unsigned roads) {
        auto soil = uint8_t(block.layout == 0 ? 137 : 57 + block.seed % 43u);
        for (int z = 0; z < tile; ++z) {
            Pixel* row = dst + stride * z;
            const bool road = (z == 0 && (roads & 4)) || (z == tile - 1 && (roads & 8));
            std::fill_n(row, tile, Pixel{uint8_t(road ? 218 : soil), 0});
            if (roads & 1)
                row[0][0] = 218;
            if (roads & 2)
                row[tile - 1][0] = 218;
        }
        for (const auto& b : block.plots) {
            if (!b.storeys)
                continue;
            // This lane tests two short shadow rays. Heights beyond
            // 127.5 m fully cover both. Saturate instead of wrapping.
            double top = std::min(127.5, b.height());
            auto left = [](int mid, int size) {
                return tile / 2 + int(std::floor((mid - size * .5) / metres));
            };
            auto right = [](int mid, int size) {
                return tile / 2 + int(std::ceil((mid + size * .5) / metres));
            };
            int x = left(b.x, b.width), width = right(b.x, b.width) - x;
            int end = right(b.z, b.depth);
            Pixel roof{149, uint8_t(std::round(top * 2.))};
            for (int z = left(b.z, b.depth); z < end; ++z)
                std::fill_n(dst + stride * z + x, width, roof);
        }
    }
    // In an open park the second byte represents the canopy. The same
    // two filtered shade taps used for the buildings give a soft shadow
    // beyond the dynamic map, without drawing distant trees again.
    static void paintPark(Pixel* dst, int stride, const Parkland& park) {
        for (int z = 0; z < tile; ++z) {
            Pixel* row = dst + stride * z;
            bool lane = (z == 0 && (park.roads & 4)) || (z == tile - 1 && (park.roads & 8));
            for (int x = 0; x < tile; ++x) {
                V p{(x + .5) * metres - 48., 0., (z + .5) * metres - 48.};
                bool road = lane || (x == 0 && (park.roads & 1)) || (x == tile - 1 && (park.roads & 2));
                double walk = saturate(.68 - park.gap(p) * .147);
                row[x] = {uint8_t(road ? 218 : 57 + int(52. * walk)), 0};
            }
        }
        for (int j = 0; j < Parkland::count; ++j)
            for (int i = 0; i < Parkland::count; ++i) {
                Parkland::Tree t;
                if (!park.tree(i, j, t))
                    continue;
                auto d = t.p - park.origin;
                int x = int((d.x + 48.) / metres), z = int((d.z + 48.) / metres);
                auto& shadow = dst[stride * z + x][1];
                shadow = std::max(shadow, uint8_t(t.h * 1.54));
            }
    }
    // Visitors receive consecutive rows. At the vertical seam duplicate
    // one row on each side for bilinear filtering. The texture repeats
    // horizontally. No CPU mirror of the 1.76 MiB texture is retained.
    template <class Upload>
    void update(const std::vector<std::shared_ptr<const CityPage>>& pages, V centre, Upload upload) {
        static_assert(metres == 8.);
        int oldX = startX, oldZ = startZ;
        startX = int(std::lround(centre.x / CityPage::step)) - cells / 2;
        startZ = int(std::lround((centre.z - townOffset) / CityPage::step)) - cells / 2;
        const int firstX = wrap(startX), firstZ = wrap(startZ);
        std::array<const CityPage*, cells * cells> lots{};
        std::array<uint16_t, cells * cells> address;
        constexpr int cols = CityPage::columns;
        for (auto& page : pages) {
            int x0 = int(std::lround(page->corner.x / CityPage::step)) - startX;
            int z0 = int(std::lround((page->corner.z - townOffset) / CityPage::step)) - startZ;
            for (int row = std::max(-z0, 0); row < std::min(cols, cells - z0); ++row)
                for (int col = std::max(-x0, 0); col < std::min(cols, cells - x0); ++col) {
                    int n = row * cols + col;
                    if (!(page->index[n] & 0xfffu))
                        continue;
                    int i = ((firstZ + z0 + row) % cells) * cells + (firstX + x0 + col) % cells;
                    lots[i] = page.get();
                    address[i] = uint16_t(n);
                }
        }
        std::array<Pixel, tile * edge> pixels;
        for (int z = 0; z < cells; ++z) {
            const auto row = z * cells;
            const int dz = startZ + wrap(z - firstZ) - oldZ;
            int left = -1;
            for (int x = 0; x <= cells; ++x) {
                if (x < cells) {
                    const int i = row + x, dx = startX + wrap(x - firstX) - oldX;
                    bool incoming = lots[i] != nullptr;
                    bool original = dx >= 0 && dx < cells && dz >= 0 && dz < cells;
                    bool dirty = !ready || incoming != bool(filled[i]) || (incoming && !original);
                    filled[i] = uint8_t(incoming);
                    if (dirty) {
                        if (left < 0)
                            left = x;
                        continue;
                    }
                }
                if (left < 0)
                    continue;
                int width = (x - left) * tile;
                for (int k = left; k < x; ++k) {
                    auto dst = pixels.data() + tile * (k - left);
                    if (auto page = lots[row + k]) {
                        auto n = address[row + k];
                        if (auto lot = page->at(n))
                            paint(dst, width, *lot, page->edges(n));
                        else
                            paintPark(dst, width, Parkland(*page, n));
                    } else
                        for (int t = 0; t < tile; ++t)
                            std::fill_n(dst + t * width, tile, Pixel{});
                }
                upload(left * tile, z * tile + 1, width, tile, pixels.data());
                if (z == 0)
                    upload(left * tile, edge + 1, width, 1, pixels.data());
                if (z == cells - 1)
                    upload(left * tile, 0, width, 1, pixels.data() + (tile - 1) * width);
                left = -1;
            }
        }
        ready = true;
    }
};
// Ring of one-metre yard pixels below the regional atlas. A rectangle
// begins whenever source coordinates wrap or enter previously unseen
// ground. The one-pixel fringe is sampled by the hardware bilinear filter.
struct YardWindow {
    static constexpr int span = YardCover::side, extent = span + 2;
    struct Band {
        int start, source, length;
        bool fresh;
    };
    struct Split {
        // At most two wraps and two freshness transitions.
        std::array<Band, 5> list{};
        int used = 0;
        Split(int delta, int& offset) {
            offset = std::abs(delta) >= span ? 0 : (offset + delta + span) % span;
            for (int i = -1; i <= span; ++i) {
                int source = (i - offset + span) % span;
                const bool fresh = source + delta < 0 || source + delta >= span;
                if (used && source && fresh == list[used - 1].fresh)
                    ++list[used - 1].length;
                else
                    list[used++] = {i + 1, source, 1, fresh};
            }
        }
    };
    V centre{};
    bool live = false;
    int x = 0, z = 0;
    template <class Upload>
    void update(const std::vector<std::shared_ptr<const CityPage>>& pages, V focus, Upload upload) {
        Split u(live ? int(std::lround(focus.x - centre.x)) : span, x);
        Split v(live ? int(std::lround(focus.z - centre.z)) : span, z);
        centre = focus;
        live = true;
        YardCover patch;
        for (int j = 0; j < v.used; ++j)
            for (int i = 0; i < u.used; ++i) {
                auto a = u.list[i], b = v.list[j];
                if (!a.fresh && !b.fresh)
                    continue;
                patch.crop(focus + V(a.source - .5 * span, 0., b.source - .5 * span), a.length, b.length);
                for (auto& page : pages)
                    patch.paint(*page);
                for (auto& berth : berths())
                    if (berth.nearby(focus.x, focus.z, 960.))
                        patch.paint(berth);
                const int strip = 32768 / a.length;
                for (int k = 0; k < b.length; k += strip)
                    upload(a.start, b.start + k, a.length, std::min(strip, b.length - k),
                           patch.pixels.data() + k * a.length);
            }
    }
};
} // namespace tide
