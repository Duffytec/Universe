#include "Palette.h"
#include <cstdio>

namespace tide {
namespace {
using Color = Hud::Color;
constexpr Color link = palette::ice, amber = palette::amber, ivory = palette::white, quiet = palette::muted,
                grid = palette::grid, slate = palette::panel, danger = palette::alarm, violet = palette::violet;
Color tint(Color c, double gain) {
    c.a *= float(gain);
    return c;
}
template <class... Args> std::string number(const char* s, Args... args) {
    char buf[120];
    std::snprintf(buf, sizeof(buf), s, args...);
    return buf;
}
std::string deltaTime(double value) {
    int seconds = int(std::clamp(value, 0., Route::horizon));
    return number("%02d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
}
} // namespace
static void hohmann(Game& g, double target) {
    auto& plan = g.flight.plan;
    double mu = gravityKm(g.attractor()), r = bodies[home(g.attractor())].radiusKm + target, delay = 30.;
    for (int i = 0; i < 3; i++) {
        if (!plan.transfer(g.orbitState(), mu, r, delay))
            return;
        double lead = g.flight.project(g.orbitState(), g.attractor(), g.boost).earliest;
        if (lead + 6. <= delay)
            return;
        delay = ceil(lead) + 8.;
    }
}
void Display::homePreset(Game& g) {
    if (!g.flight.lunar)
        return;
    Orbit trial = g.flight;
    MoonPass pass;
    earthCourse = true;
    lunarCourse = false;
    if (departMoon(g, trial, continuous, returnHeight, pass)) {
        g.flight.plan = trial.plan;
        angle = 0.;
        incline = .75;
        zoom = 1.;
        node = 0;
        row = 1;
        moonError = false;
    } else
        moonError = true;
}
void Display::lunarPreset(Game& g) {
    earthCourse = false;
    lunarCourse = true;
    if (g.system || g.flight.martian)
        return;
    Orbit trial = g.flight;
    MoonPass pass;
    bool inbound = trial.lunar;
    if (inbound ? brakeMoon(g, trial, continuous) : targetMoon(g, trial, continuous, lunarAltitude, pass)) {
        g.flight.plan = trial.plan;
        angle = 0.;
        incline = .52;
        zoom = 1.;
        lunarCourse = true;
        groundTrack = false;
        moonError = false;
        node = inbound ? 0 : 1;
        row = 1;
    } else {
        moonError = true;
    }
}
void Display::beginPlan(Game& g, bool preset) {
    g.flight.transferWarp = 0.;
    lunarCourse = moonError = earthCourse = false;
    if (!g.flight.valid)
        g.setParking();
    if (g.autoNav)
        g.setGuidance(false);
    auto& plan = g.flight.plan;
    if (plan.armed && plan.continuous && plan.program[0].wait <= 1.e-9)
        plan.reset();
    plan.armed = plan.continuous = false;
    groundTrack = false;
    trackMag = 1.;
    trackLon = trackLat = 0.;
    map = planning = true;
    detail = lunar = alternate = search = forecast = drag = false;
    handle = -1;
    actions.clear();
    angle = .36;
    incline = .48;
    zoom = 1.;
    node = 0;
    row = 1;
    editStep = 10.;
    if (!plan.count) {
        if (preset)
            hohmann(g, transferHeight);
        else
            plan.insert(240., {0., 0., 0.});
    }
}
void Display::planAdjust(Game& g, int component, double amount) {
    auto& plan = g.flight.plan;
    if (component == 4) {
        if (earthCourse) {
            returnHeight = std::clamp(returnHeight + amount * .001, 37., 69.);
            homePreset(g);
            return;
        }
        if (lunarCourse && !g.flight.lunar) {
            lunarAltitude = std::clamp(lunarAltitude + amount * .1, 30., 3200.);
            lunarPreset(g);
            return;
        }
        moonError = lunarCourse = earthCourse = false;
        transferHeight =
            std::clamp(transferHeight + amount, g.flight.lunar ? 30. : 165., g.flight.lunar ? 60000. : 512000.);
        hohmann(g, transferHeight);
        node = 0;
        return;
    }
    row = component;
    if (moonError)
        return;
    if (!plan.count)
        return;
    auto& burn = plan.burns[node];
    if (!component)
        plan.move(node, burn.time + amount);
    else
        burn.dv[component - 1] = std::clamp(burn.dv[component - 1] + amount, -10000., 10000.);
}
void Display::planAction(Game& g, int k) {
    auto& plan = g.flight.plan;
    double mu = gravityKm(g.attractor());
    auto add = [&](double t) {
        if (plan.count == Route::limit)
            return;
        int i = plan.insert(t, {});
        if (i >= 0)
            node = i;
    };
    if (k == GLFW_KEY_ESCAPE || k == GLFW_KEY_O || k == GLFW_KEY_M) {
        planning = map = drag = false;
        handle = -1;
        return;
    }
    if (k == GLFW_KEY_ENTER) {
        if (!moonError && plan.cost() > .001 && g.armPlan(continuous))
            planning = map = drag = false;
        return;
    }
    if (k == GLFW_KEY_6 && g.flight.lunar) {
        homePreset(g);
        return;
    }
    if (k == GLFW_KEY_5 && !g.system && !g.flight.martian) {
        lunarPreset(g);
        return;
    }
    if (k == GLFW_KEY_1 || k == GLFW_KEY_2 || k == GLFW_KEY_3 || k == GLFW_KEY_4 || k == GLFW_KEY_DELETE ||
        k == GLFW_KEY_BACKSPACE) {
        lunarCourse = moonError = earthCourse = false;
    }
    if (k == GLFW_KEY_B) {
        continuous = !continuous;
        if (earthCourse)
            homePreset(g);
        if (lunarCourse)
            lunarPreset(g);
        return;
    }
    if (k == GLFW_KEY_G && !g.attractor()) {
        groundTrack = !groundTrack;
        drag = false;
        hoverTime = -1.;
        return;
    }
    if (k == GLFW_KEY_HOME) {
        if (groundTrack) {
            trackMag = 1.;
            trackLon = trackLat = 0.;
            return;
        }
        angle = .36;
        incline = .48;
        zoom = 1.;
        return;
    }
    if (k == GLFW_KEY_1) {
        planAdjust(g, 4, 0.);
        return;
    }
    if (k == GLFW_KEY_2) {
        if (plan.circular(g.orbitState(), mu))
            node = 0;
        return;
    }
    if (k == GLFW_KEY_3) {
        plan.reset();
        plan.insert(45., {0., 0., 500.});
        node = 0;
        return;
    }
    if (k == GLFW_KEY_4) {
        if (g.flight.lunar)
            return;
        g.planReturn();
        node = 0;
        return;
    }
    if (k == GLFW_KEY_N) {
        add(plan.count ? plan.burns[plan.count - 1].time + 300. : 60.);
        return;
    }
    if (k == GLFW_KEY_BACKSPACE || k == GLFW_KEY_DELETE) {
        plan.erase(node);
        node = std::max(0, std::min(node, plan.count - 1));
        return;
    }
    if (k == GLFW_KEY_TAB && plan.count) {
        node = (node + 1) % plan.count;
        return;
    }
    if (k == GLFW_KEY_UP || k == GLFW_KEY_DOWN) {
        row = (row + (k == GLFW_KEY_UP ? 3 : 1)) % 4;
        return;
    }
    if (k == GLFW_KEY_LEFT || k == GLFW_KEY_RIGHT) {
        planAdjust(g, row, (k == GLFW_KEY_RIGHT ? 1 : -1) * editStep);
        return;
    }
    if (k == GLFW_KEY_LEFT_SHIFT || k == GLFW_KEY_RIGHT_SHIFT) {
        editStep = editStep == 1 ? 10. : editStep == 10 ? 100. : 1.;
        return;
    }
    if (k >= plotMinus && k < plotMinus + 5) {
        planAdjust(g, k - plotMinus, -editStep * (k == plotMinus + 4 ? 50 : 1));
        return;
    }
    if (k >= plotPlus && k < plotPlus + 5) {
        planAdjust(g, k - plotPlus, editStep * (k == plotPlus + 4 ? 50 : 1));
        return;
    }
    if (k >= plotPick && k < plotPick + plan.count) {
        node = k - plotPick;
        return;
    }
    if (k == plotTime || k == plotAim || (k >= plotSlider && k <= plotSlider + 4) ||
        (k >= plotAxis && k < plotAxis + 6)) {
        drag = true;
        if (k == plotTime || k == plotAim) {
            if (k == plotAim && (hoverTime < 0 || pointerX * canvasX >= canvasX - 318.)) {
                handle = -1;
                return;
            }
            double t = k == plotTime ? timelineTime() : hoverTime;
            if (!plan.count)
                add(t);
            plan.move(node, t);
            handle = k == plotTime ? 0 : -2;
        } else if (k >= plotAxis) {
            int a = k - plotAxis;
            handle = a / 2 + 1;
            row = handle;
            handleSign = a % 2 ? -1 : 1;
        } else {
            handle = k - plotSlider;
            handleSign = 0;
            if (handle < 4)
                row = handle;
        }
    }
}
void Display::planDrag(Game& g, double dx, double dy) {
    if (handle == -1) {
        if (groundTrack) {
            double w = std::min(canvasX - 365., (canvasY - 195.) * 2.) * trackMag;
            trackLon = wrap(trackLon - 2. * pi * dx / w);
            double range = (1. - 1. / trackMag) * pi * .5;
            trackLat = std::clamp(trackLat + dy * 2. * pi / w, -range, range);
            return;
        }
        angle = wrap(angle - dx * .0045);
        incline = std::clamp(incline + dy * .005, -1.54, 1.54);
    } else if (handle == -2) {
        if (hoverTime >= 0.)
            g.flight.plan.move(node, hoverTime);
    } else if (!handle && pointerY * canvasY > canvasY - 111)
        g.flight.plan.move(node, timelineTime());
    else {
        double m = dx;
        if (handle > 0 && handle <= 3 && handleSign)
            m = V(dx, dy, 0).Dot(handles[handle - 1]);
        planAdjust(g, handle, m * editStep * (handle == 4 ? 5. : handle == 0 ? .9 : .3));
    }
}
void Display::scroll(Game& g, double y) {
    if (!planning)
        return;
    int h = hit();
    if (h >= plotSlider && h < plotSlider + 5)
        planAdjust(g, h - plotSlider, editStep * y * (h == plotSlider + 4 ? 50. : 1.));
    else if (groundTrack && pointerX * canvasX < canvasX - 318.) {
        trackMag = std::clamp(trackMag * exp(y * .123), 1., 9.);
        double range = (1. - 1. / trackMag) * pi * .5;
        trackLat = std::clamp(trackLat, -range, range);
    } else if (pointerX * canvasX < canvasX - 318.)
        zoom = std::clamp(zoom * exp(y * .107), .035, 5.);
}
void Hud::glowLine(V a, V b, double size, Color c) {
    line(a.x, a.y, b.x, b.y, size + 4.6, tint(c, .075));
    line(a.x, a.y, b.x, b.y, size + 1.7, tint(c, .27));
    line(a.x, a.y, b.x, b.y, size, c);
}
void Hud::drawTransfer(const Game& g, const Display& u) {
    auto& ship = g.flight;
    auto& route = ship.plan;
    auto p = g.orbitState();
    double mu = gravityKm(g.attractor()), rad = bodies[home(g.attractor())].radiusKm,
           cutoff = rad + safeHeight(g.attractor());
    double budget = ship.budget(g.boost);
    auto& cache = pathPreview;
    cache.refresh(g, u.continuous, u.lunarCourse);
    auto& at = cache.at;
    auto& out = cache.out;
    auto& pred = cache.model;
    auto& encounterMoon = cache.moon;
    bool realistic = cache.finite, valid = cache.valid, nearMoon = ship.lunar;
    auto now = elements(p, mu), then = valid && route.count ? elements(out[route.count - 1], mu) : now;
    bool transit = !nearMoon && !g.system && !ship.martian && (encounterMoon.patch.found || u.lunarCourse);
    double size = std::max(length(p.r), rad * 1.3);
    if (now.closed)
        size = std::max(size, std::min(now.high, rad * 7.));
    if (then.closed)
        size = std::max(size, std::min(then.high, rad * 7.));
    if (valid)
        for (int i = 0; i < route.count; i++)
            size = std::max(size, length(at[i].r));
    double pane = width - 318, x0 = pane + 21, r = width - 23, cx = pane * .5, cy = height * .459;
    bool escape = nearMoon && encounterMoon.patch.found;
    bool systemView = escape || transit;
    if (nearMoon && !now.closed && now.toLow > 0. && !escape)
        size = rad * 2.27;
    if (systemView) {
        cx = pane * (escape ? .275 : .374);
        size = std::max(330000., encounterMoon.patch.found ? length(encounterMoon.patch.moon.r)
                                                           : length(moonOffset(g.earth)));
    }
    double px = systemView ? std::min(pane * (escape ? .536 : .471), height * .618) / size * u.zoom
                           : std::min(pane * .43, height * .377) / size * u.zoom;
    V ex(0., sin(u.angle), -cos(u.angle));
    V ey(sin(u.incline), cos(u.incline) * cos(u.angle), cos(u.incline) * sin(u.angle));
    if (systemView || nearMoon || ship.martian) {
        V face, across;
        if (systemView) {
            auto q =
                encounterMoon.patch.found ? encounterMoon.patch.moon : lunarState(g.earth, g.parkingEpoch());
            across = unit(q.r);
            face = unit(q.r.Cross(q.v));
        } else {
            face = now.normal;
            across = length(now.eccentric) > .1 ? unit(now.eccentric) : now.radial;
        }
        V along = unit(face.Cross(across));
        ex = across * cos(u.angle) + along * sin(u.angle);
        ey = face * cos(u.incline) + (along * cos(u.angle) - across * sin(u.angle)) * sin(u.incline);
    }
    V front = ex.Cross(ey);
    auto project = [&](V q) { return V(cx + q.Dot(ex) * px, cy - q.Dot(ey) * px, q.Dot(front) * px); };
    double displayRadius = escape ? bodies[3].radiusKm : rad;
    auto nodePos = [&](int i) { return project(cache.plot(at[i].r, route.burns[i].time)); };
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(engine->blank);
    chart.use();
    engine->planets.earth(chart, g.earth);
    double chartWidth = std::min(pane - 47., (height - 195.) * 2.) * u.trackMag;
    const bool track = u.groundTrack && !g.attractor();
    chart.set("layer", track ? 9 : 8);
    chart.set("pane", float(pane));
    chart.set("screen", float(width), float(height));
    chart.set("centre", float(cx), float(cy));
    chart.set("scale", float(track ? chartWidth : displayRadius * px));
    if (track) {
        chart.set("noon", earthFrame(g.earth).geographic(unit(-positionOf(3, g.earth))));
        chart.set("flatCenter", float(.5 + u.trackLon / (2 * pi)), float(.5 + u.trackLat / pi));
    }
    chart.set("time", float(std::fmod(g.proper + u.uiTime, 8192.)));
    chart.set("diskPhase", float(fmod(g.earth / 65536., 1.)));
    chart.set("selected", escape ? 3 : home(g.attractor()));
    chart.set("site", escape ? 0 : g.attractor());
    if (nearMoon && !escape) {
        EarthFrame frame = earthFrame(g.parkingEpoch());
        V side = -unit(moonOffset(g.earth)), west = unit(side.Cross({0, 1, 0})), north = west.Cross(side);
        auto local = [&](V d) { return V(d.Dot(side), d.Dot(north), d.Dot(west)); };
        chart.set("moonLight", local(unit(-positionOf(moonId, g.earth))));
        auto basis = [&](V d) {
            auto p = local(frame.global(d));
            p.z = -p.z;
            return p;
        };
        chart.frame("basis", basis(ex), basis(ey), basis(front));
    } else if (ship.martian) {
        const auto spin = marsFrame(g.earth);
        auto basis = [&](V d) {
            auto q = spin.local(d);
            q.z = -q.z;
            return q;
        };
        chart.frame("basis", basis(ex), basis(ey), basis(front));
        chart.set("noon", basis(unit(-positionOf(4, g.earth))));
    } else if (!g.attractor() || escape) {
        EarthFrame e = earthFrame(g.earth), q = earthFrame(g.parkingEpoch());
        chart.frame("basis", e.geographic(q.global(ex)), e.geographic(q.global(ey)),
                    e.geographic(q.global(front)));
    } else
        chart.frame("basis", ex, ey, front);
    engine->bindChartSky();
    sample(5, engine->tex[4]);
    sample(6, engine->tex[5]);
    sample(7, engine->elevation[0]);
    sample(8, engine->atlas);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    // Draw projected physical conics, with hidden segments subdued instead of
    // erasing the far side. Hover and drag positions carry orbital time.
    double x = u.pointerX * width, y = u.pointerY * height;
    auto insidePane = [&](V a) { return a.x > 8 && a.x < pane - 8 && a.y > 15 && a.y < height - 82; };
    auto occluded = [&](V a) { return a.z < 0 && hypot(a.x - cx, a.y - cy) < displayRadius * px; };
    std::array<HotArea, 24> labels{};
    int occupied = 0;
    auto placeLabel = [&](V a, const std::string& name, Color c, bool above = true) {
        if (valid && route.count) {
            auto here = nodePos(u.node);
            if (hypot(here.x - a.x, here.y - a.y) < 104.)
                return;
        }
        double w = measure(name, 13.) + 14.;
        double ax = std::clamp(a.x + 13., 8., pane - w - 6.),
               ay = std::clamp(a.y + (above ? -22. : 17.), 66., height - 112.);
        double base = ay;
        for (double off : {0., -27., 27., -54., 54., -81., 81.}) {
            double test = base + off;
            if (test < 69. || test > height - 111.)
                continue;
            bool busy = false;
            for (int l = 0; l < occupied; ++l) {
                auto& b = labels[l];
                if (ax + w > b.x - 4. && b.x + b.w + 4. > ax && std::abs(b.y - test) < 25.)
                    busy = true;
            }
            if (!busy) {
                ay = test;
                break;
            }
        }
        if (occupied < int(labels.size()))
            labels[occupied++] = {ax, ay, w, 23, 0};
        if (ay != base)
            line(a.x, a.y, ax + 6, ay, 1., tint(c, .44));
        tile(ax, ay - 11, w, 23, tint(slate, .86));
        text(name, ax + 7., ay, 13., c);
    };
    u.timeSpan = cache.span;
    u.hoverTime = -1.;
    Color axisCol[] = {link, amber, violet};
    if (track) {
        auto epoch = earthFrame(g.parkingEpoch()), earth = earthFrame(g.earth);
        auto screen = [&](double lon, double lat) {
            return V(cx + chartWidth * wrap(lon - u.trackLon) / (2. * pi),
                     cy + chartWidth * (u.trackLat - lat) / (2. * pi), 0.);
        };
        auto drawPos = [&](V r, double t) {
            // The inertial Earth's axes are fixed at the parking epoch.
            // Project them once into today's rotating frame, then take
            // out the additional sidereal angle for each sample.
            V loc = earth.geographic(epoch.global(unit(r)));
            double lon = wrap(atan2(loc.z, loc.x) - t * (2. * pi * 1.002737909345833 / 86400.));
            double lat = asin(std::clamp(loc.y, -1., 1.));
            return screen(lon, lat);
        };
        auto seen = [&](V p) { return p.x > 8 && p.x < pane - 8. && p.y > 72. && p.y < height - 106.; };
        auto connect = [&](V a, V b, Color color, double weight = 1.7) {
            if (seen(a) && seen(b) && fabs(a.x - b.x) < chartWidth * .45)
                glowLine(a, b, weight, color);
        };
        struct Tick {
            V spot;
            double time;
            bool impact;
        };
        std::array<Tick, 4> pins{};
        int marks = 0;
        double best = 13.;
        V target{};
        bool showForecast = false, computing = false;
        double onset = 0.;
        auto groundArc = [&](KeplerState q, double base, double span, Color c, bool editable,
                             bool flags = true) {
            span = std::min(span, Route::horizon - base);
            if (span <= 0.)
                return false;
            V last = drawPos(q.r, base);
            int count = std::clamp(int(span / 12.), 176, 960);
            for (int i = 1; i <= count; ++i) {
                double dt = span * i / count;
                auto state = kepler(q, dt, mu);
                V h = drawPos(state.r, base + dt);
                bool hit = length(state.r) < cutoff,
                     through = !editable && pred.gateAt > 0. && base + dt >= pred.gateAt;
                if (hit && !through && flags) {
                    // Refine the crossing before passing the state to the
                    // atmospheric model. A screen sample can be tens of km late.
                    double t;
                    if (interceptHeight(q, mu, cutoff, span, t)) {
                        dt = t;
                        state = kepler(q, dt, mu);
                        onset = base + dt;
                        h = drawPos(state.r, onset);
                        double used = (valid && !editable) ? route.cost() : 0.;
                        double fuel = ship.propellant - ship.mass() * (1. - exp(-used / ship.exhaust(g.boost)));
                        if (fuel >= 0. && (!u.continuous || realistic)) {
                            EntryCourse job{state,      ship.epoch, g.earth + onset, fuel,
                                            ship.cargo, g.boost,    ship.kit};
                            if (coastJob.valid() &&
                                coastJob.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready)
                                footprint = coastJob.get();
                            if (!footprint.source.matches(job) && !coastJob.valid() && !u.drag) {
                                // A single outstanding projection bounds the
                                // memory and CPU cost even when dragging fast.
                                if (synchronous)
                                    footprint = forecast(job);
                                else
                                    coastJob = std::async(std::launch::async, forecast, job);
                            }
                            showForecast = footprint.source.matches(job) && !footprint.locations.empty();
                            computing = !showForecast;
                        }
                    }
                }
                connect(last, h, through ? violet : hit ? danger : c, 1.73);
                if (hit || through) {
                    if (flags && seen(h) && marks < int(pins.size()))
                        pins[marks++] = {h, through ? pred.gateAt : base + dt, hit};
                    return false;
                }
                if (seen(h) && editable) {
                    double gap = hypot(x - h.x, y - h.y);
                    if (gap < best) {
                        best = gap;
                        target = h;
                        u.hoverTime = dt;
                    }
                }
                last = h;
            }
            return true;
        };
        bool predicted = valid && route.cost() > .001;
        groundArc(p, 0., cache.horizon, link, true, !predicted);
        int nodeCount = 0;
        if (predicted) {
            auto q = p;
            double from = 0.;
            double mass = ship.mass();
            for (int i = 0; i < route.count; i++) {
                auto& j = pred.program[i];
                double t = realistic ? j.wait : route.burns[i].time;
                if (!groundArc(q, from, t - from, amber, false))
                    break;
                from = t;
                if (realistic) {
                    auto last = drawPos(pred.before[i].r, t);
                    for (int a = 1; a <= 8; ++a) {
                        double h = j.duration * a / 8.;
                        auto mid = burnPath(pred.before[i], j.aim, mass, h, g.boost, mu, ship.kit);
                        auto site = drawPos(mid.r, t + h);
                        connect(last, site, ivory, 3.4);
                        last = site;
                    }
                    from += j.duration;
                    mass -= ship.flow(g.boost) * j.duration;
                }
                q = out[i];
                nodeCount = i + 1;
                if (i + 1 == route.count) {
                    double span = std::min(Route::horizon - from, then.closed ? then.period : 11200.);
                    groundArc(q, from, span, amber, false);
                    u.timeSpan = std::max(u.timeSpan, from + span);
                }
            }
        }
        if (computing) {
            tile(32., height - 145., 126., 26., slate);
            text("推演着陆轨迹", 95., height - 132., 14., quiet, .5);
        }
        if (showForecast) {
            bool okay = footprint.result == Entry::Contact;
            auto tone = okay ? link : danger;
            V previous{};
            for (V q : footprint.locations) {
                auto target = screen(atan2(q.z, q.x), asin(std::clamp(q.y, -1., 1.)));
                if (previous.x != 0.)
                    connect(previous, target, tone, 2.16);
                previous = target;
            }
            if (seen(previous)) {
                double x = std::clamp(previous.x, 104., pane - 104.);
                double y = std::clamp(previous.y - 45., 108., height - 144.);
                dot(previous.x, previous.y, 3.1, tone);
                circle(previous.x, previous.y, 8., tone, 1.6);
                tile(x - 94., y - 24., 188., 48., slate);
                std::string tag = okay ? (footprint.height < -1.9 ? "溅落" : "着陆")
                                       : (footprint.result == Entry::Skip ? "跳出" : "过载");
                text(tag + "   +" + deltaTime(onset + footprint.duration), x, y - 11., 14., tone, .5);
                text(number("%.1f g   %.2f MW/m²", footprint.peak, footprint.heat * 1.e-6), x, y + 11., 13.,
                     ivory, .5);
            }
        }
        for (int i = 0; i < marks; i++) {
            auto a = pins[i];
            auto c = a.impact ? danger : violet;
            diamond(a.spot.x, a.spot.y, 6., c);
            double x = std::clamp(a.spot.x, 86., pane - 86.),
                   y = std::clamp(a.spot.y + 23., 93., height - 129.);
            tile(x - 73., y - 13., 146., 26., slate);
            text((a.impact ? "再入   +" : "穿越   +") + deltaTime(a.time), x, y, 14., c, .5);
        }
        for (int i = 0; i < (predicted ? nodeCount : valid ? route.count : 0); ++i) {
            auto pt = drawPos(at[i].r, route.burns[i].time);
            if (!seen(pt))
                continue;
            dot(pt.x, pt.y, 10., slate);
            circle(pt.x, pt.y, 10., i == u.node ? amber : ivory, 1.5);
            text(number("%d", i + 1), pt.x, pt.y, 13., ivory, .5);
            hotspot(pt.x - 11., pt.y - 11., 22., 22., plotPick + i);
        }
        auto port = screen(harbour.lon, harbour.lat);
        if (seen(port)) {
            diamond(port.x, port.y, 5., ivory);
            double lx = std::clamp(port.x - 20., 32., pane - 32.),
                   ly = std::clamp(port.y - 25., 94., height - 132.);
            tile(lx - 26., ly - 11., 52., 22., slate);
            text("昼岸", lx, ly, 13., ivory, .5);
        }
        auto craft = drawPos(p.r, 0.);
        if (seen(craft)) {
            circle(craft.x, craft.y, 6., link, 1.6);
            dot(craft.x, craft.y, 2., link);
        }
        if (u.hoverTime > 0.) {
            double a = std::clamp(target.x, 111., pane - 111.),
                   b = std::clamp(target.y - 33., 93., height - 129.);
            dot(target.x, target.y, 3.8, ivory);
            tile(a - 100., b - 13., 200., 26., slate);
            double lon = wrap(u.trackLon + (target.x - cx) * 2. * pi / chartWidth);
            double lat = u.trackLat + (cy - target.y) * 2. * pi / chartWidth;
            text("+" + deltaTime(u.hoverTime) + number("    %.1f°  %.1f°", lon * 180 / pi, lat * 180 / pi), a,
                 b, 13.4, ivory, .5);
        }
    } else {
        double best = 16.;
        V hot;
        auto arc = [&](const Preview::Leg& leg, Color c, bool dashed, bool editable) {
            auto start = project(leg.position[0]);
            for (int j = 1; j <= leg.end; ++j) {
                double t = leg.start + leg.duration * j / Preview::Leg::steps;
                auto a = project(leg.position[j]);
                if (leg.impact && j == leg.end) {
                    if (insidePane(a)) {
                        diamond(a.x, a.y, 6, danger);
                        placeLabel(a, nearMoon ? "月面预警" : "再入", danger, false);
                    }
                    break;
                }
                bool dim = occluded(a);
                if ((insidePane(start) || insidePane(a)) && (!dashed || j % 5 != 0) && (!dim || j % 3)) {
                    Color col = dim ? tint(c, .31) : c;
                    if (!dashed && col.a > .5)
                        glowLine(start, a, 1.4, col);
                    else
                        line(start.x, start.y, a.x, a.y, 1.54, col);
                }
                if (editable && insidePane(a)) {
                    double d = hypot(x - a.x, y - a.y);
                    if (d < best) {
                        best = d;
                        hot = a;
                        u.hoverTime = t;
                    }
                }
                start = a;
            }
        };
        if (systemView) {
            auto onPath = [&](int k) { return project(cache.lunarTrack[k]); };
            double period = bodies[moonId].periodDays * 86400.;
            V from = onPath(0);
            for (int i = 1; i <= 360; ++i) {
                double t = period * i / 360.;
                V a = onPath(i);
                if (insidePane(a) && insidePane(from)) {
                    bool travelled = encounterMoon.patch.found && t < encounterMoon.event();
                    if (travelled || i % 4 != 0)
                        line(from.x, from.y, a.x, a.y, travelled ? 1.7 : 1.1,
                             travelled ? tint(violet, .71) : grid);
                }
                from = a;
            }
            V m = onPath(0);
            if (insidePane(m)) {
                dot(m.x, m.y, 5., quiet);
                circle(m.x, m.y, 8.5, grid);
                placeLabel(m, "此刻的月球", quiet);
            }
            if (encounterMoon.patch.found) {
                auto& pass = encounterMoon.patch;
                V m = project(pass.moon.r), q = project(pass.earth.r);
                if (insidePane(m)) {
                    circle(m.x, m.y, px * lunarBoundary, tint(violet, .39), 1., 86);
                    dot(m.x, m.y, 4.4, ivory);
                    circle(m.x, m.y, 8., violet);
                    placeLabel(m, "月球   +" + deltaTime(encounterMoon.event()), ivory);
                }
                if (insidePane(q)) {
                    diamond(q.x, q.y, 6., violet);
                    placeLabel(q, escape ? "切换地心" : "切换月心", violet, false);
                }
                V last = q;
                for (int i = 1; i <= cache.samples; ++i) {
                    V a = project(cache.transferred[i]);
                    if (insidePane(a) && insidePane(last))
                        glowLine(last, a, 1.87, violet);
                    last = a;
                }
                if (insidePane(last)) {
                    circle(last.x, last.y, 5., violet, 1.5);
                    placeLabel(last, (escape ? "近地   +" : "近月   +") + deltaTime(cache.arrival), ivory,
                               true);
                }
            }
        }
        arc(cache.path[0], link, false, true);
        if (valid && route.cost() > .01) {
            for (int i = 0; i < route.count; i++) {
                if (realistic) {
                    auto& fire = pred.program[i];
                    V from = project(cache.plot(pred.before[i].r, fire.wait)),
                      to = project(cache.path[i + 1].position[0]), mid = nodePos(i);
                    if (insidePane(from) && insidePane(to)) {
                        glowLine(from, mid, 3.3, ivory);
                        glowLine(mid, to, 3.3, ivory);
                    }
                }
                arc(cache.path[i + 1], i == route.count - 1 ? amber : tint(amber, .96), i < route.count - 1,
                    false);
            }
            if (!systemView && then.closed && then.eccentricity > .001) {
                for (int k : {-1, 1}) {
                    double dist = k < 0 ? then.high : then.low;
                    V a = project(unit(then.eccentric) * (k * dist));
                    if (!insidePane(a) || dist < cutoff)
                        continue;
                    dot(a.x, a.y, 3.3, amber);
                    placeLabel(a, number(k < 0 ? "Ap   %.0f km" : "Pe   %.0f km", dist - rad), amber, k < 0);
                }
            }
        }
        V portal = project((gate - core) * orbitalScale(g.attractor()));
        if (g.system && !nearMoon && !transit && insidePane(portal)) {
            circle(portal.x, portal.y, 8., violet);
            circle(portal.x, portal.y, 5., tint(violet, .56));
            placeLabel(portal, "虫洞", violet);
        }
        if (pred.gateAt >= 0. && (!u.continuous || realistic)) {
            V h = project(pred.portal);
            if (insidePane(h)) {
                diamond(h.x, h.y, 7., violet);
                placeLabel(h, "穿越   +" + deltaTime(pred.gateAt), violet, false);
            }
        }
        auto pos = project(cache.plot(p.r, 0)),
             dir = unit((project(cache.plot(p.r + p.v, 0)) - pos) * V(1., 1., 0.)), side = V(-dir.y, dir.x, 0.);
        if (insidePane(pos) && (!valid || !route.count || length(nodePos(u.node) - pos) > 30.)) {
            V tip = pos + dir * 10.;
            for (double s : {-1., 1.}) {
                V a = pos - dir * 7. + side * (s * 7.);
                glowLine(a, tip, 2., ivory);
                glowLine(a, pos - dir * 3., 1.5, ivory);
            }
            placeLabel(pos, "飞船", ivory, false);
        }
        if (u.hoverTime >= 0 && !u.drag) {
            dot(hot.x, hot.y, 4., ivory);
            placeLabel(hot, "+ " + deltaTime(u.hoverTime), ivory);
        }

        if (valid)
            for (int i = 0; i < route.count; i++) {
                V a = nodePos(i);
                if (!insidePane(a))
                    continue;
                if (i == u.node) {
                    auto axes = rtn(at[i]);
                    V directions[3] = {axes.along, axes.out, axes.normal};
                    for (int k = 0; k < 3; k++) {
                        V d = V(directions[k].Dot(ex), -directions[k].Dot(ey), 0.);
                        if (length(d) < .1)
                            d = V(.707, .707, 0.);
                        d = unit(d);
                        u.handles[k] = d;
                        for (int sign : {1, -1}) {
                            V v = d * double(sign), perp(-v.y, v.x, 0.);
                            V t = a + v * (k == 2 ? 79. : 62.);
                            if (!insidePane(t))
                                continue;
                            bool hover = hotspot(t.x - 12, t.y - 12, 24, 24, plotAxis + 2 * k + int(sign < 0));
                            auto c = axisCol[k];
                            glowLine(a + v * 14., t - v * 8., 1.3, tint(c, .85));
                            dot(t.x, t.y, 9., slate);
                            circle(t.x, t.y, 8.9, c, hover ? 2.75 : 1.2, 28);
                            line(t.x - 4., t.y, t.x + 4., t.y, 1.4, c);
                            if (sign > 0)
                                line(t.x, t.y - 4., t.x, t.y + 4., 1.4, c);
                        }
                    }
                }
                bool chosen = i == u.node;
                dot(a.x, a.y, 10., slate);
                circle(a.x, a.y, 10, chosen ? amber : ivory, 1.8);
                text(number("%d", i + 1), a.x, a.y - .7, 13.2, chosen ? amber : ivory, .5);
                hotspot(a.x - 11, a.y - 11, 22, 22, plotPick + i);
            }
    }
    marker(36, 38, 8.6, link);
    text(track     ? "地面航迹"
         : escape  ? "月球   /   地球"
         : transit ? "地球   /   月球"
                   : std::string(bodies[home(g.attractor())].name) + "   /   轨道",
         60, 37, 17.5, ivory);
    if (!g.attractor())
        button(pane - 252, 22, 121, 33, track ? "G   三维轨道" : "G   地面航迹", GLFW_KEY_G, track);

    if (!g.system && !ship.martian)
        button(pane - (nearMoon ? 257. : 390.), 22, 130., 33., nearMoon ? "5   近月制动" : "5   地月转移",
               GLFW_KEY_5, u.lunarCourse);
    button(pane - 119, 22, 98, 33, "O   返回", GLFW_KEY_O);
    if (!track) {
        tile(27, 71, 20, 1.7, link);
        text("当前轨道", 55, 71, 13., quiet);
        tile(27, 96, 20, 1.7, amber);
        text("变轨预报", 55, 96, 13., quiet);
        if (systemView) {
            tile(27, 121, 20, 1.7, violet);
            text(escape ? "地心段" : "月心段", 55, 121, 13, quiet);
        }
    } else {
        tile(177, 39, 20, 2., link);
        text("当前", 204, 38, 13., quiet);
        tile(269, 39, 20, 2., amber);
        text("预报", 296, 38, 13., quiet);
    }
    if (u.moonError || transit || nearMoon) {
        double y = height - 166.;
        if (u.moonError || (transit && !encounterMoon.patch.found)) {
            tile(26, y, 336, 46, slate);
            text(u.moonError ? (nearMoon ? "未找到可用的近月点或余量不足" : "请先建立低偏心地球轨道并检查燃料")
                             : "当前方案未进入月球引力区",
                 42, y + 23., 14., amber);
        } else if (escape) {
            auto geo = elements(encounterMoon.patch.earth, gravityKm(0));
            tile(26, y, 276., 56., slate);
            text(number("地球近地点   %.1f km", encounterMoon.floor), 42, y + 17., 15., violet);
            text("到达   +" + deltaTime(encounterMoon.event() + geo.toLow), 42, y + 40., 14., ivory);
        } else if (transit) {
            tile(26, y, 282, 56, slate);
            text(number("近月点   %.1f km", encounterMoon.floor), 42, y + 17., 15.,
                 encounterMoon.floor < lunarFloor ? danger : violet);
            text(number("制动预留   %.0f m/s", encounterMoon.capture), 42, y + 40., 14.,
                 route.cost() + encounterMoon.capture > budget ? danger : ivory);
        } else if (!now.closed) {
            tile(26, y, 238, 56, slate);
            text(number("近月点  %.1f km", now.low - rad), 42, y + 17., 15., violet);
            text("T − " + deltaTime(now.toLow), 42, y + 40., 14., ivory);
        }
    }
    tile(0., height - 95., pane, 95, slate);
    double w = pane - 94., y0 = height - 54.;
    tile(47., y0, w, 1.4, grid);
    for (int j = 0; j <= 40; j++) {
        double a = 47. + w * j / 40.;
        tile(a, y0 - 4, 1., j % 10 == 0 ? 14. : 7., tint(quiet, .7));
        if (j % 10 == 0)
            text(deltaTime(u.timeSpan * j / 40.), a, y0 + 24., 12.2, quiet, .5);
    }
    hotspot(33, y0 - 13, pane - 66, 27, plotTime);
    for (int i = 0; i < route.count; i++) {
        double a = 47. + w * route.burns[i].time / u.timeSpan;
        if (realistic) {
            auto& f = pred.program[i];
            tile(47. + w * f.wait / u.timeSpan, y0 - 3., std::max(1., w * f.duration / u.timeSpan), 6.,
                 tint(amber, .72));
        }
        diamond(a, y0, 6., i == u.node ? amber : ivory);
        tile(a - 1., y0 - 9., 2., 17., i == u.node ? amber : ivory);
    }
    if (encounterMoon.patch.found) {
        double crossX = 47. + w * encounterMoon.event() / u.timeSpan,
               endX = 47. + w * cache.arrival / u.timeSpan;
        tile(crossX, y0 - 1., endX - crossX, 2., violet);
        circle(crossX, y0, 5., violet, 1.8);
        dot(endX, y0, 4., ivory);
    }
    bool seeking = x >= 47 && x <= pane - 47 && fabs(y - y0) < 17. && valid && (!u.continuous || realistic) &&
                   !u.moonError;
    if (seeking) {
        double t = u.timelineTime();
        if (encounterMoon.patch.found)
            t = std::min(t, cache.arrival);
        double a = 47. + w * t / u.timeSpan;
        auto s = cache.sample(t);
        double alt = length(s.state.r) - bodies[home(s.primary)].radiusKm;
        bool ends =
            t > cache.endOfCoast || alt < safeHeight(s.primary) || (pred.gateAt >= 0. && pred.gateAt < t);
        tile(a, y0 - 10., 1.6, 20., ivory);
        if (!ends) {
            V q = project(s.plot);
            if (track) {
                V loc = earthFrame(g.earth).geographic(earthFrame(g.parkingEpoch()).global(unit(s.plot)));
                double lon = wrap(atan2(loc.z, loc.x) - t * (2. * pi * 1.002737909345833 / 86400.));
                double lat = asin(std::clamp(loc.y, -1., 1.));
                q = {cx + chartWidth * wrap(lon - u.trackLon) / (2. * pi),
                     cy + chartWidth * (u.trackLat - lat) / (2. * pi), 0.};
            }
            if (insidePane(q) && q.y < height - 103.) {
                circle(q.x, q.y, 11., s.firing ? amber : ivory, 1.65);
                dot(q.x, q.y, 3., ivory);
                if (systemView) {
                    V station = project(cache.moonAt(t));
                    if (insidePane(station)) {
                        dot(station.x, station.y, 5., quiet);
                        circle(station.x, station.y, 9., violet, 1.3);
                    }
                }
            }
        }
        std::string line = "+" + deltaTime(t) + "    " + bodies[home(s.primary)].name;
        if (!ends)
            line += number("    %.1f km    %.3f km/s    %.1f kg   %s", alt, length(s.state.v), s.fuel,
                           s.firing ? "点火" : "滑行");
        else
            line += pred.gateAt >= 0. && pred.gateAt < t ? "   经过虫洞" : "   已超出安全近轨";
        text(line, 34, y0 - 23., 14., s.firing ? amber : ivory);
    } else
        text("悬停预览    拖动时间轴调整点火时刻", 34, y0 - 22., 13., quiet);
    text(track ? "滚轮缩放    拖动平移    Home 复位" : "滚轮缩放    拖动旋转    Home 复位", pane - 24.,
         y0 - 22., 13., quiet, 1.);
    tile(pane, 0, 318, height, slate);
    tile(pane, 22, 1., height - 44, grid);
    double w2 = r - x0;
    auto stepper = [&](int k, double cy, const std::string& label, const std::string& value, Color col) {
        bool over = hotspot(x0 + 64., cy - 16., w2 - 130., 32., plotSlider + k);
        text(label, x0, cy, 14., col);
        tile(x0 + 66., cy - 15, w2 - 132., 30., over || u.row == k ? tint(col, .11) : tint(quiet, .05));
        text(value, x0 + 66. + (w2 - 132.) * .5, cy, 15., over ? col : ivory, .5);
        button(r - 62, cy - 15, 28, 30, "−", plotMinus + k);
        button(r - 29, cy - 15, 29, 30, "+", plotPlus + k);
    };
    if (escape) {
        text("地球近地点", x0, 34., 13, quiet);
        text("月球脱离", x0 + 139., 34., 13, quiet);
        text(number("%.1f km", encounterMoon.floor), x0, 61., 21., ivory);
        text(deltaTime(encounterMoon.event()), x0 + 139., 61., 18., violet);
        text(encounterMoon.floor < 100. ? "再入航线" : "掠过地球", x0, 94., 14., amber);
        text("飞行时间  " +
                 deltaTime(encounterMoon.event() + elements(encounterMoon.patch.earth, gravityKm(0)).toLow),
             r, 94., 14., quiet, 1.);
    } else if (transit && encounterMoon.patch.found) {
        double reserve = encounterMoon.capture;
        text("近月点", x0, 34., 13, quiet);
        text("制动预留", x0 + 139., 34., 13, quiet);
        text(number("%.1f km", encounterMoon.floor), x0, 61., 21.,
             encounterMoon.floor < lunarFloor ? danger : ivory);
        text(number("%.0f m/s", reserve), x0 + 139., 61., 21.,
             reserve + route.cost() > budget ? danger : violet);
        text("进入月球引力区", x0, 94., 14., quiet);
        text("+" + deltaTime(encounterMoon.event()), r, 94., 14., quiet, 1.);
    } else {
        text(ship.martian ? "近火点" : nearMoon ? "近月点" : "近地点", x0, 34, 13, quiet);
        text(ship.martian ? "远火点" : nearMoon ? "远月点" : "远地点", x0 + 139., 34, 13, quiet);
        text(number("%.0f km", then.low - rad), x0, 61., 21, then.low < cutoff ? danger : ivory);
        text(then.closed ? number("%.0f km", then.high - rad) : "逃逸", x0 + 139., 61., 21, ivory);
        text(number("倾角  %.2f°", g.tiltToPrimary(then.normal) * 180 / pi), x0, 94., 14., quiet);
        text(then.closed ? "周期  " + deltaTime(then.period) : "开放轨道", r, 94., 14., quiet, 1.);
    }
    tile(x0, 116, w2, 1., grid);
    double pitch = (w2 - 12.) / 2.;
    button(x0, 133, pitch, 32, "1   双脉冲", GLFW_KEY_1);
    button(x0 + pitch + 12, 133, pitch, 32, "2   远点圆化", GLFW_KEY_2);
    button(x0, 172, pitch, 32, "3   变轨道面", GLFW_KEY_3);
    button(x0 + pitch + 12, 172, pitch, 32, nearMoon ? "6   地球返航" : "4   再入",
           nearMoon ? GLFW_KEY_6 : GLFW_KEY_4, u.earthCourse);
    if (u.earthCourse)
        stepper(4, 233., "近地高", number("%.1f km", u.returnHeight), violet);
    else if (transit && u.lunarCourse)
        stepper(4, 233., "近月高", number("%.0f km", u.lunarAltitude), violet);
    else
        stepper(4, 233., "目标高", number("%.0f km", u.transferHeight), amber);
    tile(x0, 260, w2, 1., grid);
    for (int j = 0; j < route.count; j++)
        button(x0 + j * 54., 277, 49, 33, number("%02d", j + 1), plotPick + j, j == u.node);
    if (route.count < 3)
        button(x0 + route.count * 54., 277, 48, 33, "+ N", GLFW_KEY_N);
    if (route.count)
        button(r - 80, 277, 80, 33, "移除", GLFW_KEY_DELETE);
    if (route.count) {
        auto& b = route.burns[u.node];
        stepper(0, 340., "节点", "+" + deltaTime(b.time), quiet);
        const char* name[] = {"切向", "径向", "法向"};
        for (int j = 0; j < 3; j++)
            stepper(j + 1, 382. + 42. * j, name[j], number("%+.1f m/s", b.dv[j]), axisCol[j]);
        if (realistic && route.cost() > .001) {
            auto s = pred.program[u.node];
            text("点火  +" + deltaTime(s.wait), x0, 502, 14., quiet);
            text(number("持续 %.2f s", s.duration), r, 502, 14., amber, 1.);
        } else
            text("拖动数值    ↑ ↓ 选择    ← → 微调", x0, 502, 13.5, quiet);
        button(x0, 522, pitch, 33, number("Shift   步长 %.0f", u.editStep), GLFW_KEY_LEFT_SHIFT);
        button(x0 + pitch + 12., 522, pitch, 33, u.continuous ? "B   持续推力" : "B   理想脉冲", GLFW_KEY_B,
               u.continuous);
    } else
        text("按 N 添加点火节点", x0, 370, 16, quiet);
    double b = height - 141;
    tile(x0, b, w2, 1., grid);
    text("Δv", x0, b + 26, 15., amber);
    text(number("%.0f  /  %.0f m/s", route.cost(), budget), r, b + 25, 17.,
         route.cost() > budget ? danger : ivory, 1.);
    double f = saturate(route.cost() / std::max(.01, budget));
    tile(x0, b + 45, w2, 3, tint(link, .25));
    tile(x0, b + 45, w2 * f, 3, route.cost() > budget ? danger : amber);
    bool good = valid && route.cost() <= budget && route.cost() > .001;
    const char* msg = !valid                  ? "轨迹中断，检查再入点"
                      : route.cost() > budget ? "推进剂不足"
                      : route.cost() < .001   ? "拖动手柄或选择上方预设"
                      : transit && encounterMoon.patch.found
                          ? (encounterMoon.floor < lunarFloor                ? "近月点过低"
                             : route.cost() + encounterMoon.capture > budget ? "制动燃料不足，预计飞掠"
                                                                             : nullptr)
                      : then.low < cutoff ? (nearMoon ? "将触及月面" : "将进入大气层")
                                          : nullptr;
    std::string reason;
    if (u.continuous && !realistic) {
        good = false;
        reason = pred.status == Projection::TooEarly    ? number("首节点至少延后至 %.1f s", pred.earliest)
                 : pred.status == Projection::Overlap   ? "点火重叠，请拉开节点"
                 : pred.status == Projection::OutOfFuel ? "推进剂不足"
                                                        : "轨迹与大气层相交";
    } else if (pred.gateAt >= 0.) {
        reason = "先经过虫洞  +" + deltaTime(pred.gateAt);
    }
    if (!reason.empty())
        msg = reason.c_str();
    if (u.moonError)
        msg = "已保留上次轨道，禁止执行";
    text(msg ? msg
             : number("点火后余量  %.0f kg", ship.mass() * exp(-route.cost() / ship.exhaust(g.boost)) -
                                                 (ship.mass() - ship.propellant)),
         x0, b + 67., 13.7, msg ? amber : quiet);
    if (good && !u.moonError)
        button(x0, b + 86, w2, 39, "Enter    执行变轨", GLFW_KEY_ENTER, true);
    else {
        tile(x0, b + 86, w2, 39, tint(grid, .49));
        text(u.moonError ? "求解失败   /   请调整方案" : "等待有效轨道", x0 + w2 * .5, b + 105, 15., quiet, .5);
    }
}

void Hud::drawPilot(const Game& g, const View& view, const Display& u) {
    auto& drive = g.flight;
    auto p = g.orbitState();
    double mu = gravityKm(g.attractor()), rad = bodies[home(g.attractor())].radiusKm;
    auto el = elements(p, mu);
    double y = height - 144, x = width * .5, mid = height * .5;
    shadeEdge(0, y - 16, 430, 160, tint(palette::night, .58), tint(palette::night, 0));
    const double speedW = digits(number("%.3f", length(p.v)), 40., y + 16., 23., ivory, 0.);
    text("km/s", 47. + speedW, y + 21., 14., ivory);
    text(number("高度  %.1f km", length(p.r) - rad), 292, y + 22., 14, link, 1.);
    tile(40, y + 44, 252, 1, grid);
    text(number("Pe   %.0f", el.low - rad), 40, y + 61., 14.,
         el.low - rad < safeHeight(g.attractor()) ? danger : quiet);
    text(el.closed ? number("Ap   %.0f", el.high - rad) : "逃逸", 165, y + 61., 14., quiet, .5);
    text(number("i  %.1f°", g.tiltToPrimary(el.normal) * 180 / pi), 291, y + 61., 14., quiet, 1.);
    text(number("Δv  %.0f m/s", drive.budget(g.boost)), 40, y + 89, 15., link);
    text(number("%.0f kg", drive.propellant), 291, y + 89, 14., ivory, 1);
    tile(40, y + 108, 252, 3, grid);
    tile(40, y + 108, 252. * drive.propellant / drive.kit.capacity(), 3, link);
    const double rightX = width - 347;
    shadeEdge(width - 430, y - 16, 430, 160, tint(palette::night, 0), tint(palette::night, .53));
    text(g.autoNav                 ? "接驳飞控"
         : drive.plan.armed        ? "程序变轨"
         : drive.transferWarp > 0. ? "转移滑行"
                                   : Orbit::modes[drive.hold],
         rightX + 16, y + 23., 18, link);
    bool poweredRun = drive.plan.armed && drive.plan.continuous;
    auto& current = drive.plan.program[0];
    bool on = poweredRun && current.wait <= 1.e-9;
    double throttle = on ? 1. : drive.throttle;
    double warp = on                        ? 6.
                  : poweredRun              ? std::clamp((current.wait - 1.) * 1.85, 1., drive.warpLimit())
                  : drive.transferWarp > 0. ? drive.warpLimit()
                  : g.autoNav               ? drive.coastRate
                                            : Orbit::rates[drive.warp];
    text(g.autoNav ? (g.toGate ? "虫洞入口" : "返航着陆") : number("油门  %02.0f%%", throttle * 100),
         width - 39, y + 23, 15, ivory, 1.);
    tile(rightX + 16, y + 43, 291, 2., grid);
    tile(rightX + 16, y + 43, 291. * throttle, 2., amber);
    if (drive.plan.armed && drive.plan.count) {
        auto b = drive.plan.burns[0];
        text(on ? number("关机  %.1f s", current.remaining)
                : "T − " + deltaTime(poweredRun ? current.wait : b.time),
             rightX + 16, y + 66, 18., amber);
        text(number("%.1f m/s", length(b.dv)), width - 39, y + 66., 15, ivory, 1);
        text(on ? "空格   关机" : "空格   取消点火", rightX + 16, y + 100, 14., quiet);
        if (poweredRun)
            text(number("%.1f / %.1f s", current.duration - current.remaining, current.duration), width - 39,
                 y + 100, 14., quiet, 1.);
    } else if (drive.transferWarp > 0.) {
        text(drive.lunar   ? "离开月球"
             : g.toEarth() ? "进入地球大气"
                           : "进入月球引力区",
             rightX + 16, y + 66., 15, quiet);
        text(deltaTime(drive.transferWarp), width - 39., y + 66., 15., amber, 1.);
        text("空格  结束加速    V  视角", rightX + 16., y + 101., 14., quiet);
    } else if (!u.expanded()) {
        if (g.approach.requested || g.autoNav)
            text(g.approach.requested ? "L   取消手动进近" : "F   取消接驳", rightX + 16., y + 75., 15., amber);
        else {
            // Actual radial velocity and remaining acceleration capability.
            double vertical = p.v.Dot(el.radial) * 1000.;
            text(number("升降   %+.1f m/s", vertical), rightX + 16., y + 69., 15.5, ivory);
            text(number("%.1f m/s²", throttle * drive.thrust(g.boost) / drive.mass()), width - 39., y + 69.,
                 15.5, link, 1.);
            if (throttle > .001)
                text("空格   切断推力", rightX + 16., y + 102., 14., amber);
        }
    } else {
        text(g.approach.requested ? "L 取消手动进近"
             : g.autoNav          ? "F 取消接驳"
                                  : "Tab 驾驶舱    W/S 油门    空格切断    V 视角",
             rightX + 16, y + 66, 14., quiet);
        text(g.autoNav                                  ? "O 轨道    M 星图"
             : drive.martian                            ? "L 手动下降   F 辅助   O 轨道   M 星图"
             : g.flight.kit.orbiter() && !g.rack.dorsal ? (g.hatchOpen ? "Y 关舱    O 轨道    J 巡航    M 星图"
                                                                       : "Y 开舱    O 轨道    J 巡航    M 星图")
             : g.system                                 ? "L 手动着陆   F 接驳   O 轨道   G 目标   M 星图"
                                                        : "O 轨道    F 接驳    G 目标    J 巡航    M 星图",
             rightX + 16, y + 101, 14., quiet);
    }
    double yc = height - 85.;
    auto marker = [&](V ray, double size, Color col, bool hollow) {
        double ux, uy;
        if (view.project(view.pos + ray * 120., ux, uy) && std::abs(ux) < .78 && std::abs(uy) < .62) {
            V a(x + x * ux, mid - mid * uy, 0);
            circle(a.x, a.y, size, col, 1.5, 28);
            for (int s : {-1, 1})
                line(a.x + s * size, a.y, a.x + s * (size + 7.), a.y, 1.5, col);
            if (hollow)
                line(a.x, a.y + size, a.x, a.y + size + 7., 1.5, col);
            else
                dot(a.x, a.y, 1.5, col);
        }
    };
    marker(unit(p.v), 8., link, true);
    marker(-unit(p.v), 8., amber, false);
    // Steering instruments live in the cabin frame, even with the
    // chase camera engaged or a side window selected.
    V bz = drive.attitude.turn({0., 0., -1.});
    double alt = asin(std::clamp(el.radial.Dot(bz), -1., 1.));
    V aim = g.aimingPoint() - g.ship.pos;
    if (drive.plan.armed && drive.plan.count) {
        auto& r = drive.plan;
        aim = r.continuous ? r.program[0].aim : rtn(kepler(p, r.burns[0].time, mu)).vector(r.burns[0].dv);
    }
    drawAttitude(x, yc, drive.attitude, el.radial, p.v, g.orbitPole(), aim, true, 51.);
    if (warp > 1. || u.expanded())
        text(number("%.0f×", warp), x - 68, yc - 13., 17., ivory, 1.);
    if (u.expanded())
        text(",  .  倍速", x - 68, yc + 12., 13., quiet, 1.);
    text(number("%+.1f°", alt * 180 / pi), x + 68, yc - 13., 15., ivory);
    text(u.trial && u.expanded() ? "俯仰  /  试飞" : "俯仰", x + 68, yc + 12., 13., quiet);
}
} // namespace tide
