#include "Palette.h"
#include <cstdio>

namespace tide {
namespace {
using namespace palette;
constexpr double day = 86400.;
template <class... A> std::string fmt(const char* f, A... a) {
    char tmp[136];
    std::snprintf(tmp, sizeof tmp, f, a...);
    return tmp;
}
std::string distanceText(double d) {
    if (d > au * .12)
        return fmt("%.4f AU", d / au);
    if (d > 1.e6)
        return fmt("%.2f 万 km", d / 10000.);
    return fmt("%.0f km", d);
}
std::string periodText(double dt) {
    if (dt > 1000. * day)
        return fmt("%.2f 年", dt / (365.256 * day));
    if (dt > 3. * day)
        return fmt("%.2f 天", dt / day);
    return fmt("%.2f 小时", dt / 3600.);
}
std::string lightTime(double s) {
    if (s > 3600.)
        return fmt("%d h  %02d min", int(s / 3600.), int(s / 60.) % 60);
    if (s > 60.)
        return fmt("%d min  %02d s", int(s / 60.), int(s) % 60);
    return fmt(s < .1 ? "%.3f s" : "%.2f s", s);
}
using Tint = Hud::Color;
using Rect = SkyInk::Rect;
constexpr Tint planetHue[] = {{1.f, .78f, .39f, 1.f},
                              {.94f, .76f, .65f, 1.f},
                              {1.f, .85f, .5f, 1.f},
                              {.44f, .77f, 1.f, 1.f},
                              {1.f, .492f, .273f, 1.f},
                              {1.f, .78f, .61f, 1.f},
                              {.928f, .84f, .68f, 1.f},
                              {.49f, .975f, .98f, 1.f},
                              {.37f, .64f, 1.f, 1.f},
                              violet,
                              ice,
                              amber,
                              {.82f, .33f, .184f, 1.f},
                              {.86f, .89f, .93f, 1.f}};
} // namespace
using namespace palette;
double Display::chartTimeOffset(const Game& g) const {
    double span = lunar             ? bodies[moonId].periodDays
                  : g.system        ? bodies[home(g.system)].periodDays
                  : orbitScale == 2 ? 365.256 * 10.
                                    : 365.256;
    // Resolve hours near the present and years near the end of the rail.
    return span * day * epochFraction * epochFraction;
}
void Hud::mapLink(double x, double y, double w, const std::string& s, int action, bool on) {
    bool over = hotspot(x, y - 18., w, 36., action);
    if (over)
        tile(x, y - 18., w, 36., fade(ice, .14));
    if (on || over)
        tile(x + 4., y + 17., w - 8., on ? 2.6 : 1.35, on ? ice : white);
    label(s, x + w * .5, y - .5, std::min(15.7, (w - 10.) / std::max(.1, measure(s, 1))),
          on     ? ice
          : over ? white
                 : fade(white, .9),
          .5);
}
void Hud::drawOrrery(const Game& g, const Display& u) {
    int layout = u.solarChart(g) ? u.orbitScale : 0;
    int chartId = u.lunar ? 3 : g.system;
    double ahead = u.chartTimeOffset(g);
    double epoch = g.earth + ahead;
    bool future = ahead > 0.;
    int primary = central(g.system);
    int count = g.system || u.lunar ? 2 : 9;
    auto bodyAt = [&](int j) { return u.lunar ? (j == 0 ? 3 : moonId) : primary + j; };
    int focus = u.shownBody(g), selected = u.lunar ? int(focus == moonId) : focus - primary;
    bool portal = u.solarChart(g) && u.gatePlot && focus == 6;
    int rendered = layout == 1 ? 5 : count;
    double pane = width - 296., cx = pane * .509, cy = (height - 74.) * .5;
    double size = std::min((height - 116.) * .592, (pane - 42.) * .486) * u.zoom;
    // Tilted views have more horizontal room. Expand the overview only,
    // preserving the two linear AU scales and every physical position.
    if (!g.system && !u.lunar && !layout)
        size =
            std::min((pane - 104.) * .475, (height - 209.) * .468 / std::max(.42, std::abs(sin(u.incline)))) *
            u.zoom;
    double reference = g.system ? length(positionOf(home(g.system), epoch)) : 1.;
    const bool observing = g.system == 1 && focus == 9;
    if (g.system == 1) {
        double span = std::max(reference, length(g.positionKm()));
        if (observing)
            span = std::max(span, g.orbitTarget());
        size *= reference / span;
    }
    V centre = {}, earthKm = u.lunar ? positionOf(3, epoch) : V{};
    auto scaleDistance = [&](V q) {
        if (u.lunar)
            return (q - earthKm) * (.84 / 400000.);
        if (g.system)
            return q * (.731 / reference);
        if (layout)
            return q / ((layout == 1 ? 2. : 31.) * au);
        constexpr double axes[] = {0., .387, .723, 1., 1.524, 5.203, 9.54, 19.19, 30.07, 40.};
        constexpr double radii[] = {0., .211, .318, .436, .55, .665, .783, .893, 1., 1.09};
        double d = length(q) / au;
        if (d < 1.e-12)
            return V{};
        int k = 1;
        while (k < 9 && d > axes[k])
            ++k;
        double t = (d - axes[k - 1]) / (axes[k] - axes[k - 1]);
        return q * ((radii[k - 1] + t * (radii[k] - radii[k - 1])) / (d * au));
    };
    V right(cos(u.angle), 0., sin(u.angle)),
        down(-sin(u.angle) * sin(u.incline), cos(u.incline), cos(u.angle) * sin(u.incline)),
        toward = right.Cross(down);
    auto project = [&](V world) {
        V p = world - centre;
        return V(cx + p.Dot(right) * size, cy + p.Dot(down) * size, 0.);
    };
    auto onScreen = [&](V a) { return a.x > 10. && a.x < pane - 6. && a.y > 6. && a.y < height - 105.; };
    if (tracks.epoch != epoch || tracks.system != chartId || tracks.scale != layout) {
        tracks.echoSamples = 0;
        tracks.epoch = epoch;
        tracks.system = chartId;
        tracks.scale = layout;
        for (int j = 0; j < count; ++j) {
            int body = bodyAt(j);
            tracks.points[j] = scaleDistance(positionOf(body, epoch));
            if (j == 0 || j >= rendered)
                continue;
            auto& path = tracks.path[j - 1];
            for (int i = 0; i < pathSteps; ++i) {
                double phase = i / double(pathSteps);
                path[i] = u.lunar
                              ? moonOffset(epoch + bodies[moonId].periodDays * day * phase) * (.84 / 400000.)
                              : scaleDistance(positionOf(body, epoch, phase * 2 * pi));
            }
            path.back() =
                u.lunar ? moonOffset(epoch + bodies[moonId].periodDays * day) * (.84 / 400000.) : path[0];
        }
    }
    if (u.zoom > 1.08)
        centre = tracks.points[selected < rendered ? selected : 0] * smooth((u.zoom - 1.08) / .89);
    constexpr double radius[] = {23.4, 4.5, 6.8, 8.7, 5.6, 14.7, 12.6, 9.5, 9.1, 65., 18., 51., 17., 13.4};
    std::array<V, 9> screen{};
    std::array<double, 9> extent{};
    std::array<float, 36> markers{};
    for (int j = 0; j < rendered; ++j) {
        int body = bodyAt(j);
        auto q = tracks.points[j];
        V pos = project(q);
        screen[j] = pos;
        double r = u.lunar && !j ? 40. : radius[body];
        if (layout == 2)
            r *= j <= 4 ? .14 + .86 * smooth((u.zoom - 1.) / 18.) : .68 + .32 * smooth((u.zoom - 1.) / 2.);
        r *= std::clamp(sqrt(u.zoom), .7, 1.51);
        if (body == 9) {
            // Keep the stylised disk clear of even the innermost selectable orbit.
            double closest = length(g.positionKm()) / massKm;
            if (observing)
                closest = std::min(closest, rings[g.drive.ring]);
            double scale = std::clamp(closest / 5.9, .45, 1.);
            r = std::max(8., std::min(76., scale * size * .731 * 2. * massKm / reference));
        }
        int k = j * 4;
        markers[k] = float(pos.x);
        markers[k + 1] = float(pos.y);
        markers[k + 2] = float(r);
        markers[k + 3] = float(q.Dot(toward));
        extent[j] = r * (body == 6 ? 1.98 : body == 9 ? 1.35 : 1.);
    }
    if (u.solarChart(g)) {
        // At conjunction or high inclination shrink the icons together,
        // never their orbital radius. Tiny discs keep a separate label.
        for (int i = 0; i < rendered; ++i)
            for (int j = i + 1; j < rendered; ++j) {
                double distance = length(screen[i] - screen[j]);
                double sum = extent[i] + extent[j];
                if (distance >= sum + 6.)
                    continue;
                double f = std::max(0., (distance - 5.) / sum);
                for (int k : {i, j}) {
                    double old = markers[k * 4 + 2];
                    double r = std::min(old, std::max(old * f, k == 0 ? 6. : k == selected ? 4.75 : 2.78));
                    extent[k] *= r / old;
                    markers[k * 4 + 2] = float(r);
                }
            }
    }
    // The right-hand portrait samples the actual planet textures in the
    // same full-screen pass. Off-camera planets never instantiate a scene.
    double fx = width - 151., fy = height * .301;
    double portrait = portal                      ? 118. * bodies[6].radiusKm / 463000.
                      : focus == 9                ? 48.
                      : focus == 6                ? 53.
                      : focus == 0 || focus == 11 ? 62.
                                                  : 79.;
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(engine->blank);
    chart.use();
    engine->planets.earth(chart, g.earth);
    chart.set("layer", 2);
    chart.set("pane", float(width));
    chart.set("screen", float(width), float(height));
    chart.set("centre", float(cx), float(cy));
    chart.set("targetScreen", V(fx, fy, portrait));
    chart.set("time", float(fmod(g.proper + u.uiTime, 8192.)));
    chart.set("diskPhase", float(fmod(epoch / 65536., 1.)));
    chart.set("selected", focus);
    chart.set("site", g.site());
    chart.set("systemId", chartId);
    chart.frame("basis", right, -down, -toward);
    chart.set("bodyCount", rendered);
    glUniform4fv(chart.get("place[0]"), 9, markers.data());
    engine->bindChartSky();
    sample(5, engine->tex[4]);
    sample(6, engine->tex[5]);
    sample(7, engine->elevation[0]);
    sample(8, engine->atlas);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    auto covered = [&](V p) {
        for (int j = 0; j < rendered; ++j) {
            double r = extent[j] + 2.;
            if ((screen[j] - p).GetSquaredLength() < r * r)
                return true;
        }
        return false;
    };
    // Keep visible segments in virtual pixels and pick against the same
    // gaps, projection and body occlusion used for drawing.
    auto& ink = u.ink;
    ink.begin({14., 64., pane - 27., height - 200.}, (rendered - 1) * pathSteps);
    for (int j = 1; j < rendered; ++j) {
        V last;
        bool was = false;
        for (int i = 0; i <= pathSteps; ++i) {
            V p = project(tracks.path[j - 1][i]);
            bool visible = onScreen(p) && !covered(p);
            if (was && visible)
                ink.lines.push_back(
                    {float(last.x), float(last.y), float(p.x), float(p.y), uint16_t(i), uint16_t(bodyAt(j))});
            was = visible;
            last = p;
        }
    }
    int hover = u.drag ? -1 : ink.orbitAt(width * u.pointerX, height * u.pointerY);
    for (int j = 0; j < rendered; ++j) {
        auto p = screen[j];
        double r = extent[j] + (j == selected ? 13. : 7.);
        ink.occupy({p.x - r, p.y - r, 2. * r, 2. * r});
        if (std::abs(p.x - width * u.pointerX) < r && std::abs(p.y - height * u.pointerY) < r)
            hover = bodyAt(j);
    }
    // Trace age increases along the ephemeris. Direction arrows
    // distinguish travel from the dashed bearing to the target.
    for (const auto& segment : ink.lines) {
        int body = segment.body, i = segment.step;
        bool current = body == focus, hot = body == hover;
        double phase = double(i) / pathSteps;
        double tail = phase * phase * phase * phase;
        V a(segment.x, segment.y, 0.), b(segment.u, segment.v, 0.);
        auto tint = current ? ice : hot ? white : planetHue[body];
        if (current || hot || tail > .778)
            glowLine(a, b,
                     current ? 1.76
                     : hot   ? 1.54
                             : 1.3,
                     fade(tint, (current ? .58
                                 : hot   ? .47
                                         : .302) +
                                    tail * .42));
        else
            line(a.x, a.y, b.x, b.y, 1.06, fade(Tint{.451f, .656f, .766f, 1.f}, .262 + .34 * tail));
        if ((current || hot) && length(b - a) > 1.4) {
            V v = unit(b - a), across(-v.y, v.x, 0.);
            if (i % 60 == 29) {
                for (int s : {-1, 1}) {
                    V tip = b + v * 2., fin = b - v * 4. + across * (s * 3.2);
                    line(fin.x, fin.y, tip.x, tip.y, 1.45, fade(tint, .94));
                }
            } else if (i % 15 == 0) {
                V p = b + across * 3.7;
                line(p.x, p.y, b.x, b.y, 1., fade(tint, .69));
            }
        }
    }
    // Bearings are anchored to the live observer. Time preview moves
    // celestial objects only, never the player or either mission clock.
    V site = g.positionKm(), destination = portal ? saturnMouth(epoch) : positionOf(focus, epoch);
    // In the Earth-Moon view the slider is in the geocentric frame.
    // Do not include Earth's heliocentric displacement in a lunar range.
    if (u.lunar && future)
        site += earthKm - positionOf(3, g.earth);
    double d = length(destination - site);
    V start = project(scaleDistance(site));
    V end = project(scaleDistance(destination));
    if (observing) {
        // Plot the requested areal radius in the same linear coordinates as
        // the planet. Six M is the innermost stable circular orbit.
        auto ring = [&](double radius, Tint hue, bool highlight) {
            bool ready = false;
            V prev;
            for (int j = 0; j <= pathSteps; ++j) {
                double t = 2. * pi * j / pathSteps;
                V point = project(scaleDistance(V(cos(t), 0., -sin(t)) * radius));
                bool show = onScreen(point) && !covered(point);
                if (ready && show && (highlight ? j % 5 != 0 : j % 3 == 1)) {
                    line(prev.x, prev.y, point.x, point.y, highlight ? 1.68 : 1.12,
                         fade(hue, highlight ? .91 : .64));
                }
                ready = show;
                prev = point;
            }
        };
        if (fabs(rings[g.drive.ring] - stableOrbit) > .13)
            ring(stableOrbit * massKm, amber, false);
        ring(g.orbitTarget(), rings[g.drive.ring] < stableOrbit ? amber : violet, true);
    }
    const bool coast = g.deep() && g.system == 1 && !future && length(site - positionOf(10, epoch)) >= 2.e6;
    if (coast) {
        // The chart is inertial. Compute the force-free prediction once,
        // keeping unprojected samples for subsequent pans and zooms.
        auto& path = tracks.path[1];
        if (tracks.echoSamples < 1 || length(site - tracks.echoStart) > .001 ||
            length(g.cruiseVector - tracks.echoVelocity) > 1.e-7) {
            V p = tracks.echoStart = site, v = tracks.echoVelocity = g.cruiseVector;
            double m = length(p) / massKm;
            double limit = kerrPeriod(m) / kerrClock(m);
            double elapsed = 0.;
            tracks.echoSamples = 0;
            for (int j = 0; j <= pathSteps; ++j) {
                path[tracks.echoSamples++] = scaleDistance(p);
                EchoObserver o(p);
                if (o.radius <= minOrbit || o.radius >= maxOrbit || elapsed > limit * .9999)
                    break;
                double dt =
                    std::min({limit / pathSteps, limit - elapsed,
                              1.92 * o.maxStep(v) / std::max(.1, length(o.stationary(v)) / lightSpeed)});
                auto next = o.coast(v, dt);
                elapsed += dt;
                p = next.p;
                v = next.v;
            }
        }
        V prev;
        bool ready = false;
        for (int j = 0; j < tracks.echoSamples; j++) {
            V pt = project(path[j]);
            bool show = onScreen(pt) && !covered(pt);
            if (ready && show)
                glowLine(prev, pt, 1.52, fade(ice, 1. - j * .75 / tracks.echoSamples));
            prev = pt;
            ready = show;
        }
    }
    if (!observing && onScreen(start) && onScreen(end) && length(end - start) > 56.) {
        V axis = unit(end - start);
        double l = length(end - start) - extent[selected] - 12.;
        for (double i = 12.; i + 6. < l; i += 13.) {
            V a = start + axis * i, b = start + axis * (i + 5.);
            if (!covered(a) && !covered(b))
                line(a.x, a.y, b.x, b.y, 1.34, fade(amber, .81));
        }
    }
    const bool shipVisible = (g.deep() || future) && onScreen(start) && (g.system == 1 || !covered(start));
    if (shipVisible)
        ink.occupy({start.x - 14., start.y - 14., 28., 28.});
    if (g.system == 1)
        ink.occupy({14., 64., 182., 97.});
    if (layout || u.lunar)
        ink.occupy({14., 64., 142., 46.});
    auto caption = [&](V a, double r, const std::string& name, double font, Tint c, int code) {
        Rect b = ink.caption(a.x, a.y, r, measure(name, font) + 14., cx, cy);
        if (b.w == 0.)
            return;
        bool hot = hotspot(b.x, b.y, b.w, b.h, code) && code;
        if (hot)
            c = white;
        V edge(std::clamp(a.x, b.x, b.x + b.w), std::clamp(a.y, b.y, b.y + b.h), 0.);
        double gap = length(edge - a) - r;
        if (gap > 16.) {
            auto p = a + unit(edge - a) * (r + 4.);
            line(p.x, p.y, edge.x, edge.y, 1., fade(c, .53));
        }
        // A local contrast falloff keeps the thin paths visible on either
        // side of the glyphs, with no rectangular name plates.
        double x = b.cx(), y = b.cy();
        haze(x, y, b.w * .741, 18., hot ? .89 : .72);
        label(name, x, y, font, c, .5);
    };
    if (shipVisible)
        caption(start, 10., future ? "出发点" : "飞船", 14.4, amber, 0);
    if (u.solarChart(g) && layout != 1) {
        auto p = project(scaleDistance(saturnMouth(epoch)));
        if (onScreen(p)) {
            double dx = p.x < cx ? -1. : 1., dy = p.y < cy ? -1. : 1.;
            V a;
            Rect tag{};
            bool fit = false;
            for (double offset : {1., 1.43, 1.92, 2.46}) {
                for (int k = 0; k < 4; ++k) {
                    double sx = (k & 1 ? -1. : 1.) * dx, sy = (k & 2 ? -1. : 1.) * dy;
                    a = p + V(sx * 51. * offset, sy * 48. * offset, 0.);
                    tag = {a.x + (sx < 0. ? -92. : -13.), a.y - 14., 105., 28.};
                    if (!ink.clear(tag, 3.))
                        continue;
                    dx = sx;
                    fit = true;
                    break;
                }
                if (fit)
                    break;
            }
            if (fit)
                ink.occupy(tag);
            else {
                tag = ink.caption(p.x, p.y, extent[6] + 35., 104., cx, cy);
                dx = tag.cx() >= p.x ? 1. : -1.;
                a = V(tag.cx() - dx * 39., tag.cy(), 0.);
            }
            if (tag.w > 0.) {
                bool hot = hotspot(tag.x, tag.y, tag.w, tag.h, pickMouth);
                auto c = portal ? ice : violet;
                auto from = p + unit(a - p) * (extent[6] * .89);
                line(from.x, from.y, a.x, a.y, 1., fade(c, .8));
                haze(tag.cx(), tag.cy(), .787 * tag.w, 24., .91);
                circle(a.x, a.y, 8., c, 1.35, 28);
                circle(a.x, a.y, 4., fade(c, .8), 1., 18);
                label("土星虫洞", a.x + dx * 18., a.y, 14.6, hot ? white : c, dx < 0. ? 1. : 0.);
            }
        }
    }

    for (int k = -1; k < rendered; ++k) {
        if (k == selected)
            continue;
        int j = k < 0 ? selected : k;
        if (j >= rendered)
            continue;
        int body = bodyAt(j);
        V a = screen[j];
        if (!onScreen(a) || (layout == 2 && u.zoom < 6. && j < 5 && selected != j))
            continue;
        bool active = j == selected;
        double r = extent[j], hit = std::max(12., r + 7.);
        bool hot = hotspot(a.x - hit, a.y - hit, 2 * hit, 2 * hit, pickBody + body) || hover == body;
        bool here = (home(g.attractor())) == body && !g.deep() && !future;
        auto c = active ? ice : here ? amber : hot ? white : Tint{.807f, .864f, .904f, 1.f};
        if (active || hot) {
            circle(a.x, a.y, r + 5., fade(c, .45), 1., 52);
            double outer = r + 9.;
            for (int i = 0; i < 4; ++i) {
                double v = pi * .5 * i + .57;
                for (int b = 0; b < 6; ++b) {
                    double p = v + b * .07;
                    line(a.x + outer * cos(p), a.y + outer * sin(p), a.x + outer * cos(p + .07),
                         a.y + outer * sin(p + .07), 1.84, c);
                }
            }
        } else if (here)
            circle(a.x, a.y, r + 4., fade(c, .76), 1.27);
        std::string name = bodies[body].name;
        if (here)
            name += "  ·  当前";
        caption(a, r + (active ? 4. : 0.), name, active ? 16.9 : hot ? 15.9 : 14.8, c, pickBody + body);
    }
    if (shipVisible) {
        V dir = coast && tracks.echoSamples > 1 ? unit(project(tracks.path[1][1]) - start) : unit(end - start);
        V side = V(-dir.y, dir.x, 0.);
        if (length(dir) < .1) {
            dir = {0., -1., 0.};
            side = {1., 0., 0.};
        }
        for (int s : {-1, 1}) {
            auto p = start - dir * 8. + side * (7. * s);
            if (g.system == 1) {
                line(p.x, p.y, start.x + dir.x * 10., start.y + dir.y * 10., 4., night);
                line(p.x, p.y, start.x - dir.x * 3., start.y - dir.y * 3., 3., night);
            }
            glowLine(p, start + dir * 10., 1.6, amber);
            line(p.x, p.y, start.x - dir.x * 3., start.y - dir.y * 3., 1.4, amber);
        }
    }
    // Text tabs leave the sky unobstructed. All of these are real hit
    // regions, not a strip of passive keyboard hints.
    shadeEdge(0, 0, width, 88, fade(night, .81), fade(night, 0.), true);
    shadeEdge(0, height - 166, width, 166, fade(night, 0.), night, true);

    icon(Symbol::Planet, 40., 35., 13., ice);
    text(g.system == 1 ? "回声星域"
         : g.system    ? "比邻星系"
         : u.lunar     ? "地月系"
                       : "太阳系",
         64, 34, 20., white);
    double x = 157;
    if (!g.system) {
        mapLink(x, 35, 101,
                g.flight.martian ? "G  火星测绘"
                : u.lunar        ? "G  太阳系"
                                 : "G  地月系",
                GLFW_KEY_G, u.lunar);
        x += 111;
    }
    mapLink(x, 35, 92, "Tab  恒星", switchB);
    x += 99;
    if (!g.deep()) {
        mapLink(x, 35, 87, "O  变轨", GLFW_KEY_O);
        x += 97;
    }
    if (u.solarChart(g))
        mapLink(x, 35, 120, "K  土星虫洞", GLFW_KEY_K, portal);
    if (g.flight.lunar) {
        mapLink(width - 329., 35, 193., "H  月面测绘", GLFW_KEY_H, true);
    } else if (!g.system && !g.deep() && !g.flight.martian) {
        mapLink(width - 392., 35, 94, "1  夜海", GLFW_KEY_1, g.route == 1);
        if (g.returned || u.trial)
            mapLink(width - 284., 35, 126., "2  比邻星 b", GLFW_KEY_2, g.route == 2);
    }
    if (g.system && !g.deep())
        mapLink(width - 329, 35, 193, g.satellites[g.system] >= 0. ? "H  查看测绘" : "H  释放测绘卫星",
                GLFW_KEY_H, true);
    mapLink(width - 119., 35, 94, "M  返回", GLFW_KEY_M);
    // Scale bar in physical modes. Objects themselves are symbolic.
    if (g.system == 1) {
        double y = 81.;
        auto legend = [&](Tint c, const char* name) {
            tile(34., y - 1., 24., 2., c);
            text(name, 69., y, 13.5, c);
            y += 24.;
        };
        if (coast)
            legend(ice, "关机轨迹");
        if (observing) {
            legend(rings[g.drive.ring] < stableOrbit ? amber : violet, "目标圆轨道");
            if (fabs(rings[g.drive.ring] - stableOrbit) > .13)
                legend(amber, fmt("顺行稳定内界   %.2f M", stableOrbit).c_str());
        }
        text("1 M    1.477 亿 km", 34., y + 4., 13., muted);
    }
    if (layout || u.lunar) {
        double scale = layout == 1 ? 2. : layout == 2 ? 31. : 400000. / .84;
        double val = layout == 1 ? .5 : layout == 2 ? 5. : 100000.;
        val /= pow(2., floor(log2(std::max(1., u.zoom))));
        double w = val * size / scale;
        text(fmt(u.lunar ? "%.0f km" : "%.3g AU", val), 36, 81, 13., muted);
        tile(36, 99, w, 1., muted);
        for (double t : {0., .5, 1.})
            tile(36 + t * w, 95, 1., 8., white);
    }
    const auto& def = bodies[focus];
    double a = width - 272., b = width - 31.;
    double top = fy + 112.;
    for (int i = 0; i < 84; ++i) {
        double t = i * pi / 42.;
        if (std::abs(cos(t)) < .12)
            continue;
        double inner = i % 7 == 0 ? 102. : 106.;
        line(fx + cos(t) * inner, fy + sin(t) * inner, fx + 109. * cos(t), fy + 109. * sin(t), 1.,
             fade(ice, i % 7 ? .23 : .66));
    }
    if (portal) {
        // Use one km/pixel ratio for both the station orbit and the planet.
        V off = destination - positionOf(6, epoch);
        const V axis = unit(V(.929, -.217, .300)), along = unit(axis.Cross({.26, .919, .294}));
        double w = atan2(off.Dot(along), off.Dot(axis));
        auto mark = [&](double t) {
            double u = cos(t) * 118., v = sin(t) * 76.;
            return V(fx + u * .9397 - v * .342, fy - u * .342 - v * .9397, 0.);
        };
        for (int i = 0; i < 120; ++i) {
            double t = i * pi / 60.;
            V p = mark(t), q = mark(t + pi / 60.);
            if (sin(t) > 0. && (i % 3 == 0 || length(p - V(fx, fy, 0.)) < portrait))
                continue;
            line(p.x, p.y, q.x, q.y, 1.1, fade(violet, .78));
        }
        V q = mark(w);
        dot(q.x, q.y, 7.4, night);
        circle(q.x, q.y, 7.4, violet, 1.5);
        circle(q.x, q.y, 4., ice, 1.25);
        text("土星", fx, fy + 32., 13., muted, .5);
        text("入口", q.x + (q.x > fx ? -19. : 19.), q.y, 13.5, ice, q.x > fx ? 1. : 0.);
    }
    auto tint = portal ? violet : planetHue[focus];
    text(portal ? "土星虫洞" : def.name, fx, top + 23., 27., white, .5);
    mapLink(a - 1, top + 22., 35., "[", GLFW_KEY_LEFT_BRACKET);
    mapLink(b - 34, top + 22., 35., "]", GLFW_KEY_RIGHT_BRACKET);
    text(distanceText(d), fx, top + 58., 19., tint, .5);
    auto row = [&](double y, const char* name, const std::string& val) {
        text(name, a, y, 14.5, muted);
        text(val, b, y, 16., white, 1.);
    };
    tile(a, top + 85., b - a, 1., rule);
    if (observing) {
        auto target = rings[g.drive.ring];
        auto warning = target < stableOrbit;
        mapLink(a, top + 111., 42., "-", GLFW_KEY_PAGE_DOWN, true);
        mapLink(b - 42., top + 111., 42., "+", GLFW_KEY_PAGE_UP, true);
        text(fmt("目标  %.2f M", target), fx, top + 111., 16.5, warning ? amber : ice, .5);
        row(top + 151., "圆轨道钟速", fmt("%.3f ×", kerrClock(target)));
        row(top + 182., "地球时周期", periodText(kerrPeriod(target)));
        text(warning ? "不稳定   /   注意径向漂移" : fmt("自旋  %.2f    PgUp / PgDn", echoSpin), fx, top + 215.,
             13., warning ? amber : muted, .5);
    } else {
        row(top + 111., future ? "出发点光程" : "单程光时", lightTime(d / lightSpeed));
        row(top + 145.,
            portal       ? "距土星中心"
            : focus == 9 ? "视界半径"
                         : "平均半径",
            distanceText(portal ? length(destination - positionOf(6, epoch)) : def.radiusKm));
        if (portal)
            row(top + 179., "出口", g.route == 2 ? "比邻星 b" : "夜海");
        else if (def.periodDays)
            row(top + 179., "公转周期", periodText(day * def.periodDays));
        else
            row(top + 179., "参考系", focus == 9 ? "回声" : focus == 0 ? "日心" : "比邻星");
        if (u.lunar)
            row(top + 213., "地月间距", distanceText(length(moonOffset(epoch))));
    }
    if (future)
        text("预览位置   /   飞船未移动", fx, height - 126, 13.5, amber, .5);
    else
        text(g.system  ? "推想轨道"
             : u.lunar ? (epoch + epochOffset > 4018. * day ? "月球轨道外推" : "JPL    /    DE441")
                       : "JPL    /    J2000",
             fx, height - 126., 12.6, muted, .5);
    // A scrub only changes the viewing epoch. An explicit return to live
    // time avoids confusing a preview with a future launch command.
    double sy = height - 98.;
    double l = Display::epochStart, r = width - Display::epochEnd;
    mapLink(22, sy, 80, "空格  现在", chartNow, !future);
    text(future ? "+" + periodText(ahead) : "星历预览", 111, sy, 13.6, future ? amber : muted);
    for (int i = 0; i <= 48; ++i) {
        double x = l + (r - l) * i / 48.;
        int h = i % 8 ? 4 : 12;
        tile(x, sy - h * .5, 1, h, i % 8 ? rule : muted);
    }
    tile(l, sy, r - l, 1., grid);
    tile(l, sy, (r - l) * u.epochFraction, 1.5, ice);
    double knob = l + (r - l) * u.epochFraction;
    bool hot = hotspot(l - 7., sy - 16, r - l + 14, 32, chartTime);
    dot(knob, sy, 5.5, night);
    circle(knob, sy, 5.5, hot ? white : ice, 1.6);
    dot(knob, sy, 1.6, ice);
    text(",  .     调整日期", r + 19, sy, 14., muted);
    double rail = height - 47.;
    if (future)
        button(a, rail - 20, 240., 40., "空格   返回当前时刻", chartNow, true);
    else {
        if (!portal) {
            hotspot(fx - 95., fy - 92., 190., 184., GLFW_KEY_ENTER);
            button(a - 7., rail - 20., 88., 40., "Enter 近观", GLFW_KEY_ENTER);
        }
        button(portal ? a - 5. : a + 85., rail - 20., portal ? 119. : 74., 40.,
               portal     ? "J  手动航行"
               : g.deep() ? "J 返航"
                          : "J 手动",
               GLFW_KEY_J);
        button(portal ? a + 122. : a + 164., rail - 20., portal ? 120. : 80., 40., "F  领航", GLFW_KEY_F, true);
    }
    if (u.solarChart(g)) {
        mapLink(22, rail, 150.,
                layout == 1   ? "Z   线性  2 AU"
                : layout == 2 ? "Z   线性  31 AU"
                              : "Z    压缩轨道",
                GLFW_KEY_Z, true);
    } else
        text("滚轮缩放   拖动旋转", 31., rail, 13.5, muted);
    double unitSpan = std::min(77., (pane - 214.) / count);
    double x0 = 187. + (pane - 187. - unitSpan * count) * .5;
    for (int j = 0; j < count; ++j) {
        double x = x0 + unitSpan * (j + .5);
        int id = bodyAt(j);
        bool hover = hotspot(x - unitSpan * .5, rail - 24., unitSpan, 52., pickBody + id);
        bool active = selected == j && !portal;
        auto tint = planetHue[id];
        double rad = std::clamp(radius[id] * .45, 2., 7.);
        auto c = hover ? white : active ? ice : muted;
        dot(x, rail - 10., rad, fade(tint, hover || active ? 1. : .78));
        if (id == 6)
            line(x - 10, rail - 7., x + 10., rail - 13., 1., tint);
        if (hover || active)
            circle(x, rail - 10., 11., c, 1.36);
        text(bodies[id].name, x, rail + 14.,
             std::min(13.5, (unitSpan - 4.) / std::max(1., measure(bodies[id].name, 1))), c, .5);
    }
}
} // namespace tide
