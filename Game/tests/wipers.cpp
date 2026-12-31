#include "Windscreen.h"
#include "Dashboard.h"
#include <iostream>
#include <stdexcept>
using namespace tide;
namespace {
void require(bool value) {
    if (!value)
        throw std::runtime_error("wiper regression");
}
double phase(double d) {
    const double e = std::sqrt(.5 * std::min(d, 1. - d));
    return (d < .5 ? e : 1. - e) * .5;
}
} // namespace
int main() {
    int cases = 0, swept = 0;
    double worst = 0.;
    for (double rate : {.32, 1.}) {
        Wipers blades;
        blades.advance(0., rate);
        const double span = blades.span;
        for (int i = 0; i < 1500; ++i) {
            double t = i / 1500.;
            blades.elapsed = t * span;
            double turn = blades.travel();
            require(turn >= 0. && turn <= 1.);
            worst = std::max(worst, std::abs(std::min(t, 1. - t) - phase(turn)));
            ++cases;
        }
        require(worst < 1.e-10);
        // Same number of complete strokes and position on the sweep at
        // a sustained 20, 60, 144 fps and after a single long time jump.
        Wipers jump;
        jump.advance(1651.1, rate);
        for (int hz : {20, 60, 144}) {
            Wipers real;
            for (int i = 0; i < 1651 * hz; ++i)
                real.advance(1. / hz, rate);
            real.advance(.1, rate);
            require(jump.serial == real.serial && std::abs(jump.elapsed - real.elapsed) < 1.e-7);
            require(std::abs(jump.travel() - real.travel()) < 1.e-7);
        }
        blades.elapsed = .25 * span;
        double before = blades.travel();
        blades.setting = Wipers::Off;
        blades.advance(0., rate);
        require(blades.running() && before == blades.travel());
        blades.advance(span, rate);
        require(!blades.running() && blades.travel() == 0.);
        blades.setting = Wipers::Fast;
        blades.advance(1. / 60., rate);
        require(blades.running() && blades.travel() < .01);
        blades.advance(8., rate);
        require(blades.running());
    }
    for (int i = 0; i < MotorSkin::Bike; ++i) {
        Game g;
        auto skin = MotorSkin{}.fitted(i, V(1.));
        g.coach = skin.model;
        g.traffic.fleet.current = skin;
        const auto m = Windscreen::fit(g);
        require(m.drop > 0. && m.drop < m.rise && m.base > m.run / m.rise * m.drop);
        double height = m.slant() * m.drop / m.rise + m.recess();
        double lateral = -m.centre - m.pivot(0);
        double distance = std::hypot(height, lateral);
        double angle = std::atan2(lateral, height);
        const double arm = m.reach(std::cos(angle));
        bool covered = angle > m.end() && angle < m.park() && distance > .2 * arm && distance < .996 * arm;
        if (!covered)
            std::cerr << "Model " << i << " glass " << height << " arm " << arm << " angle " << angle << "\n";
        swept += covered;
        // Trace all moving blades against the driver-view screens in
        // addition to checking the field of view through the glass.
        if (g.roadSkin().sealed() || g.coach < 2) {
            auto d = Dashboard::monitor(g);

            for (int j = 0; j <= 160; ++j) {
                double a = m.park() + (m.end() - m.park()) * j / 160.;
                double L = m.reach(cos(a));
                for (int i = 0; i < (m.single() ? 1 : 2); ++i)
                    for (double t = .2; t < 1.002; t += .005) {
                        double h = L * t * cos(a) - m.recess(), x = m.centre + m.pivot(i) + L * t * sin(a);
                        double up = h * m.rise / m.slant() - m.drop;
                        double z = m.base - h * m.run / m.slant();
                        if (z < .081)
                            continue;
                        double scale = -d.p.z / z;
                        if (std::abs(x * scale - d.p.x) < d.width * .5 + .022 &&
                            std::abs(up * scale - d.p.y) < d.height * .5 + .021) {
                            require(scale < 1.);
                        }
                    }
            }
        }
        // Verify windshield is attached to the vehicle incl. suspension.
        for (int j = -17; j <= 17; ++j) {
            g.car.yaw = j * .47;
            g.roadBank = j * .008;
            g.motion.roll = j * .004;
            g.roadPitch = j * .012;
            g.motion.pitch = j * .003;
            auto frame = Windscreen::at(g);
            V glass = {-.3, .12, .96};
            V p = frame.right * glass.x + frame.up * glass.y + frame.front * glass.z;
            require(length(frame.local(p) - glass) < 1.e-12);
            ++cases;
        }
    }
    require(swept == MotorSkin::Bike);
    std::cout << cases << " phases and transforms, " << swept << " driver horizons swept, error " << worst
              << "\n";
}
