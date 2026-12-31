#include "Render.h"
#include "Dashboard.h"
#include "RearLens.h"

namespace tide {
namespace {
// Chassis coordinates measured on the shipped mirror glass. Round wings
// use the same sensor as the central pane, with a more convex mapping.
struct Fitting {
    V centre;
    double w, h;
    V wing;
    double width, height, tilt, curve;
};
const Fitting mounts[] = {{},
                          {},
                          {{.000, 1.208, -.216}, .208, .045, {1.013, 1.103, -.305}, .167, .065, 0., .86},
                          {{.000, 1.372, -.193}, .196, .043, {1.009, 1.179, -.457}, .108, .1, .134, 1.},
                          {{.000, 1.49, -.183}, .2, .041, {1.032, 1.271, -.278}, .15, .1, 0., .49},
                          {{.001, 1.921, -1.043}, .192, .043, {1.019, 1.62, -1.284}, .104, .101, .167, 1.},
                          {{-.001, 1.85, -.964}, .182, .041, {1.019, 1.552, -.94}, .098, .097, .135, 1.},
                          {{-.001, 1.254, -.079}, .204, .044, {.962, 1.114, -.129}, .111, .099, .152, 1.},
                          {{.001, 1.262, -.155}, .204, .044, {.962, 1.092, -.23}, .111, .098, .148, 1.}};
static_assert(std::size(mounts) == Game::coachCount);
} // namespace
void Render::Rear::capture(Render& r, const Game& g, const View& v) {
    bool fresh = !count;
    count = 0;
    if (!g.roadSeat() || g.phase != Phase::Ground || g.cycling() || v.exterior || g.sensing() ||
        r.eyeDepth > .035 || length(v.pos - g.driverEye()) > .31)
        return;
    double bank = g.roadBank + g.motion.roll;
    V back = -forward(g.car.yaw, g.roadPitch + g.motion.pitch), axle = right(g.car.yaw);
    V side = axle * cos(bank) + back.Cross(axle) * sin(bank), up = back.Cross(side);
    V base = g.car.pos + V{0., g.motion.heave, 0.};
    auto at = [&](V p) { return base + side * p.x + up * p.y + back * p.z; };
    auto panel = [&](V p, V x, double w, double h, float s, float round) {
        if (!v.visible(p, .5 * hypot(w, h)))
            return;
        const V dx = x * (w * .5), dy = up * (h * .5);
        // A conservative near/frustum test keeps partially visible mirrors,
        // while a glance down at the radio stops the entire extra draw.
        auto outside = [&](V n) { return (p - v.pos).Dot(n) < -std::abs(dx.Dot(n)) - std::abs(dy.Dot(n)); };
        if (outside(v.z * v.sx - v.x) || outside(v.z * v.sx + v.x) || outside(v.z * v.sy - v.y) ||
            outside(v.z * v.sy + v.y))
            return;
        panes[count++] = {p, dx, dy, s, round};
    };
    MotorSkin type = g.roadSkin();
    auto box = type.size();
    if (type.sealed() || g.coach < 2) {
        auto m = Dashboard::monitor(g);
        V p = g.driverEye() + side * m.p.x + up * m.p.y + back * m.p.z;
        panel(p, side, m.width, m.height, 0.f, .21f);
    } else {
        auto& a = mounts[g.coach];
        panel(at(a.centre), side, a.w, a.h, 0.f, .24f);
        if (a.width > 0.)
            for (float sign : {-1.f, 1.f}) {
                V p = a.wing;
                p.x *= sign;
                panel(at(p), unit(side + back * (sign * a.tilt)), a.width, a.height, sign, float(a.curve));
            }
    }
    if (!count)
        return;
    // One colour/depth pair (at most 504 KiB), no copies or CPU sampling.
    const int q = r.stats.quality;
    int w = q == 2 ? 448 : q ? 320 : 224;
    const int id = type.body();
    const double age = g.proper - time;
    double rate = q == 2 ? 24. : q ? 18. : 12.;
    if (!fresh && id == model && w == feed.w && age >= 0. && age < 1. / rate &&
        std::abs(g.earth - earth) < .17 && length(base - pos) < 3. && back.Dot(axis) > .99925)
        return;
    passing = Passing::sides(g);
    turning = g.motion.signals.side();
    model = id;
    pos = base;
    axis = back;
    time = g.proper;
    earth = g.earth;
    ++updates;
    View view = v;
    view.rear = true;
    view.pos = base + back * (RearLens::envelope(type).z + .15) + up * (std::clamp(box.y * .86, 1.17, 2.08));
    view.x = -side;
    view.z = unit(back - up * .131);
    view.y = view.x.Cross(view.z);
    view.sx = 1.575;
    view.sy = .50625;
    view.nx = hypot(1., view.sx);
    view.ny = hypot(1., view.sy);
    glActiveTexture(GL_TEXTURE0);
    feed.resize(w, w * 9 / 28);
    feed.bind();
    // A single horizon colour replaces the expensive cloud, reflection,
    // glare, and water passes. Use the same weather as the forward view.
    double light = smooth((r.groundLight.y + .152) / .425);
    V haze = V(.392, .622, .807) * (1. - .57 * r.weather.mist) + V(.279, .234, .151) * r.weather.mist;
    V sky = haze * light + V(.022, .039, .072) * (1. - light);
    glClearColor(float(sky.x), float(sky.y), float(sky.z), 1.);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glClearColor(0, 0, 0, 0);
    r.geometry(g, view, 0);
}

void Render::Rear::display(Render& r, const View& v) const {
    if (!count)
        return;
    glass.use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, feed.tex);
    glBindVertexArray(r.blank);
    glass.set("fov", float(v.sx), float(v.sy));
    glass.frame("camera", v.x, v.y, v.z);
    glass.set("passing", passing & 1 ? (turning == -1 ? 2.f : 1.f) : 0.f,
              passing & 2 ? (turning == 1 ? 2.f : 1.f) : 0.f);
    float panels[36]{};
    for (int i = 0; i < count; ++i) {
        auto& p = panes[i];
        float* row = panels + i * 12;
        for (V a : {p.centre - v.pos, p.dx, p.dy}) {
            row[0] = float(a.x);
            row[1] = float(a.y);
            row[2] = float(a.z);
            row += 4;
        }
        panels[i * 12 + 3] = p.direction;
        panels[i * 12 + 7] = p.radius;
        panels[i * 12 + 11] = float(length(p.dx) / length(p.dy));
    }
    glUniform4fv(glass.get("panes[0]"), count * 3, panels);
    glDrawArrays(GL_TRIANGLES, 0, count * 6);
    ++r.stats.calls;
}
} // namespace tide
