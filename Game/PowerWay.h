#pragma once
#include "Verge.h"

namespace tide {
// Endpoints refer to pole bases, in absolute metres. A small-sag parabola
// matches the two different support heights and the chosen midspan drop.
struct SpanWire {
    double offset, height, thickness, slack;
};
struct FeedSpan {
    V a, b, out;
    static constexpr SpanWire lines[]{{.30, 6.795, .084, 1.16}, // lower telecom bundle
                                      {.46, 8.116, .033, .82},  {-.42, 8.116, .033, .82},
                                      {.80, 11.048, .023, .74}, {-.80, 11.048, .023, .74},
                                      {.80, 11.748, .023, .71}, {-.36, 11.748, .023, .71},
                                      {-.80, 11.748, .023, .71}};
    V axis() const { return {out.z != 0. ? 1. : 0., 0., out.x != 0. ? 1. : 0.}; }
    double run() const { return (b - a).Dot(axis()); }
    double sag(const SpanWire& w) const {
        double t = run() * (1. / 48.);
        return w.slack * std::min(1.24, t * t);
    }
    V point(const SpanWire& w, double t) const {
        return mix(a, b, t) + out * w.offset + V{0., w.height - 4. * t * (1. - t) * sag(w), 0.};
    }
    bool clear() const {
        double length = run();
        if (length < 23. || length > 65. || std::abs(a.y - b.y) > .113 * length)
            return false;
        // Check the lowest bundle against the actual terrain. Do this only
        // for otherwise suitable streetlight pairs.
        for (double t : {.16, .33, .5, .67, .84}) {
            auto p = point(lines[0], t);
            if (p.y - earthFloor(p.x, p.z) < 4.98)
                return false;
        }
        return true;
    }
};

// One street direction per district. Opposite kerbs cannot both claim
// the same run. End a run at a quay, steep grade or incomplete street.
struct PowerWay {
    FeedSpan span{};
    unsigned slots = 0;
    static constexpr double mastHeight = 12.05;
    static int face(const CityPage& page) {
        unsigned seed = (unsigned(page.place) + 77u) * 0x9e3779b9u;
        return int(seed >> 30);
    }
    static bool enabled(const CityPage& page, const Quarter& b, int side) {
        if (!b.verge || b.apron || side != face(page) || !(page.edges(b.cell) & (1u << side)))
            return false;
        unsigned line = side < 2 ? b.cell % 32u : b.cell / 32u;
        uint32_t tag = (unsigned(page.place) + 93u) * 0xba583637u + (line + 7u) * 0x914278b9u;
        tag = (tag ^ (tag >> 17)) * 0x7feb352du;
        unsigned ratio = page.lettering >= 1 && page.lettering <= 7 ? 12u
                         : b.climate == Quarter::Humid              ? 9u
                         : b.climate == Quarter::Dry                ? 6u
                         : b.layout == 0                            ? 7u
                                                                    : 3u;
        if ((tag >> 28) >= ratio)
            return false;
        for (auto& p : b.plots)
            if (p.storeys > 6)
                return false;
        return true;
    }
    bool load(const Verge& verge) {
        if (!(verge.lamps & (verge.lamps - 1u)))
            return false;
        int first = 0, last = Verge::count - 1;
        while (!(verge.lamps & (1u << first)))
            ++first;
        while (!(verge.lamps & (1u << last)))
            --last;
        span = {verge.position(first, Verge::lampLine), verge.position(last, Verge::lampLine), verge.outward};
        if (!Verge::ground(span.a) || !Verge::ground(span.b) || !span.clear())
            return false;
        slots = verge.lamps;
        return true;
    }
    bool load(const CityPage& page, const Quarter& b, int side) {
        return enabled(page, b, side) && load(Verge(b, page.origin(b.cell), side));
    }
    bool link(const CityPage& page, const Quarter& b, int sign, FeedSpan& link) const {
        int side = face(page), step = side < 2 ? CityPage::columns : 1;
        int next = int(b.cell) + sign * step;
        if (next < 0 || next >= int(page.index.size()) || (step == 1 && next / 32 != int(b.cell) / 32))
            return false;
        auto adj = page.at(next);
        PowerWay other;
        if (!adj || !other.load(page, *adj, side))
            return false;
        link = sign > 0 ? FeedSpan{span.b, other.span.a, span.out} : FeedSpan{other.span.b, span.a, span.out};
        return link.clear();
    }
};
struct WireHit {
    V normal{};
    double depth = 0.;
};
// A wire can deflect a flying vehicle but is never an artificial floor.
WireHit strikeWire(V from, V to, double reach, double vertical);
} // namespace tide
