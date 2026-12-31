#include "Stick.h"
#include <istream>
#include <ostream>
#include <iomanip>
namespace tide {
void Stick::defaults() {
    axis = {Axis{1, -1}, Axis{2, 1}, Axis{3, -1}, Axis{0, 1}};
    dead = 10;
    expo = 30;
    absolute = false;
    bound.clear();
    calibration = Off;
    learn = -1;
    block();
}
void Stick::block() {
    ready = false;
    pressed = 0;
    previous = device.buttons;
    lastMode = -1;
}
void Stick::disconnect() {
    device = {};
    value = {};
    enabled = false;
    id = -1;
    label.clear();
    signature.clear();
    learn = -1;
    calibration = Off;
    block();
}
double Stick::shaped(double input) const {
    double dz = dead * .01;
    double y = saturate((std::abs(input) - dz) / (1. - dz));
    return std::copysign(y + expo * .01 * (y * y * y - y), input);
}
double Stick::trigger(bool right) const {
    return device.mapped ? saturate((device.axes[right ? 5 : 4] + 1. - .064) / 1.936) : 0.;
}
bool Stick::usable() const {
    if (!present())
        return false;
    unsigned channels = 0;
    for (const auto& a : axis) {
        if (a.source < 0 || a.source >= device.size || a.high - a.middle < .15 || a.middle - a.low < .15 ||
            (channels & (1u << a.source)))
            return false;
        channels |= 1u << a.source;
    }
    return true;
}
int Stick::mode(const Game& g) const {
    int m = (int(g.flyingCamera() ? Mode::Drone : g.mode) * 20 + int(g.phase)) * 4;
    if (!absolute)
        return m;
    if ((g.mode == Mode::Drone || g.flyingCamera()) && g.quad.mode == Quad::Height)
        ++m;
    if (g.mode == Mode::Ship && (g.autoNav || g.flight.plan.armed || (g.powered() && g.launch.guided) ||
                                 (g.onThrusters() && g.luna.program == Lander::Guide)))
        m += 2;
    return m;
}
double Stick::pickUp(const Game& g) const {
    if (!absolute)
        return .5;
    if ((g.mode == Mode::Drone || g.flyingCamera()))
        return g.quad.mode == Quad::Height ? .5 : g.quad.collective;
    if (g.mode == Mode::Ship) {
        if (g.entering() || g.transit())
            return .5;
        if (g.powered())
            return g.launch.throttle;
        if (g.onThrusters())
            return g.luna.throttle;
        if (g.phase == Phase::Space)
            return g.flight.throttle;
    }
    return 0.;
}
bool Stick::neutral(double centre) const {
    return usable() && value[Roll] == 0. && value[Pitch] == 0. && value[Yaw] == 0. &&
           (absolute ? std::abs(.5 * (1. + value[Power]) - centre) < .028 : value[Power] == 0.) &&
           trigger(false) < .01 && trigger(true) < .01 && !device.buttons;
}
void Stick::bindAxis(int index) {
    if (!present())
        return;
    learn = learn == index ? -1 : index;
    calibration = Off;
    start = device.axes;
    block();
}
void Stick::calibrate() {
    if (!present())
        return;
    learn = -1;
    block();
    if (calibration != Capture) {
        start = bottom = top = device.axes;
        calibration = Capture;
        return;
    }
    auto next = axis;
    for (int i = 0; i < count; ++i) {
        auto& a = next[i];
        int j = a.source;
        if (j >= device.size) {
            calibration = Invalid;
            return;
        }
        a.low = bottom[j];
        a.high = top[j];
        a.middle = absolute && i == Power ? .5 * (a.low + a.high) : start[j];
        if (a.middle - a.low < .15 || a.high - a.middle < .15) {
            calibration = Invalid;
            return;
        }
    }
    axis = next;
    bound = signature;
    calibration = Done;
}
void Stick::sample(const PadFrame& frame) {
    device = frame;
    device.size = std::clamp(device.size, 0, PadFrame::maxAxes);
    if (!present() || (device.mapped && device.size < 6))
        return disconnect();
    for (int j = 0; j < device.size; ++j) {
        auto& x = device.axes[j];
        if (!std::isfinite(x))
            return disconnect();
        x = std::clamp(x, -1., 1.);
    }
    pressed = device.buttons & ~previous;
    previous = device.buttons;
    if (calibration == Capture)
        for (int i = 0; i < device.size; ++i) {
            bottom[i] = std::min(bottom[i], device.axes[i]);
            top[i] = std::max(top[i], device.axes[i]);
        }
    if (learn >= 0) {
        double swing = .56;
        int chosen = -1;
        for (int j = 0; j < (device.mapped ? 4 : device.size); ++j) {
            double amt = std::abs(device.axes[j] - start[j]);
            if (amt > swing) {
                swing = amt;
                chosen = j;
            }
        }
        if (chosen >= 0) {
            // A source is assigned only once. Swap with the previous binding.
            for (int i = 0; i < count; ++i)
                if (i != learn && axis[i].source == chosen)
                    std::swap(axis[i], axis[learn]);
            if (axis[learn].source != chosen)
                axis[learn] = Axis{chosen, 1};
            axis[learn].sign = device.axes[chosen] > start[chosen] ? 1 : -1;
            bound = signature;
            learn = -1;
            block();
        }
    }
    for (int i = 0; i < count; ++i) {
        auto a = axis[i];
        double raw = device.axes[a.source] - a.middle;
        double norm = std::clamp(raw / (raw < 0. ? a.middle - a.low : a.high - a.middle), -1., 1.) * a.sign;
        value[i] = i == Power && absolute ? norm : shaped(norm);
    }
}
bool Stick::latch(const Game& g) {
    // An opened menu, new flight phase or reconnect must never apply a
    // deflected stick. Match absolute throttle to the current thrust,
    // or centre it when the same axis commands vertical speed.
    if (!enabled || !usable() || learn >= 0 || calibration == Capture) {
        block();
        return false;
    }
    int m = mode(g);
    if (lastMode != m) {
        block();
        lastMode = m;
    }
    if (!ready && neutral(pickUp(g)))
        ready = true;
    return ready;
}
void Stick::mix(Control& c, const Game& g) const {
    if (!enabled || !ready || lastMode != mode(g) || !usable())
        return;
    auto set = [](double& dst, double v) {
        if (!dst)
            dst = v;
    };
    auto down = [&](int key) { return device.mapped && device.down(key); };
    double power = value[Power], roll = value[Roll], pitch = value[Pitch], yaw = value[Yaw];
    if (g.mode == Mode::Foot) {
        if (!device.mapped)
            return;
        set(c.move, power);
        set(c.strafe, yaw);
        c.sprint |= down(LB) || down(L3);
        c.jump |= down(A);
        set(c.lift, double(down(A)) - down(B));
        return;
    }
    if ((g.mode == Mode::Drone || g.flyingCamera())) {
        set(c.move, pitch);
        set(c.strafe, roll);
        set(c.turn, yaw);
        if (absolute && g.quad.mode != Quad::Height && !c.lift)
            c.collective = .5 * (power + 1.);
        else
            set(c.lift, absolute ? shaped(power) : power);
        c.sprint |= down(LB);
        return;
    }
    if (g.mode == Mode::Car || g.sailing()) {
        set(c.strafe, device.mapped ? yaw : roll);
        if (device.mapped) {
            set(c.move, (down(B) ? -1. : 1.) * trigger(true));
            c.brake = trigger(false);
            c.handbrake |= g.roadSeat() && !g.cycling() && down(RB);
            c.jump |= down(A);
            c.sprint |= down(LB);
        } else
            set(c.move, absolute ? .5 * (power + 1.) : power);
        return;
    }
    if (g.freeLook)
        return;
    if (g.transit()) {
        set(c.move, trigger(true) - trigger(false));
        set(c.lift, absolute ? shaped(power) : power);
        set(c.strafe, yaw);
        set(c.turn, roll);
        set(c.tilt, -pitch);
        set(c.roll, double(down(RB)) - down(LB));
        return;
    }
    c.sprint |= down(LB);
    if (g.deep() && down(RB))
        set(c.lift, -1.);
    auto side = trigger(true) - trigger(false);
    if (g.entering()) {
        set(c.strafe, roll);
        set(c.tilt, -pitch);
        return;
    }
    if (g.onThrusters()) {
        c.jump |= down(A);
        set(c.strafe, roll);
        set(c.tilt, -pitch);
        set(c.turn, yaw);
    } else if (g.powered()) {
        set(c.tilt, -pitch);
        set(c.turn, roll);
        set(c.roll, yaw);
        c.bodyAxes = true;
    } else {
        set(c.tilt, -pitch);
        set(c.turn, roll);
        set(c.roll, yaw);
        if (g.deep() || g.phase == Phase::Space)
            c.jump |= down(B);
    }
    if (absolute && !g.deep()) {
        // For a non-centring throttle the target is absolute, while the
        // vehicle still limits lever speed and stages remain discrete.
        double wanted = .5 * (power + 1.);
        double current = g.onThrusters() ? g.luna.throttle
                         : g.powered()   ? g.launch.throttle
                                         : g.flight.throttle;
        if (!g.autoNav && !g.flight.plan.armed && !(g.powered() && g.launch.guided) &&
            !(g.onThrusters() && g.luna.program == Lander::Guide) && std::abs(current - wanted) > .006)
            set(c.move, std::clamp((wanted - current) * 9., -1., 1.));
    } else
        set(c.move, absolute ? .5 * (1. + power) : power);
    if (device.mapped && !g.transit())
        set(c.move, side);
}
void Stick::write(std::ostream& f) const {
    f << std::setprecision(17) << "Stick1 " << dead << ' ' << expo << ' ' << absolute << ' '
      << std::quoted(bound);
    for (auto& a : axis)
        f << ' ' << a.source << ' ' << a.sign << ' ' << a.middle << ' ' << a.low << ' ' << a.high;
    f << '\n';
}
bool Stick::read(std::istream& f) {
    Stick trial;
    std::string header;
    if (!(f >> header >> trial.dead >> trial.expo >> trial.absolute >> std::quoted(trial.bound)) ||
        header != "Stick1" || trial.dead < 0 || trial.dead > 30 || trial.expo < 0 || trial.expo > 90 ||
        trial.bound.size() > 96)
        return false;
    trial.device.size = PadFrame::maxAxes;
    for (auto& a : trial.axis)
        if (!(f >> a.source >> a.sign >> a.middle >> a.low >> a.high) || !(a.sign == 1 || a.sign == -1) ||
            !(a.low >= -1. && a.high <= 1. && a.low + .15 <= a.middle && a.middle + .15 <= a.high))
            return false;
    if (!trial.usable())
        return false;
    trial.device = {};
    *this = std::move(trial);
    return true;
}
} // namespace tide
