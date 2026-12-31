#pragma once
#include "Basis.h"

namespace tide {
// Instruments belong to the current view. Never resume a saved game in a
// magnified view, replay an export or take control away from the driver.
struct FieldKit {
    enum Channel { Off, Sweep, Cloud, Colour, LowLight, Depth };
    Channel mode = Off;
    int mount = 0;
    double zoom = 1., yaw = -.41, tilt = .34, distance = 17.;
    bool hold = false;
    uint64_t capture = 0, panorama = 0, click = 0, path = 0;
    bool trueColour = false, bumper = false, rotary = false;
    void park() {
        *this = {};
        mode = Colour;
        mount = 2;
        bumper = true;
    }
    double pointerX = -1., pointerY = -1.;
    void sample(uint64_t id, double x = -1., double y = -1.) {
        click = id;
        pointerX = x;
        pointerY = y;
    }
    void centreTrail(double altitude) {
        yaw = -.43;
        tilt = mount == 3 ? 1.18 : .72;
        distance = std::clamp(altitude * 1.85, 46., 380.);
    }
    void trail(uint64_t id, int lens, double altitude = 0.) {
        *this = {};
        mode = Cloud;
        mount = lens;
        path = id;
        centreTrail(altitude);
    }
    void spin(uint64_t id) {
        const bool rgb = trueColour;
        trail(id, 1);
        rotary = true;
        trueColour = rgb;
        tilt = .824;
        distance = 33.;
    }
    void survey(uint64_t id) {
        *this = {};
        mode = Cloud;
        mount = 1;
        hold = true;
        panorama = id;
        tilt = .83;
        distance = 36.;
    }
    void live() {
        if (panorama) {
            yaw = -.41;
            tilt = .34;
            distance = 17.;
        }
        hold = false;
        click = capture = panorama = 0;
    }
    bool lidar() const { return mode == Sweep || mode == Cloud; }
    void close() { *this = {}; }
    void cycle(bool scan) {
        path = 0;
        rotary = false;
        trueColour = false;
        if (scan)
            bumper = false;
        if (scan)
            mode = mode == Cloud ? Off : mode == Sweep ? Cloud : Sweep;
        else
            mode = mode == Depth ? Off : mode == LowLight ? Depth : mode == Colour ? LowLight : Colour;
        live();
        if (mode == Off)
            close();
    }
    void magnify(double steps) {
        if (mode == Cloud)
            distance = std::clamp(distance * exp(-.127 * steps), 2., path ? 380. : 188.);
        else
            zoom = std::clamp(zoom * exp(.143 * steps), .75, 8.);
    }
    void turn(double dx, double dy) {
        yaw = wrap(yaw + dx);
        tilt = std::clamp(tilt + dy, -1.45, 1.53);
    }
};
} // namespace tide
