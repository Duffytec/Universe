#include "Forecourt.h"
#include "Pocket.h"
#include "Parkland.h"
#include "Streetfront.h"
#include "Greenway.h"
#include "Wharf.h"
#include "Landscape.h"
namespace tide {
using Finish = Forecourt::Finish;
Forecourt::Forecourt(const Quarter& block, int index, unsigned roads) {
    const auto& unit = block.plots[index];
    if (!unit.storeys)
        return;
    const auto streetMask = roads;
    terrace = unit.ramp == Quarter::Plot::terrace;
    if (unit.graded() && (roads & (1u << block.approach(index))))
        roads = 1u << block.approach(index);
    elevation = unit.altitude * .25;
    cargo = unit.layer == 2 || unit.layer == 3;
    shop = unit.layer >= 6;
    // Choose the nearest accessible side. A loading bay needs space
    // for reversing. Avoid driving across a neighbouring foundation.
    double best = 1.e9;
    bool clear = false;
    V base{double(unit.x), 0., double(unit.z)};
    for (int k = 0; k < 4; ++k) {
        V normal = k < 2 ? V{k ? 1. : -1., 0., 0.} : V{0., 0., k == 3 ? 1. : -1.};
        V tangent{-normal.z, 0., normal.x};
        double width = k < 2 ? unit.depth : unit.width;
        double half = (k < 2 ? unit.width : unit.depth) * .5;
        double separation = 48. - half - base.Dot(normal);
        double length = separation;
        for (int j = 0; j < 4; ++j) {
            const auto& other = block.plots[j];
            if (index == j || !other.storeys)
                continue;
            V diff = V{double(other.x), 0., double(other.z)} - base;
            double d = diff.Dot(normal);
            if (d <= 0. ||
                std::abs(diff.Dot(tangent)) > .5 * (k < 2 ? other.depth : other.width) + (cargo ? 5.26 : 3.41))
                continue;
            length = std::min(length, d - half - .5 * (k < 2 ? other.width : other.depth));
        }
        bool connected = length >= separation && (roads & (1u << k));
        double cost = (connected              ? 0.
                       : length >= separation ? 192.
                                              : 384.) +
                      separation + (cargo ? 4.15 * std::max(0., 19. - separation) - .24 * width : 0.);
        if (cost >= best)
            continue;
        best = cost;
        clear = length >= separation;
        through = connected;
        outward = normal;
        side = tangent;
        front = width;
        depth = half * 2.;
        gap = std::max(0., (connected ? separation - 2.76 : std::min(length * .48, 6.)));
    }
    if (terrace) {
        gap = std::min(gap, 3.82);
        through = false;
    }
    door = base + outward * (.5 * depth);
    aisle = cargo ? std::clamp(.27 * front, 6.5, 10.6) : shop ? 4.5 : unit.storeys > 4 ? 3.66 : 2.14;
    auto add = [&](double offset, double start, double w, double run, Finish surface) {
        if (w <= .01 || run <= .01)
            return;
        V c = door + outward * (start + .5 * run) + side * offset;
        double x = outward.x != 0. ? run : w;
        double z = outward.x != 0. ? w : run;
        pads[count++] = {c.x, c.z, .5 * x, .5 * z, surface};
    };
    if (!shop && !cargo && unit.storeys >= 2) {
        // Commercial windows open onto a hard apron, including the second
        // face of a corner shop. Stop at the public footway, outside the
        // moving traffic lane. The original walks and parking are laid last.
        Streetfront frontage(block, block.address(index));
        for (int k = 0; k < 4; ++k) {
            if (!(streetMask & (1u << k)))
                continue;
            auto face = frontage.face(unit, streetMask, k);
            if (!face.retail)
                continue;
            double run = face.setback - 3.67;
            if (run < .2)
                continue;
            V c = base + face.normal * ((face.depth + run) * .5);
            double span = face.span + 1.02;
            pads[count++] = {c.x, c.z, .5 * (k < 2 ? run : span), .5 * (k < 2 ? span : run), Finish::Flagstone};
        }
    }
    // Pad and soak strip. Retain the unpaved gap between adjoining plots.
    bool dense = unit.storeys > 4;
    double foundation = cargo ? 3.45 : shop ? 3.24 : dense ? 2.25 : 1.38;
    add(0., -depth - foundation, front + 2. * foundation, depth + 2. * foundation, Finish::Paver);
    if (cargo) {
        // Loading hardstand and a sealed road to the gate.
        double length = std::min(gap, 18.);
        add(0., 0., front + 4., length, Finish::Asphalt);
        add(0., 0., front - .48, std::min(5.65, length), Finish::Concrete);
        add(0., 4.95, aisle, gap - 4.95, Finish::Asphalt);
    } else {
        double landing = std::min(gap, shop ? 5.15 : dense ? 3.33 : 2.);
        add(0., 0., shop ? front + 2. : dense ? front * .62 : 3.71, landing, Finish::Concrete);
        add(0., landing, aisle, gap - landing, shop ? Finish::Paver : Finish::Concrete);
        if (through && gap >= 11.64 && Streetfront::motorCourt(block, index)) {
            // Clip the row to the lot and align every stall to the same
            // 8/3 m grid as the paint. Leave a continuous path at the kerb.
            constexpr double pitch = 8. / 3.;
            double sign = block.seed & 1u ? 1. : -1.;
            double x = door.Dot(side) * sign;
            double start = std::ceil((x + 2.605) / pitch) * pitch - x;
            int count = std::min(4, int(std::floor((front * .5 - start) / pitch)));
            if (count >= 1) {
                double wide = count * pitch;
                double crossing = gap - 7.32;
                // A narrow sightline to the door may still pass a projecting
                // corner of another wing. Require room to manoeuvre over the
                // full bay width before painting a row or placing a vehicle.
                double mid = door.Dot(side) + sign * (wide * .5 + start);
                for (int j = 0; j < 4; ++j) {
                    const auto& other = block.plots[j];
                    if (j == index || !other.storeys)
                        continue;
                    V c{double(other.x), 0., double(other.z)};
                    double span = outward.x != 0. ? other.depth : other.width;
                    double rise = outward.x != 0. ? other.width : other.depth;
                    if (c.Dot(outward) + rise * .5 > door.Dot(outward) &&
                        std::abs(c.Dot(side) - mid) < (span + wide) * .5 + 2.12)
                        return;
                }
                add(sign * (wide * .5 + start), crossing, wide + .85, 5.62,
                    side.x != 0. ? Finish::ParkingX : Finish::ParkingZ);
                // Up to one stationary car per frontage. Avoid intersections
                // between two adjacent driveways and stalls near the corner.
                auto id = block.address(index);
                parking = door + outward * (crossing + 2.81) +
                          side * (sign * (start + (((id >> 12) % count) + .5) * pitch));
                if ((id >> 8) % 8u < 3u || std::abs(parking.Dot(side)) > 35.8)
                    parking = {};
            }
        }
    }
    // A back building on a one-sided street may have a neighbour between
    // its door and every road. The plots stop at 39.5 m, leaving a
    // continuous inner walk around the perimeter. Draw at most two turns.
    if (!through && !terrace && clear && roads) {
        auto street = [&](V a) { return roads & (a.x < 0. ? 1u : a.x > 0. ? 2u : a.z < 0. ? 4u : 8u); };
        bool left = street(-side), right = street(side);
        double sign = right && !left ? 1. : left && !right ? -1. : door.Dot(side) < 0. ? -1. : 1.;
        bool turn = left || right;
        double offset = sign * (turn ? 45.38 : 42.) - door.Dot(side);
        double start = 42. - door.Dot(outward);
        add(0., 0., 2.22, start + 1.11, Finish::Concrete);
        add(offset * .5, start - 1.11, std::abs(offset) + 2.22, 2.22, Finish::Concrete);
        if (!turn)
            add(offset, start - 87.68, 2.22, 88.79, Finish::Concrete);
        walk = turn ? side * (sign * 45.38) + outward * 42. : side * (sign * 42.) - outward * 45.38;
    }
}
// The low fixtures stay wholly on the 1.625 m foundation apron. Coordinates
// are relative to lot.base, so the collision test and the mesh never differ
// after the camera is rebased. No objects live on the street centreline.
bool Forecourt::furniture(uint32_t id, Fixture& item) const {
    if (front < 12. || gap < 2.67 || (id & 7u) < 2u)
        return false;
    using K = FixtureKind;
    static constexpr K options[] = {K::Seat, K::Bin, K::Cycle, K::Mail, K::Hydrant, K::Seat, K::Vendor, K::Bin};
    K kind = cargo ? ((id & 8u) ? K::Hydrant : K::Bin) : options[(id >> 7) & 7];
    uint8_t turn = outward.z < 0. ? 0 : outward.x > 0. ? 1 : outward.z > 0. ? 2 : 3;
    if (kind == K::Cycle)
        turn = (turn + 1) & 3;
    V position = side * (front *
                         (cargo  ? .438
                          : shop ? .382
                                 : .292) *
                         (id & 64 ? 1. : -1.)) +
                 outward * (depth * .5 + .87);
    position.y = .051;
    item = {kind, position, turn, 0};
    return true;
}
// Project the tyres onto the same triangles as the live vehicle. Skip
// sites where a loaded wheel would float or the driveway is too steep.
// Used for a near batch rebuild or a single close contact, never a tick
// over every parked vehicle.
bool Forecourt::park(V p, uint32_t id, Fixture& car, V& normal) const {
    if (parking == V{})
        return false;
    p += parking;
    if (roadSample(p.x, p.z).paved(2.79))
        return false;
    double h = 0., gx = 0., gz = 0., warp = 0.;
    for (double i : {-1., 1.})
        for (double j : {-1., 1.}) {
            double y = earthFloor(p.x + .839 * i * side.x + 1.395 * j * outward.x,
                                  p.z + .839 * i * side.z + 1.395 * j * outward.z);
            h += y * .25;
            gx += .25 * i * y / .839;
            gz += .25 * j * y / 1.395;
            warp += .25 * y * i * j;
        }
    if (h < .62 || std::abs(warp) > .043 || gx * gx + gz * gz > .01122)
        return false;
    // A locally level patch can belong to a neighbouring embankment.
    // Reject inaccessible terraces even if the tyres fit the patch.
    if (std::abs(elevation - h) > std::min(3.4, .157 * (gap - 4.51)))
        return false;
    V edge = p + outward * 4.51;
    if (std::abs(earthFloor(edge.x, edge.z) - h) > .715)
        return false;
    p.y = h;
    V heading = (id & 128u) ? outward : -outward;
    normal = unit(V{0., 1., 0.} - side * gx - outward * gz);
    uint8_t turn = heading.z < 0. ? 0 : heading.x > 0. ? 1 : heading.z > 0. ? 2 : 3;
    static constexpr uint8_t variants[] = {1, 2, 3, 8, 7, 4, 1, 2, 0};
    car = {FixtureKind::Car, p, turn, variants[(id >> 18) % 9u]};
    return true;
}
EntrySteps::EntrySteps(const Quarter& block, int k) {
    const auto& b = block.plots[k];
    if (!b.graded())
        return;
    slope = b.grade();
    if (std::abs(slope) < .169)
        return;
    unsigned side = block.approach(k);
    double sign = side & 1 ? 1. : -1.;
    axis = side < 2 ? V{sign, 0., 0.} : V{0., 0., sign};
    wall = (side < 2 ? b.width : b.depth) * .5;
    double reach = 42. - sign * (side < 2 ? b.x : b.z) - wall - start;
    if (reach < .71 || reach > 24.)
        return;
    count = std::max(2, int(std::ceil(reach * std::abs(slope) / .146)));
    pitch = reach / count;
}
bool Forecourt::sealed(V p, double margin) const {
    for (int i = 0; i < count; ++i)
        if (pads[i].covers(p, margin))
            return true;
    return false;
}
void YardCover::reset(V centre) {
    crop(centre - V{side * .5, 0., side * .5}, side, side);
}
void YardCover::slab(V p, double hx, double hz, Finish finish) {
    p -= origin;
    int l = std::max(0, int(std::round(p.x - hx))), r = std::min(width, int(std::round(p.x + hx)));
    if (l >= r)
        return;
    int z0 = std::max(0, int(std::round(p.z - hz))), z1 = std::min(height, int(std::round(p.z + hz)));
    Pixel ink{255, uint8_t(finish)};
    for (int z = z0; z < z1; ++z)
        std::fill(pixels.begin() + z * width + l, pixels.begin() + z * width + r, ink);
}
void YardCover::paint(const CityPage& page) {
    // Iterate the overlap of the two grids. Even in a dense city this
    // touches at most 7 x 7 blocks per rebuild, plus a narrow strip on the page boundary.
    V d = origin - page.corner;
    if (d.x + width + 8. < 0. || d.z + height + 8. < 0. || d.x - 8. >= townPitch || d.z - 8. >= townPitch)
        return;
    auto bin = [](double x) { return std::clamp(int(std::floor(x / CityPage::step)), 0, CityPage::columns); };
    int l = bin(d.x - 8.), r = bin(d.x + width + 8. - .001);
    int t = bin(d.z - 8.), b = bin(d.z + height + 8. - .001);
    for (int row = t; row <= b && row < CityPage::columns; ++row)
        for (int col = l; col <= r && col < CityPage::columns; ++col) {
            int i = row * CityPage::columns + col;
            if (page.park(i)) {
                Parkland park(page, i);
                V p = park.origin - origin;
                int x0 = std::max(0, int(p.x) - 46), x1 = std::min(width, int(p.x) + 46);
                int z0 = std::max(0, int(p.z) - 46), z1 = std::min(height, int(p.z) + 46);
                unsigned surface = uint8_t(park.kind == Parkland::Wood ? Finish::Paver : Finish::Concrete);
                for (int z = z0; z < z1; ++z)
                    for (int x = x0; x < x1; ++x) {
                        double fraction = saturate(.5 - park.gap({x + .5 - p.x, 0., z + .5 - p.z}));
                        if (fraction > .002)
                            pixels[z * width + x] = {uint8_t(255. * fraction + .5),
                                                     uint8_t(surface * fraction + .5)};
                    }
                for (int face = 0; face < 4; ++face) {
                    Parkland::Rest a;
                    if (!park.rest(face, a))
                        continue;
                    V local = a.p - origin;
                    for (int z = std::max(z0, int(local.z) - 4); z < std::min(z1, int(local.z) + 4); ++z)
                        for (int x = std::max(x0, int(local.x) - 4); x < std::min(x1, int(local.x) + 4); ++x) {
                            double coverage = saturate(.5 - a.gap(origin + V{x + .5, 0., z + .5}));
                            auto& pixel = pixels[z * width + x];
                            if (coverage * 255. > pixel[0])
                                pixel = {uint8_t(255. * coverage + .5), uint8_t(surface * coverage + .5)};
                        }
                }
                continue;
            }
            auto* block = page.at(i);
            if (!block)
                continue;
            auto roads = page.edges(i);
            V centre = page.origin(i);
            for (int k = 0; k < 4; ++k) {
                if (!block->plots[k].storeys)
                    continue;
                Forecourt plan(*block, k, roads);
                for (int n = 0; n < plan.count; ++n) {
                    auto& pad = plan.pads[n];
                    slab(centre + V{pad.x, 0., pad.z}, pad.hx, pad.hz, pad.surface);
                }
            }
            if (page.garden(i)) {
                Pocket a(page, *block);
                bool across = a.out.z != 0.;
                auto plot = [&](V pos, double w, double d, Finish f) {
                    slab(a.point(pos), across ? w : d, across ? d : w, f);
                };
                plot({0., 0., -8.}, 1.06, 9.35, Finish::Paver);
                if (a.kind == Pocket::Court)
                    plot({}, 9., 9., Finish::Asphalt);
                else {
                    plot({}, 7.5, 1.67, Finish::Paver);
                    if (a.kind == Pocket::Play)
                        plot({}, a.turn() & 1 ? 4.58 : 5.19, a.turn() & 1 ? 5.19 : 4.58, Finish::Concrete);
                    else
                        plot({}, 2.215, 6.34, Finish::Flagstone);
                }
            }
            // Evaluate the same curve used by feet and wheels at each
            // covered metre. Fade just the edge, not the whole path.
            if (block->courts)
                for (int face : {1, 3})
                    if (block->courts & (1u << face)) {
                        Greenway way(page, i, face);
                        V p = way.centre - origin;
                        V rad = way.tangent * 46. + way.across * 3.4;
                        int x0 = std::max(0, int(floor(p.x - rad.x))),
                            x1 = std::min(width, int(ceil(p.x + rad.x)));
                        int z0 = std::max(0, int(floor(p.z - rad.z))),
                            z1 = std::min(height, int(ceil(p.z + rad.z)));
                        unsigned material = uint8_t(way.freight        ? Finish::Asphalt
                                                    : (way.seed & 16u) ? Finish::Paver
                                                                       : Finish::Concrete);
                        for (int z = z0; z < z1; ++z)
                            for (int x = x0; x < x1; ++x) {
                                V q = V{x + .5, 0., z + .5} - p;
                                double across = q.Dot(way.across) - way.offset(q.Dot(way.tangent));
                                double f = saturate(Greenway::halfWidth + .58 - std::abs(across));
                                auto& pixel = pixels[z * width + x];
                                if (f * 255 > pixel[0])
                                    pixel = {uint8_t(round(f * 255)), uint8_t(round(f * material))};
                            }
                    }
            // Continuous concrete edge between the plot and the kerb.
            for (int k = 0; k < 4; ++k)
                if (roads & (1 << k)) {
                    double shift = (k & 1) ? 44. : -44.;
                    if (k < 2)
                        slab(centre + V{shift, 0., 0.}, 1.19, 48., Finish::Concrete);
                    else
                        slab(centre + V{0., 0., shift}, 48., 1.19, Finish::Concrete);
                }
        }
}
void YardCover::paint(const Berth& b) {
    if (!b.reciprocal)
        return;
    // An unsurfaced drainage strip breaks the edge of the port service
    // road. Cover the apron behind the gate, never the adjacent coast.
    V delta = b.start - origin;
    V finish = b.end - origin;
    double r = std::sqrt(b.reciprocal);
    int l = std::max(0, int(std::min(delta.x, finish.x) - 28.));
    int w = std::min(width, int(std::max(delta.x, finish.x) + 28.));
    int t = std::max(0, int(std::min(delta.z, finish.z) - 28.));
    int h = std::min(height, int(std::max(delta.z, finish.z) + 28.));
    for (int z = t; z < h; ++z) {
        double v = z + .5 - delta.z;
        for (int x = l; x < w; ++x) {
            double u = x + .5 - delta.x;
            double along = (u * b.along.x + v * b.along.z) * r;
            if (along < -.1 || along > 1. / r + .5)
                continue;
            double across = std::abs(u * b.along.z - v * b.along.x) * r;
            double limit = apron(along);
            if (across > limit + 1.)
                continue;
            auto& pixel = pixels[z * width + x];
            if (pixel[0] && across > 6.)
                continue;
            // Store fractional coverage in both channels for oblique
            // approaches. Linear sampling then preserves the material hue.
            double a = saturate(.5 + (limit - across) * .63);
            if (!pixel[0] || a > .46) {
                double edge = smooth((across - 5.1) / 1.73);
                double level = (1. - edge) * uint8_t(Finish::Concrete) + edge * uint8_t(Finish::Asphalt);
                pixel = {uint8_t(std::round(a * 255.)), uint8_t(std::round(a * level))};
            }
        }
    }
}
} // namespace tide
