#include "World.h"
#include <iostream>
#include <sstream>
#include <iomanip>
#include "ManualTurn.h"
using namespace tide;
#define REQUIRE(x)                                                                                             \
    do {                                                                                                       \
        if (!(x)) {                                                                                            \
            std::cerr << __LINE__ << " failed " << #x << "\n";                                                 \
            std::exit(1);                                                                                      \
        }                                                                                                      \
    } while (0)
namespace {
Game pad() {
    Game g;
    g.stage = 5;
    g.startLaunch();
    REQUIRE(g.powered() && !g.launch.guided && !g.launch.axes.classic);
    g.launch.setPower(1.);
    return g;
}
V momentum(const Ascent& l) {
    double span = (l.level ? 0. : 34.2 * l.kit.stack(0).length) + 16.4 * l.kit.stack(1).length + 6.7;
    double radius = 1.89 * l.stage().width, perp = span * span / 12. + .25 * radius * radius;
    return l.axes.q.turn(l.axes.omega * V(perp, perp, .5 * radius * radius));
}
} // namespace
int main() {
    // Compare the analytic draw parameter and contact time against the
    // existing universal-variable propagator, including open and radial cases.
    {
        double R = bodies[3].radiusKm;
        auto checkArc = [&](KeplerState p, bool impact) {
            CutoffArc path(p);
            REQUIRE(path.collision == impact);
            REQUIRE(length(path.point(0.) - p.r) == 0.);
            REQUIRE(path.seconds >= 0.);
            double last = -.001;
            for (int i = 0; i <= 48; i++) {
                double f = i / 48., t = path.elapsed(f);
                REQUIRE(t >= last);
                last = t;
                REQUIRE(length(path.point(f) - kepler(p, t, gravityKm(0)).r) < 1.e-5);
                REQUIRE(length(path.point(f)) >= R - 1.e-5);
            }
            if (impact)
                REQUIRE(std::abs(length(path.point(1.)) - R) < 1.e-5);
        };
        checkArc({{0., R, 0.}, groundSpin().Cross({0., R, 0.})}, true);
        for (double speed : {0., .001, .43, 4.25, 6.9, 7.5}) {
            checkArc({{0., R + 136., 0.}, {speed, .61, 0.}}, true);
            checkArc({{0., R + 136., 0.}, {speed, -.49, 0.}}, true);
        }
        checkArc({{0., R + 91., 0.}, {}}, true);
        checkArc({{0., R + 450., 0.}, {sqrt(gravityKm(0) / (R + 450.)), 0., 0.}}, false);
        checkArc({{0., R + 190., 0.}, {8.1, 0., .52}}, false);
        checkArc({{0., R + 340., 0.}, {12., -7., 0.}}, true);
        checkArc({{0., R + 410., 0.}, {11., 4., 0.}}, false);
        checkArc({{0., R + 220., 0.}, {0., -sqrt(2. * gravityKm(0) / (R + 220.)), 0.}}, true);
    }
    using Ax = Ascent::Axes;
    {
        // Same vectors for steering torque, net thrust and visible bells.
        for (int level : {0, 1})
            for (int variant = 0; variant < 3; ++variant) {
                Ascent s;
                s.kit.pick[3 + level] = variant;
                s.setup(22200.);
                if (level)
                    s.separate();
                s.selectHold(Ax::Off);
                s.running = true;
                s.setPower(1.);
                s.p.r = {0., 6671., 0.};
                s.p.v = {7.72, 0., 0.};
                Control c;
                c.bodyAxes = true;
                c.tilt = c.strafe = c.roll = 1.;
                s.integrate(c, 1. / 120., 22200.);
                V sum{}, mom{};
                for (int i = 0; i < s.stage().bells; ++i) {
                    V axis = s.nozzleAxis(i);
                    REQUIRE(std::abs(length(axis) - 1.) < 1.e-11);
                    REQUIRE(axis.z >= cos((level ? 5.8 : 6.3) * pi / 180.) - 1.e-10);
                    sum += axis;
                    mom -= s.kit.stagePort(level, i).Cross(axis);
                }
                REQUIRE(s.exhaustMean.x > .02 && s.exhaustMean.y > .02);
                REQUIRE(length(s.exhaustMean - sum / double(s.stage().bells)) < 1.e-10);
                REQUIRE(length(s.propulsiveAxis() - s.direction()) > .04);
                REQUIRE(s.stage().bells == 1 ? std::abs(mom.z) < 1.e-9 : mom.z < -.01);
                s.setPower(0.);
                s.integrate(c, 1. / 120., 22200.);
                REQUIRE(!length(s.vectoring) && length(s.propulsiveAxis() - s.direction()) < 1.e-10);
            }
        std::cout << "Nozzle mounts, gimbal cone, mass flow and zero-power recenter OK\n";
    }
    {
        Game g = pad();
        auto& l = g.launch;
        l.axes.locked = true;
        g.fireStage();
        REQUIRE(!l.running && !l.armed);
        l.axes.locked = false;
        g.fireStage();
        REQUIRE(l.running && l.rateOfFlow() > 2400.);
        for (int i = 0; i < 2400; i++)
            g.step({});
        Control input;
        input.bodyAxes = true;
        input.roll = .64;
        input.strafe = .19;
        input.tilt = -.56;
        for (int i = 0; i < 108; i++)
            g.step(input);
        REQUIRE(l.axes.active && l.pitch < 89. && l.axes.omega.z < -.12);
        l.axes.locked = true;
        g.fireStage();
        REQUIRE(l.level == 0);
        l.axes.gas = true;
        l.axes.fine = true;
        l.axes.reference = 2;
        g.step(input);
        auto path = std::filesystem::path("gimbal.tmp");
        Game restored;
        REQUIRE(g.save(path) && restored.load(path));
        auto& s = restored.launch;
        REQUIRE(s.axes.active && s.axes.gas && s.axes.locked && s.axes.fine && s.axes.reference == 2);
        REQUIRE(length(s.direction() - l.direction()) < 1.e-9);
        for (int i = 0; i < 600; i++) {
            g.step({});
            restored.step({});
        }
        REQUIRE(length(l.p.r - s.p.r) < 1.e-8);
        REQUIRE(length(l.axes.omega - s.axes.omega) < 1.e-9);
        auto before = l.axes.q;
        l.enableGuide(true);
        g.step({});
        REQUIRE(l.guided && l.axes.active);
        REQUIRE(length(before.turn({1., 0., 0.}) - l.axes.q.turn({1., 0., 0.})) < .005);
        REQUIRE(g.save(path) && restored.load(path) && restored.launch.guided);
        std::filesystem::remove(path);
        l.axes.locked = false;
        Control wind;
        wind.wait = true;
        for (int i = 0; i < 2500 && g.powered(); i++)
            g.step(wind);
        REQUIRE(g.phase == Phase::Space);
        auto e = elements(g.orbitState(), gravityKm(0));
        std::cout << "Trim after manual roll, Pe " << e.low - 6371. << " Ap " << e.high - 6371. << "\n";
        REQUIRE(e.closed && e.low > 6521.);
    }
    {
        Game g = pad();
        g.fireStage();
        Ascent& l = g.launch;
        l.p.r = {0., 6771., 0.};
        l.p.v = {7.6, 0., 0.};
        g.fireStage();
        l.setPower(0.);
        l.selectHold(Ax::Off);
        l.axes.q = l.attitude();
        l.axes.active = true;
        l.axes.omega = {-.12, .037, .58};
        auto initial = momentum(l);
        for (int i = 0; i < 2400; i++)
            g.step({});
        auto delta = length(momentum(l) - initial) / length(initial);
        std::cout << "Coast angular momentum drift " << delta << "\n";
        REQUIRE(delta < 1.e-10);
        REQUIRE(std::abs(l.axes.omega.z - .58) < 1.e-10 && l.rateOfFlow() == 0.);
        l.selectHold(Ax::Damping);
        l.axes.gas = true;
        double fuel = g.flight.propellant;
        for (int i = 0; i < 2400; i++)
            g.step({});
        REQUIRE(length(l.axes.omega) < 1.e-6);
        REQUIRE(l.axes.used > 0. && std::abs(fuel - l.axes.used - g.flight.propellant) < 1.e-6);
        for (int mode : {Ax::Prograde, Ax::Retrograde, Ax::Out, Ax::Horizontal, Ax::Normal}) {
            l.selectHold(mode);
            for (int k = 0; k < 4800; k++)
                g.step({});
            double cosine = l.direction().Dot(l.referenceDirection());
            std::cout << mode << " direction cosine " << cosine << "\n";
            REQUIRE(g.powered() && cosine > .999);
        }
        l.axes.locked = true;
        g.fireStage();
        REQUIRE(g.powered());
        l.axes.locked = false;
        auto w = l.axes.omega;
        g.fireStage();
        REQUIRE(g.phase == Phase::Space && length(g.flight.omega - w) < 1.e-9);
    }
    {
        // Identical inputs have different authority with and without thrust.
        Ascent s;
        s.setup(22200.);
        s.selectHold(Ax::Off);
        s.running = true;
        s.p.r = {0., 6671., 0.};
        s.p.v = {7.72, 0., 0.};
        Ascent coast = s, upper = s, heavy = s;
        upper.separate();
        coast.setPower(0.);
        Control turn;
        turn.bodyAxes = true;
        turn.tilt = -1.;
        for (int i = 0; i < 24; i++) {
            for (auto p : {&s, &coast, &upper, &heavy})
                p->integrate(turn, 1. / 120., p == &heavy ? 41700. : 22200.);
        }
        REQUIRE(std::abs(s.axes.omega.x) > 100. * std::abs(coast.axes.omega.x));
        REQUIRE(std::abs(heavy.axes.omega.x) < std::abs(s.axes.omega.x));
        REQUIRE(std::abs(upper.axes.omega.x) > std::abs(s.axes.omega.x));
        std::istringstream broken("GIMBAL 1 0 0 0 0 1 1 0 0 0 2 0 0 0 0");
        REQUIRE(!s.axes.load(broken));
    }
    for (int id = 1; id <= spaceports; ++id) {
        Game g = pad();
        if (id != g.selectedRange())
            REQUIRE(g.chooseRange(id));
        g.fireStage();
        auto& l = g.launch;
        l.axes.fine = true;
        for (int tick = 0; tick < 520 * 120 && g.powered(); tick++) {
            if (!l.level && l.fuel < 1.e-6) {
                REQUIRE(l.power() == 0. && l.throttle == 1.);
                g.fireStage();
                REQUIRE(l.level && l.power() == 1.);
            }
            Control c;
            c.bodyAxes = true;
            c.sprint = l.axes.fine;
            c.tilt = pitchDownAtTick(tick, id) ? -1. : 0.;
            g.step(c);
            if (l.level && l.cutoff() < 0.)
                break;
        }
        REQUIRE(g.powered() && !l.guided && !l.program && l.level && l.axes.active);
        l.setPower(0.);
        g.fireStage();
        auto e = elements(g.orbitState(), gravityKm(0));
        std::cout << l.port().code << " body axes keyboard " << e.low - 6371. << " x " << e.high - 6371.
                  << " km, " << l.age << " s, max Q " << l.maxQ << " Pa, " << l.fuel << " kg\n";
        REQUIRE(g.phase == Phase::Space && e.closed && e.low > 6661. && e.high < 6681.);
    }
}
