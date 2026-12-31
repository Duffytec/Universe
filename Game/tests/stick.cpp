#include "Stick.h"
#include <iostream>
#include <sstream>
#include <limits>
using namespace tide;
namespace {
void test(bool ok, const char* reason) {
    if (!ok) {
        std::cerr << reason << '\n';
        std::exit(1);
    }
}
PadFrame centre() {
    PadFrame f;
    f.size = 6;
    f.mapped = true;
    f.axes[4] = f.axes[5] = -1.;
    return f;
}
Control inject(Game& game, Stick& s, PadFrame f, Control c = {}) {
    s.sample(f);
    s.latch(game);
    s.mix(c, game);
    return c;
}
void run(Game& g, Control c, int ticks) {
    while (ticks-- > 0)
        g.step(c);
}
} // namespace
int main(int argc, char** argv) {
    test(argc > 1, "No data");
    loadRelief(argv[1]);
    loadLunarStates(argv[1]);
    Game g;
    g.stage = 5;
    Stick s;
    auto f = centre();
    f.axes[0] = .74;
    f.axes[1] = -1.;
    test(!inject(g, s, f).move, "Disabled on entry");
    s.enabled = true;
    test(!inject(g, s, f).move && !s.ready, "Uncentred throttle held at entry");
    f = centre();
    f.axes[1] = .087;
    test(!inject(g, s, f).move && s.ready, "Ignore drift");
    f.axes[1] = -.55;
    f.axes[0] = -.55;
    auto u = inject(g, s, f);
    test(std::abs(u.move - .3875) < 1e-8 && std::abs(u.move + u.strafe) < 1e-8, "Cubic stick expo");
    f.buttons = 1u << Stick::A;
    test(inject(g, s, f).jump && s.pressedOnce(Stick::A), "Button edge");
    test(inject(g, s, f).jump && !s.pressedOnce(Stick::A), "No key repeats");
    g.command(Command::Car);
    test(!inject(g, s, f).jump && !s.ready, "Changing vehicle cannot carry a button");
    f = centre();
    inject(g, s, f);
    f.axes[5] = 1.;
    test(inject(g, s, f).move == 1., "Full throttle");
    f.buttons = 1u << Stick::B;
    test(inject(g, s, f).move == -1., "Reverse gate");
    f.buttons = 0;
    Control overrideKey;
    overrideKey.move = -1.;
    test(inject(g, s, f, overrideKey).move == -1., "Keyboard wins");
    {
        Game filming = g;
        filming.wing = Game::Wing::Free;
        auto pad = s;
        auto flight = inject(filming, pad, f);
        test(!pad.ready && !flight.move, "car throttle carried to camera");
        auto neutral = centre();
        inject(filming, pad, neutral);
        neutral.axes[1] = -.9;
        flight = inject(filming, pad, neutral);
        test(pad.ready && flight.lift > .72 && !flight.move, "camera stick layout");
        filming.wing = Game::Wing::Tracking;
        test(!inject(filming, pad, neutral).lift && !pad.ready, "air stick carried to vehicle");
    }
    Game clone = g;
    run(g, inject(g, s, f), 240);
    Control key;
    key.move = 1.;
    run(clone, key, 240);
    test(std::abs(g.velocity - clone.velocity) < 1.e-10 && g.velocity > 4., "Same force model");
    double initial = g.velocity;
    f.axes[5] = -1.;
    f.axes[4] = -.45;
    run(g, inject(g, s, f), 90);
    f.axes[4] = 1.;
    run(clone, inject(clone, s, f), 90);
    test(initial > g.velocity && g.velocity > clone.velocity + .6, "Pressure-sensitive brake");
    std::cout << "From " << initial << " m/s, 0.75s partial braking " << g.velocity << " full "
              << clone.velocity << "\n";
    auto rc = PadFrame{};
    rc.size = 8;
    s.disconnect();
    s.signature = "rc_unit";
    s.sample(rc);
    s.absolute = true;
    s.bindAxis(Stick::Power);
    rc.axes[7] = .92;
    s.sample(rc);
    test(s.learn < 0 && s.axis[0].source == 7 && s.axis[0].sign == 1, "Learn channel");
    s.bindAxis(Stick::Pitch);
    rc.axes[0] = -.83;
    s.sample(rc);
    test(s.axis[2].source == 0 && s.axis[2].sign == -1 && s.axis[3].source == 3 && s.usable(), "Swap channels");
    rc.axes.fill(.04);
    rc.axes[7] = -.88;
    s.sample(rc);
    s.calibrate();
    s.calibrate();
    test(s.calibration == Stick::Invalid && s.axis[2].middle == 0., "Do not commit zero ranges");
    s.calibrate();
    rc.axes.fill(-.88);
    s.sample(rc);
    rc.axes.fill(.96);
    s.sample(rc);
    s.calibrate();
    test(s.calibration == Stick::Done && std::abs(s.axis[0].middle - .04) < 1.e-9 && s.axis[3].middle == .04,
         "Calibrated spans");
    s.enabled = true;
    std::stringstream cfg;
    s.write(cfg);
    Stick copy;
    test(copy.read(cfg) && copy.axis[2].source == 0 && copy.bound == "rc_unit" && !copy.enabled &&
             copy.absolute,
         "Config");
    std::stringstream corrupt("Stick1 10 30 0 empty 0 1 0 -1 1 0 1 0 -1 1 1 1 0 -1 1 2 1 0 -1 1");
    test(!copy.read(corrupt) && copy.absolute, "Duplicate binding rejected");
    g = Game();
    g.stage = 5;
    g.command(Command::Drone);
    g.drone.pos.y = 55.;
    g.quad.start(g.drone);
    g.quad.select(Quad::Angle, g.drone);
    rc.axes.fill(.04);
    inject(g, s, rc);
    test(!s.ready, "Match current throttle before taking control");
    rc.axes[7] = -.88 + g.quad.collective * 1.84;
    inject(g, s, rc);
    test(s.ready, "Smooth RC throttle handover");
    rc.axes[7] = -.88;
    u = inject(g, s, rc);
    test(s.ready && u.collective < 1.e-9 && u.collective >= 0., "Absolute throttle accepted");
    // This rig hovers around one quarter collective, so 27% now climbs.
    constexpr double below = .19;
    test(below < g.quad.spec().weight / (4. * g.quad.spec().peak), "X2 hover point");
    rc.axes[7] = -.88 + below * 1.84;
    run(g, inject(g, s, rc), 35);
    double slow = g.quad.rpm();
    test(std::abs(g.quad.collective - below) < 1.e-7 && g.quad.velocity.y < 0., "Below hover");
    g.quad.select(Quad::Rates, g.drone);
    rc.axes[7] = -.88 + .71 * 1.84;
    run(g, inject(g, s, rc), 42);
    test(std::abs(g.quad.collective - .71) < 1.e-7 && g.quad.rpm() > slow + 1200. && g.quad.velocity.y > 0.,
         "Above hover");
    std::cout << "Simulated motor rpm, 19% " << slow << " 71% " << g.quad.rpm() << "\n";
    g.quadMode(true);
    test(!inject(g, s, rc).lift && !s.ready, "No vertical impulse after height recovery");
    rc.axes.fill(.04);
    test(!inject(g, s, rc).lift && s.ready, "Centered on height hold");
    rc.axes[1] = std::numeric_limits<double>::quiet_NaN();
    s.sample(rc);
    test(!s.present() && !s.enabled && !s.ready, "Reject non-finite device input");
    g.mode = Mode::Ship;
    g.phase = Phase::Ascent;
    s.defaults();
    s.enabled = true;
    f = centre();
    inject(g, s, f);
    f.axes[1] = -1.;
    f.axes[3] = 1.;
    u = inject(g, s, f);
    test(u.move == 1. && u.tilt == 1., "Ship power, pull up");
    g.phase = Phase::Transit;
    test(!inject(g, s, f).lift, "Recenter on transit");
    inject(g, s, centre());
    f.axes[5] = .25;
    f.axes[0] = .7;
    u = inject(g, s, f);
    test(u.move > .58 && u.lift == 1. && u.strafe > .48, "Tunnel thrust");
    std::cout << "Neutral latch, analog channels, calibration, save and fallback pass\n";
}
