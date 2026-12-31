#pragma once
#include "Basis.h"
#include <istream>
#include <ostream>

namespace tide {
// A local weather override for the terrestrial surface. The optical layer
// changes faster than the surface film. Use simulated seconds, never frames.
struct Rain {
    enum Preset { Local, Drizzle, Shower, Clearing, Count };
    Preset preset = Local;
    double rate = 0., film = 0., cover = 0.;
    bool active() const { return preset != Local || rate > 0. || film > 0. || cover > 0.; }
    const char* name() const {
        constexpr const char* labels[] = {"自然", "细雨", "大雨", "雨后"};
        return labels[preset];
    }
    void update(double dt) {
        if (!active())
            return;
        const double rain = preset == Shower ? 1. : preset == Drizzle ? .32 : 0.;
        const double pool = preset == Shower ? 1. : preset == Drizzle ? .46 : preset == Clearing ? .76 : 0.;
        const double clouds = preset == Shower ? 1. : preset == Drizzle ? .68 : preset == Clearing ? .16 : 0.;
        auto seek = [dt](double now, double target, double speed) {
            double step = dt * speed;
            return now < target ? std::min(target, now + step) : std::max(target, now - step);
        };
        cover = seek(cover, clouds, .46);
        rate = seek(rate, rain, .55);
        film = seek(film, pool, film < pool ? .21 : .094);
    }
    void set(Preset next, bool immediate = false) {
        preset = next;
        if (immediate)
            update(60.);
    }
    void cycle() { set(Preset((preset + 1) % Count)); }
    // Bounded gameplay traction approximation. The existing combined slip
    // model still apportions the load between cornering and longitudinal force.
    double grip(double speed, bool paved) const {
        return 1. - film * (paved ? .206 + .212 * smooth((speed - 5.) / 32.) : .14);
    }
    void save(std::ostream& f) const {
        f << "RAIN " << preset << ' ' << rate << ' ' << film << ' ' << cover << '\n';
    }
    bool load(std::istream& f) {
        std::string tag;
        int n;
        auto valid = [](double v) { return v >= 0. && v <= 1.; };
        if (!(f >> tag >> n >> rate >> film >> cover) || tag != "RAIN" || n < 0 || n >= Count || !valid(rate) ||
            !valid(film) || !valid(cover))
            return false;
        preset = Preset(n);
        return true;
    }
};
} // namespace tide
