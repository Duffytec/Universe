#pragma once
#include "World.h"
#include <iosfwd>

namespace tide {
// No driver dependency on the simulation side. Standard frame follows
// the GLFW gamepad order. RC frames retain the transmitter's own order.
struct PadFrame {
    static constexpr int maxAxes = 16;
    std::array<double, maxAxes> axes{};
    int size = 0;
    unsigned buttons = 0;
    bool mapped = false;
    bool down(int code) const { return (buttons & (1u << code)) != 0; }
};
struct Stick {
    enum Channel { Power, Roll, Pitch, Yaw };
    enum Trim { Off, Capture, Done, Invalid };
    enum Button { A, B, X, Y, LB, RB, Back, Start, Home, L3, R3, North, East, South, West };
    static constexpr int count = 4;
    struct Axis {
        int source = 0, sign = 1;
        double middle = 0., low = -1., high = 1.;
    };
    std::array<Axis, count> axis{};
    std::array<double, count> value{};
    PadFrame device{};
    std::string label, signature, bound;
    int id = -1, learn = -1;
    int dead = 10, expo = 30;
    bool enabled = false, ready = false, absolute = false;
    Trim calibration = Off;
    unsigned pressed = 0, previous = 0;
    int lastMode = -1;
    std::array<double, PadFrame::maxAxes> start{}, bottom{}, top{};
    Stick() { defaults(); }
    void defaults();
    bool present() const { return device.size >= 4; }
    bool pressedOnce(int code) const { return (pressed & (1u << code)) != 0; }
    void disconnect();
    void sample(const PadFrame& frame);
    void bindAxis(int index);
    void calibrate();
    double shaped(double x) const;
    double trigger(bool right) const;
    bool usable() const;
    bool neutral(double centre = 0.) const;
    double pickUp(const Game&) const;
    int mode(const Game&) const;
    void block();
    bool latch(const Game&);
    void mix(Control&, const Game&) const;
    void write(std::ostream&) const;
    bool read(std::istream&);
    // Window-specific functions live in StickPanel.cpp.
    bool poll(bool cycle = false);
    void configure(int key);
};
} // namespace tide
