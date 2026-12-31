#pragma once
#include "Basis.h"
#include <istream>
#include <ostream>

namespace tide {
// The local sweep clock is visual state. Keep a single previous stroke so
// each point can recover the true time since its most recent crossing,
// including the pause between intermittent sweeps. No wetness texture or
// extra render pass. Switching modes always completes the active stroke.
struct Wipers {
    enum Setting { Auto, Intermittent, Fast, Off, Count };
    Setting setting = Auto;
    double elapsed = -1., span = 1., previous = 1., gap = 8.;
    unsigned serial = 0;
    bool running() const { return elapsed >= 0. && elapsed < span; }
    const char* change() {
        setting = Setting((setting + 1) % Count);
        constexpr const char* labels[] = {"雨刷    自动", "雨刷    间歇", "雨刷    快速", "雨刷    关闭"};
        return labels[setting];
    }
    void advance(double dt, double rate) {
        const bool enabled = setting != Off && (setting != Auto || rate > .056);
        if (elapsed >= 0.)
            elapsed += dt;
        if (!enabled) {
            if (elapsed > span + 6.)
                elapsed = -1.;
            return;
        }
        const double power = setting == Auto ? smooth((rate - .18) / .79) : setting == Fast ? 1. : 0.;
        const double delay = 2.59 * (1. - power) * (1. - power);
        if (elapsed >= 0. && elapsed < span + delay)
            return;
        // When the rain intensifies part way through a wait, do not jump
        // directly to the middle of the next stroke.
        double carry = elapsed < 0. ? dt : std::min(dt, elapsed - span - delay);
        previous = span;
        gap = elapsed < 0. ? 8. : elapsed - span - carry;
        span = 1.471 - .493 * power;
        const double full = span + delay;
        if (carry >= full) {
            gap = delay;
            previous = span;
            serial += unsigned(std::fmod(std::floor(carry / full), 256.));
            carry = std::fmod(carry, full);
        }
        elapsed = carry;
        serial = (serial + 1) & 255u;
    }
    // Piecewise quadratic, zero velocity at each reversal. Distance goes
    // from zero (park) to one (top), then down to zero on the return pass.
    double travel() const {
        if (!running())
            return 0.;
        double x = 1. - std::abs(2. * elapsed / span - 1.);
        return x < .5 ? 2. * x * x : 1. - 2. * (1. - x) * (1. - x);
    }
};
// A local weather override for the terrestrial surface. The optical layer
// changes faster than the surface film. Use simulated seconds, never frames.
struct Rain {
    enum Preset { Local, Drizzle, Shower, Clearing, Count };
    Wipers blades;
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
        blades.advance(dt, rate);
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
        blades = {};
        return true;
    }
};
} // namespace tide
