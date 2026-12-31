#include "Palette.h"
#include <cstdio>

namespace tide {
namespace {
const V finishes[GarageMenu::finishCount]{{.91, .938, .954},  {.451, .545, .64}, {.135, .165, .192},
                                          {.765, .066, .092}, {.99, .402, .094}, {.99, .801, .23},
                                          {.13, .57, .66},    {.151, .323, .702}};
constexpr int offset[] = {0, MotorSkin::Inspection, MotorSkin::Count, Game::garageCount};
constexpr const char* categories[] = {"公路", "特种", "飞行"};
const char* title(int i) {
    return i < MotorSkin::Count ? MotorSkin{}.fitted(i, {}).name() : Quad::fleet[i - MotorSkin::Count].name;
}
template <typename... A> std::string number(const char* format, A... args) {
    char label[128];
    std::snprintf(label, sizeof(label), format, args...);
    return label;
}
} // namespace
V GarageMenu::finish() const {
    return tintable() && paint >= 0 && paint < finishCount ? finishes[paint] : V{};
}
void GarageMenu::select(int type) {
    selected = std::clamp(type, 0, Game::garageCount - 1);
    recent[group()] = selected;
    notice.clear();
}
void GarageMenu::begin(const Game& g) {
    active = true;
    select(g.mode == Mode::Drone ? MotorSkin::Count + int(g.quad.type) : g.roadSkin().body());
    paint = -1;
    for (int i = 0; i < finishCount; ++i)
        if (g.roadSkin().paint() == finishes[i])
            paint = i;
    spin = 2.21;
    tilt = group() == 2 ? .374 : .227;
    magnify = 1.;
}
void GarageMenu::action(int k) {
    int t = group(), first = offset[t], n = offset[t + 1] - first;
    notice.clear();
    if (k == GLFW_KEY_ESCAPE || k == GLFW_KEY_BACKSPACE)
        active = false;
    else if (k >= vehicleChoice && k < vehicleChoice + Game::garageCount)
        select(k - vehicleChoice);
    else if (k >= vehicleGroup && k < vehicleGroup + 3)
        select(recent[k - vehicleGroup]);
    else if (k >= GLFW_KEY_1 && k <= GLFW_KEY_3)
        select(recent[k - GLFW_KEY_1]);
    else if (k >= vehiclePaint && k <= vehiclePaint + finishCount)
        paint = k - vehiclePaint - 1;
    else if (k == GLFW_KEY_TAB || k == GLFW_KEY_RIGHT || k == GLFW_KEY_D || k == GLFW_KEY_A ||
             k == GLFW_KEY_LEFT)
        select(recent[(t + ((k == GLFW_KEY_LEFT || k == GLFW_KEY_A) ? 2 : 1)) % 3]);
    else if (k == GLFW_KEY_UP || k == GLFW_KEY_W || k == GLFW_KEY_DOWN || k == GLFW_KEY_S)
        select(first + (selected - first + n + (k == GLFW_KEY_UP || k == GLFW_KEY_W ? -1 : 1)) % n);
    else if (k == GLFW_KEY_Z && tintable())
        paint = (paint + 2) % (finishCount + 1) - 1;
    else if (k == GLFW_KEY_R) {
        spin = 2.21;
        tilt = t == 2 ? .374 : .227;
        magnify = 1.;
    }
    if (t != group() && group() == 2 && tilt < .29)
        tilt = .37;
}

void Hud::drawGarage(const Game& g, const Display& ui) {
    using namespace palette;
    auto& a = ui.garage;
    const int t = a.group(), id = a.selected;
    const bool air = t == 2;
    const MotorSkin skin = g.roadSkin().fitted(id, a.finish());
    const auto& spec = Quad::fleet[air ? id - MotorSkin::Count : 0];
    const double left = 252., span = width - left, cx = left + span * .5;
    const double top = 91., base = height - 149., h = base - top, cy = top + h * .5;
    const double px = std::min(span * .42, h * .77);
    // A radial falloff and two ellipses under the actual driving mesh.
    // No sky, shadow map, off-screen city or saved render target.
    auto glow = [&](double x, double y, double w, double h, Color bright, Color rim) {
        Point centre(float(x), float(y), -1, 0, bright);
        auto p = Point(float(x + w), float(y), -1, 0, rim);
        for (int i = 1; i <= 64; ++i) {
            double b = i * pi / 32.;
            auto next = Point(float(x + w * cos(b)), float(y + h * sin(b)), -1, 0, rim);
            points.insert(points.end(), {centre, p, next});
            p = next;
        }
    };
    tile(0., 0., width, height, night);
    shadeEdge(left, 0., span, height, {.032, .054, .073, 1}, night, true);
    glow(cx, cy - 32., px * 1.72, h * .97, {.122, .225, .246, 1}, fade(night, 0.));
    // Project shadows in exactly the turntable camera used for the body.
    // The ground stays attached to the tyre hubs at every yaw and zoom.
    V centre;
    double diagonal = engine->scenes[g.site()].exhibit(g, scanEV, {}, {}, nullptr, id, centre, &skin);
    V z = forward(a.spin, -a.tilt), side = right(a.spin), up = side.Cross(z);
    double normal = air ? 1.42 : skin.bicycle() ? 1.38 : skin.plant() ? 1.35 : 1.57;
    auto& batches = engine->scenes[g.site()].moving;
    for (const auto& group : batches)
        for (const auto& instance : group)
            for (int corner = 0; corner < 8; ++corner) {
                F p = instance.center + instance.x * (corner & 1 ? .5f : -.5f) +
                      instance.y * (corner & 2 ? .5f : -.5f) + instance.z * (corner & 4 ? .5f : -.5f);
                V q{p.x, p.y, p.z};
                double extent = std::max(std::abs(q.Dot(side)) * h / (span - 4.), std::abs(q.Dot(up)));
                normal = std::min(normal, .244 * .916 * (q.Dot(z) + 2.42) / std::max(extent, 1.e-5));
            }
    double zoom = a.magnify * normal;
    auto project = [&](V p) {
        auto d = (p - centre) / diagonal;
        double scale = .5 * h * zoom / (.244 * (d.Dot(z) + 2.42));
        return V{cx + scale * d.Dot(side), cy - scale * d.Dot(up), 0.};
    };
    if (a.tilt > .025 && a.magnify <= 1.32) {
        double alpha = smooth((a.tilt - .025) * 6.) * smooth((1.32 - a.magnify) / .22);
        double y = air ? -spec.skids - diagonal * .163 : 0.;
        auto ellipse = [&](V centre, double w, double h, double amount, int n) {
            auto point = [&](V v, Color c) {
                auto q = project(v);
                return Point(float(q.x), float(q.y), -1, 0, c);
            };
            auto mid = point(centre, fade(Color{.001, .003, .006, 1}, amount * alpha));
            auto end = fade(night, 0.);
            auto prev = point(centre + V{w, 0., 0.}, end);
            for (int i = 1; i <= n; i++) {
                double t = 2. * pi * i / n;
                auto next = point(centre + V{w * cos(t), 0., h * sin(t)}, end);
                points.insert(points.end(), {mid, prev, next});
                prev = next;
            }
        };
        V floor{0., y, 0.};
        auto ground = project(floor);
        glow(ground.x, ground.y, px * 1.37, px * .35, fade(ice, .139 * alpha), fade(ice, 0.));
        if (air)
            ellipse(floor, .5 * diagonal, .5 * diagonal, .71, 48);
        else {
            V box = skin.size();
            ellipse(floor, box.x * .935, box.z * .777, .9, 64);
            ellipse(floor, box.x * .708, box.z * .628, .97, 64);
            const auto gear = Game::roadGear(skin);
            if (skin.plant()) {
                for (int sign : {-1, 1}) {
                    V mid{sign * Crawler::gauge, 0., -.09};
                    ellipse(mid, .459, 1.935, 1., 32);
                    for (double end : {-.67, .67})
                        ellipse(mid + V{0., 0., end}, .295, .974, 1., 24);
                }
            } else
                for (int k = 0; k < 4; k += skin.bicycle() ? 2 : 1) {
                    V hub = gear.hub(k);
                    hub.y = 0.;
                    ellipse(hub, gear.radius * (skin.bicycle() ? .46 : 1.22), gear.radius * 1.74, 1., 24);
                    ellipse(hub, gear.radius * (skin.bicycle() ? .21 : .76), gear.radius * 1.1, 1., 16);
                }
        }
    }
    tile(0., 0., left, height, {.023, .036, .049, .995});
    tile(left, 0., 1., height, rule);
    flush();
    points.clear();
    engine->displayPrepared(g, centre, diagonal, a.spin, a.tilt, zoom, int((left + 2.) * scale),
                            int((height - base) * scale), int((span - 4.) * scale), int(h * scale));
    glViewport(0, 0, int(std::lround(width * scale)), int(std::lround(height * scale)));
    // Navigation is anchored to the edges, leaving the model unobscured.
    icon(air ? Symbol::Rotor : Symbol::Wheel, 36, 43, 12., ice);
    text("车库", 61, 43, 23, white);
    for (int i = 0; i < 3; ++i) {
        double x = 20. + 72. * i;
        bool over = hotspot(x, 83, 68, 38, vehicleGroup + i);
        text(categories[i], x + 34., 101., 16., t == i ? ice : over ? white : muted, .5);
        tile(x, 123., 68., t == i ? 2. : 1., t == i ? ice : rule);
    }
    for (int i = offset[t]; i < offset[t + 1]; ++i) {
        double y = 165. + (i - offset[t]) * 51.;
        bool sel = i == id, over = hotspot(15, y - 22., left - 30., 45., vehicleChoice + i);
        if (sel || over) {
            shadeEdge(14., y - 22., left - 28., 45., sel ? fade(ice, .187) : fade(white, .09), fade(ice, .017));
            if (sel)
                tile(14., y - 22., 3., 45., ice);
        }
        text(number("%02d", i - offset[t] + 1), 28., y, 13.1, sel ? ice : muted);
        text(title(i), 63., y, 17.2, sel || over ? white : muted);
        if ((g.mode == Mode::Drone ? int(g.quad.type) + MotorSkin::Count : g.roadSkin().body()) == i)
            dot(left - 34., y, 3.1, ice, 12);
    }
    text("A  D    分组     W  S    选择", 25., height - 75., 14., muted);
    bool back = hotspot(15, height - 58., left - 30., 40., GLFW_KEY_ESCAPE);
    text("Esc    返回", 25., height - 36., 15.5, back ? ice : white);
    text(title(id), left + 39., 48., 31., white);
    text("拖动旋转     滚轮缩放     R 复位", width - 38., 45., 14.5, muted, 1.);
    tile(left + 38., base + 13., span - 76., 1., rule);
    if (a.tintable()) {
        const double x = cx - 4. * 35.;
        for (int i = -1; i < GarageMenu::finishCount; ++i) {
            double sx = x + (i + 1.) * 35., sy = base - 8.;
            bool selected = i == a.paint, hover = hotspot(sx - 16., sy - 16., 32., 32., vehiclePaint + i + 1);
            if (i < 0) {
                circle(sx, sy, 8.4, white, 1.1, 22);
                line(sx - 6., sy + 6., sx + 6., sy - 6., 1.2, white);
            } else {
                V c = finishes[i];
                dot(sx, sy, 9.5, {float(c.x), float(c.y), float(c.z), 1}, 28);
            }
            if (selected || hover)
                circle(sx, sy, 13.3, selected ? ice : muted, 1.55, 32);
        }
        text("Z    车漆", x - 34., base - 8., 14., muted, 1.);
    }
    auto d = skin.drive();
    double col = std::min(159., (span - 374.) / 4.);
    auto param = [&](int i, const char* caption, const std::string& value) {
        const double x = left + 40. + col * i;
        text(caption, x, base + 54., 14.4, muted);
        text(value, x, base + 87., 20., white);
    };
    if (air) {
        param(0, "质量", number("%.0f g", spec.mass * 1000.));
        param(1, "最大总推力", number("%.3g N", 4. * spec.peak));
        param(2, "推重比", number("%.2f", 4. * spec.peak / spec.weight));
        param(3, "巡航速度", number("%.1f m/s", spec.cruise));
    } else {
        param(0, skin.bicycle() ? "含骑手质量" : "整车质量", number("%.0f kg", d.kg));
        param(1, "峰值功率", number("%.3g kW", d.kW));
        param(2, "轮上扭矩", number("%.0f Nm", d.wheelTorque));
        param(3, "车长", number("%.2f m", skin.size().z));
    }
    if (!a.notice.empty() || !g.freeDrive) {
        std::string msg = !a.notice.empty() ? a.notice : "G    开启自由驾驶";
        label(msg, cx, top + 14., 16., amber, .5);
    }
    auto action = [&](double x, double w, int keyCode, const char* caption, bool primary) {
        bool over = hotspot(x, base + 51., w, 45., keyCode);
        tile(x, base + 51., w, 45., primary ? (over ? white : ice) : (over ? palette::selected : palette::key));
        text(caption, x + w * .5, base + 73., 16.8, primary ? night : ice, .5);
    };
    if (!g.freeDrive)
        action(width - 214., 176., GLFW_KEY_G, "G    自由驾驶", true);
    else {
        action(width - 322., 127., GLFW_KEY_J, air ? "J   自动飞行" : "J   自动驾驶", false);
        action(width - 184., 146., GLFW_KEY_ENTER, air ? "Enter    飞行" : "Enter    驾驶", true);
    }
}
} // namespace tide
