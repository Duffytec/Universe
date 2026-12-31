#include "Palette.h"
#include <cstdio>
namespace tide {
namespace {
using Color = Hud::Color;
constexpr Color pale = palette::white, soft = palette::muted, teal = palette::ice, gold = palette::amber,
                low = palette::key, field = palette::night, rail = palette::panel;
Color tint(Color c, float a) {
    c.a = a;
    return c;
}
template <typename... Args> std::string str(const char* format, Args... args) {
    char b[192];
    std::snprintf(b, sizeof(b), format, args...);
    return b;
}
std::string mass(double kg) {
    if (kg == 0.)
        return "-";
    if (kg >= 1000.)
        return str("%.2f t", kg * .001);
    if (kg >= 1.)
        return str("%.2f kg", kg);
    if (kg > .000999)
        return str("%.2f g", kg * 1000.);
    return str("%.2g mg", kg * 1.e6);
}
std::string crop(std::string name, int n = 18) {
    size_t i = 0;
    for (int j = 0; i < name.size() && j < n; ++i)
        if ((uint8_t(name[i]) & 192) != 128)
            ++j;
    while (i < name.size() && (uint8_t(name[i]) & 192) == 128)
        ++i;
    if (i < name.size())
        return name.substr(0, i) + "...";
    return name;
}
bool matterChoice(int product) {
    return product <= Plate || product >= Custom;
}
} // namespace
void Printer::preview(const Game& g) const {
    if (!dirty)
        return;
    dirty = false;
    launch = {};
    selected = {};
    selected.id = std::max(subject, 0);
    assembly.clear();
    conflict = nullptr;
    if (subject < 0)
        return;
    conflict = g.prepare(order, selected, &assembly);
    if (assembly.empty())
        return;
    int key = subject ? subject : g.work.next;
    auto it = std::find_if(assembly.begin(), assembly.end(), [&](auto& p) { return p.id == key; });
    if (it == assembly.end() || it->base < -1) {
        assembly.clear();
        return;
    }
    int root = it->base;
    selected = *it;
    assembly.erase(
        std::remove_if(assembly.begin(), assembly.end(), [&](const auto& p) { return p.base != root; }),
        assembly.end());
    for (auto& p : assembly) {
        p.p = p.offset;
        p.pitch = p.bank = 0.;
        p.yaw = p.twist;
    }
    if (!conflict)
        launch = flotation(assembly);
}
void Printer::begin(Game& g, int focus) {
    active = true;
    report.clear();
    magnify = 1.;
    if (focus) {
        auto p = g.work.find(focus);
        select(g, p ? p->order.product : 0, focus);
    } else
        select(g, order.product >= g.work.count() ? Rover : order.product);
}
void Printer::select(const Game& g, int index, int item) {
    report.clear();
    auto reverse = [](int id) {
        return id == scanDonor - 1 || id == scanDonor - 4 || id == scanDonor - 12 || id == scanDonor - 14;
    };
    if (reverse(item)) {
        spin = 2.61;
        tilt = .432;
    } else if (reverse(subject)) {
        spin = -.62;
        tilt = .43;
    }
    subject = item;
    dirty = true;
    order.face = 0;
    order.along = order.across = 0.;
    order.product = std::clamp(index, 0, g.work.count() - 1);
    order.socket = Loose;
    order.scale = 1.;
    order.parent = 0;
    order.yaw = 0.;
    if (!item && order.product == Float)
        order.feed = Feed::Foam;
    if (!item && order.product >= Custom)
        order.feed = Feed::Aluminium;
    if (!item && (order.product == Girder || order.product == Plate))
        order.feed = Feed::Steel;
    if (auto* p = g.work.find(item))
        order = p->order;
    library = order.product >= Custom;
    magnify = 1.;
}
void Printer::destination(const Game& g, bool next) {
    if (order.socket < Roof) {
        order.parent = 0;
        return;
    }
    int nearest = 0, first = 0, after = 0;
    double best = 10.;
    for (auto& p : g.work.pieces) {
        if (p.site != g.site() || g.work.contains(subject, p.id))
            continue;
        double d = length(p.p - g.body.pos);
        if (d >= 10.)
            continue;
        if (!first)
            first = p.id;
        if (!after && p.id > order.parent)
            after = p.id;
        if (d < best) {
            best = d;
            nearest = p.id;
        }
    }
    order.parent = next ? (after ? after : first) : nearest;
}
void Printer::imported(Game& g, Blueprint d) {
    auto index = g.work.addDesign(std::move(d));
    if (index < 0) {
        report = "蓝图库已满   /   删除闲置蓝图";
        return;
    }
    if (active && (subject || !reveal)) {
        report = "蓝图已加入本地图库";
        return;
    }
    select(g, index);
    double size = length(g.work.recipe(order).size);
    if (size < .015 || size > 12.)
        order.scale = std::clamp(.65 / size, .00001, 10000.);
}
void Printer::action(Game& g, int k) {
    report.clear();
    reveal = false;
    dirty = true;
    if (k == GLFW_KEY_ESCAPE || k == GLFW_KEY_I || k == GLFW_KEY_E) {
        active = false;
        return;
    }
    if (g.mode != Mode::Foot && k != GLFW_KEY_X)
        return;
    if (k == GLFW_KEY_TAB) {
        if (subject) {
            select(g, order.product);
            return;
        }
        auto near = g.inspectable();
        if (near.empty()) {
            report = "请靠近要拆解的设备";
            return;
        }
        auto* p = g.closestPart();
        select(g, 0, p ? p->id : near.front());
        return;
    }
    if (k >= nearChoice && k < nearChoice + maxObjects + donorCount + 2) {
        auto near = g.inspectable();
        size_t i = k - nearChoice;
        if (i < near.size())
            select(g, 0, near[i]);
        return;
    }
    if (k >= designChoice && k < designChoice + Products) {
        select(g, k - designChoice);
        return;
    }
    if (k >= GLFW_KEY_1 && k <= GLFW_KEY_7) {
        select(g, k - GLFW_KEY_1);
        return;
    }
    if (k == GLFW_KEY_UP || k == GLFW_KEY_DOWN) {
        int sign = k == GLFW_KEY_UP ? -1 : 1;
        if (subject) {
            auto near = g.inspectable();
            if (!near.empty()) {
                int i = int(std::find(near.begin(), near.end(), subject) - near.begin()), n = int(near.size());
                select(g, 0, near[(i + n + sign) % n]);
            }
        } else
            select(g, (order.product + g.work.count() + sign) % g.work.count());
        return;
    }
    if (k == GLFW_KEY_X && subject) {
        if (g.reclaim(subject)) {
            active = false;
            subject = 0;
        } else
            report = g.message;
        return;
    }
    if (k == GLFW_KEY_DELETE && order.product >= Custom && !subject) {
        int product = order.product;
        for (auto& p : g.work.pieces)
            if (p.order.product == product) {
                report = "请先回收使用此蓝图的部件";
                return;
            }
        g.work.library.erase(g.work.library.begin() + product - Custom);
        for (auto& p : g.work.pieces)
            if (p.order.product > product)
                --p.order.product;
        select(g, 0);
        return;
    }
    if (subject < 0)
        return;
    if (k == GLFW_KEY_ENTER) {
        bool ok = subject ? g.relocate(subject, order) : g.print(order);
        if (ok) {
            active = false;
            subject = 0;
        } else
            report = g.message;
        return;
    }
    if (k == GLFW_KEY_F && orientable(order.product))
        order.face = (order.face + 1) % faces;
    if (k == GLFW_KEY_M)
        interval = (interval + 1) % 4;
    if (order.socket >= Hull) {
        if (k == GLFW_KEY_Z)
            order.along = order.across = 0.;
        int dx = (k == GLFW_KEY_D) - (k == GLFW_KEY_A);
        int dy = (k == GLFW_KEY_W) - (k == GLFW_KEY_S);
        auto shift = [&](double v, int n) {
            return std::clamp(round((v + n * increment()) * 1000.) / 1000., -6., 6.);
        };
        order.along = shift(order.along, dx);
        order.across = shift(order.across, dy);
    }
    if (k == GLFW_KEY_R || k == GLFW_KEY_Q)
        order.yaw = wrap(order.yaw + (k == GLFW_KEY_Q ? -1 : 1) * pi / 12.);
    if (k == GLFW_KEY_T || (k >= fitChoice && k < fitChoice + Sockets)) {
        order.along = order.across = 0.;
        order.socket = Socket(k == GLFW_KEY_T ? (int(order.socket) + 1) % Sockets : k - fitChoice);
        destination(g);
    }
    if (k == GLFW_KEY_G)
        destination(g, true);
    if (subject || !matterChoice(order.product))
        return;
    if (k >= feedChoice && k < feedChoice + printable)
        order.feed = Feed(k - feedChoice);
    if (k == GLFW_KEY_RIGHT || k == GLFW_KEY_LEFT)
        order.feed = Feed((int(order.feed) + (k == GLFW_KEY_RIGHT ? 1 : printable - 1)) % printable);
    if (k == GLFW_KEY_EQUAL || k == GLFW_KEY_KP_ADD)
        order.scale *= 1.1;
    if (k == GLFW_KEY_MINUS || k == GLFW_KEY_KP_SUBTRACT)
        order.scale /= 1.1;
    if (k == GLFW_KEY_LEFT_BRACKET)
        order.scale *= .5;
    if (k == GLFW_KEY_RIGHT_BRACKET)
        order.scale *= 2.;
    if (k == GLFW_KEY_0)
        order.scale = 1.;
    order.scale = std::clamp(order.scale, .00001, 10000.);
}
void Hud::drawPrinter(const Game& g, const Display& ui) {
    auto& b = ui.printer;
    b.preview(g);
    const auto& w = g.work;
    const auto& a = b.order;
    auto part = b.subject ? g.inspect(b.subject) : w.recipe(a);
    auto close = g.inspectable();
    double left = 246., right = width - 313., cx = (left + right) * .5, span = right - left;
    double base = height - 182., cy = (base + 62.) * .5;
    tile(0, 0, width, height, field);
    // A metric turntable occupies the central bay. Keep major controls on
    // the two edge rails and leave open space above the physical model.
    for (int j = 15; j >= 0; --j)
        dot(cx, cy, (base - 36.) * (.49) - j * 8., tint(teal, .008), 96);
    for (int k = -9; k <= 9; ++k) {
        double centre = cy + (base - 70.) * .31;
        line(cx + k * span * .045, centre - 94, cx + k * span * .088, centre + 51, .89, tint(soft, .12));
        if (k < 3)
            line(left, centre + (k + 2) * 11., right, centre + (k + 2) * 11., .89, tint(soft, .12));
    }
    for (int k = 0; k < 3; ++k) {
        double rx = std::min(span * .417, 236.) - k * 15.;
        for (int i = 0; i < 96; ++i) {
            double t = i * pi / 48., u = (i + 1) * pi / 48.;
            auto vertex = [&](double q) {
                return V(cx + cos(q) * rx, cy + (base - 70.) * .31 + sin(q) * rx * .172, 0.);
            };
            V p = vertex(t), q = vertex(u);
            line(p.x, p.y, q.x, q.y, k == 0 ? 1.3 : .7, tint(teal, i % 24 < 3 ? .64f : .19f));
        }
    }
    flush();
    points.clear();
    int wpx = int(std::lround(width * scale)), hpx = int(std::lround(height * scale));
    const auto& check = b.launch;
    auto marks = engine->displayPart(g, b.subject, a, b.assembly, b.spin + (a.socket < Hull ? a.yaw : 0.),
                                     b.tilt, b.magnify, int((left + 6) * scale),
                                     int((height - base + 7) * scale), int((span - 12) * scale),
                                     int((base - 69) * scale), nullptr, -1, check.hull() ? &check : nullptr);
    glViewport(0, 0, wpx, hpx);
    if (check.hull()) {
        double py = base - (a.socket >= Hull ? 74. : 34.);
        auto pip = [&](V point, Color col, bool gravity) {
            double x = left + 6 + (span - 12) * point.x, y = 62. + (base - 69) * point.y;
            if (x < left + 14 || x > right - 14 || y < 116 || y > py - 21)
                return;
            circle(x, y, 6.2, field, 3.8, 20);
            circle(x, y, 5.8, col, 1.7, 20);
            if (gravity) {
                tile(x - 7.9, y - .6, 15.8, 1.2, col);
                tile(x - .6, y - 7.9, 1.2, 15.8, col);
            } else
                diamond(x, y, 2.65, col);
        };
        if (check.floats())
            pip(marks.buoyancy, teal, false);
        pip(marks.mass, gold, true);
        bool small = span < 520.;
        double statusY = small ? py - 25 : py;
        if (small || b.stage || !b.report.empty())
            statusY = 128.;
        auto info = check.floats() ? str("载人吃水  %.0f mm    余量  %+.0f kg", check.draft * 1000.,
                                         check.capacity - check.mass)
                                   : str("载人超重  %.1f kg", check.mass - check.capacity);
        double labelY = small ? 151. : 128.;
        if (b.report.empty() && !b.stage) {
            tile(left + 16, statusY - 14, measure(info, 14) + 15, 27, tint(rail, .84f));
            text(info, left + 23, statusY, 14, check.floats() ? pale : gold);
        }
        if (check.obstructed || !check.floats() || check.risky()) {
            auto warning = check.obstructed    ? "座位被挡住"
                           : !check.floats()   ? "将下沉"
                           : check.gm < .056   ? "横稳性不足"
                           : check.offset < 0. ? "左侧偏重"
                                               : "右侧偏重";
            double x = right - 23, yy = small ? labelY : statusY;
            tile(x - measure(warning, 14) - 8, yy - 14, measure(warning, 14) + 16, 27, tint(rail, .87f));
            text(warning, x, yy, 14, gold, 1.);
        }
        text("重心", left + 24, labelY, 13, gold);
        if (check.floats())
            text("浮心", left + 65, labelY, 13, teal);
    }
    tile(0, 0, left, height, rail);
    tile(right, 0, width - right, height, rail);
    tile(left - 1, 0, 1, height, low);
    tile(right, 0, 1, height, low);
    bool remote = (g.mode == Mode::Car || g.mode == Mode::Drone) && b.subject <= scanDonor &&
                  b.subject > scanDonor - donorCount;
    icon(remote ? Symbol::Radio : Symbol::Cargo, 34., 33., 10.5, teal);
    text(remote ? "远程扫描" : "打印机", 55., 33., 20., pale);
    button(151, 16, 76, 33, "I   返回", GLFW_KEY_I);
    int n = w.count();
    bool drawing = b.subject == 0;
    bool neutral = b.subject < 0;
    int builtins = Custom;
    auto row = [&](int j, std::string name, int code, bool focus, std::string key) {
        double y = 77 + j * (drawing ? std::min(34., (height - 214.) / 15.) : 34.);
        bool over = hotspot(14, y - 16, 216, 32, code);
        if (focus || over) {
            tile(14, y - 16, 216, 32, tint(teal, focus ? .146f : .085f));
            tile(14, y - 16, 2.5, 32, teal);
        }
        text(key, 28, y, 13.5, focus ? teal : soft);
        text(crop(name, 15), 60, y, 15.6, focus ? teal : pale);
    };
    if (drawing) {
        for (int i = 0; i < builtins; ++i) {
            Order o;
            o.product = i;
            row(i, w.recipe(o).name, designChoice + i, drawing && a.product == i, str("%d", i + 1));
        }
        double mid = 77 + 7.2 * std::min(34., (height - 214.) / 15.);
        tile(21, mid - 20, 203, 1, low);
        text(str("本地蓝图     %d / %d", n - Custom, maxBlueprints), 24, mid, 14, soft);
        if (n == Custom) {
            shadeEdge(19., mid + 24., 203., 99., tint(teal, .062), tint(teal, .018), true);
            icon(Symbol::Down, 47., mid + 48., 10., teal);
            text("拖入模型", 69., mid + 48., 17.5, pale);
            text("STL    OBJ    STEP    BLEND", 35., mid + 78., 13.4, teal);
            text("只读取本地文件", 35., mid + 104., 13.5, soft);
        } else
            for (int i = Custom; i < n; ++i)
                row(i + 1, w.library[i - Custom].name, designChoice + i, drawing && a.product == i,
                    str("%02d", i - Custom + 1));
    }
    if (remote) {
        text(g.mode == Mode::Drone ? "无人机扫描" : "车辆扫描", 25, height - 123, 17, pale);
        auto point = g.active().pos;
        auto& node = nodes[scanDonor - b.subject];
        text(str("距离   %.2f m", node.distance(point + V(0., g.mode == Mode::Car ? .78 : 0., 0.))), 25,
             height - 87, 15, teal);
        text("I    返回驾驶", 25, height - 48, 15, soft);
    } else {
        if (b.stage)
            button(18, height - 108, 210, 38, "退格键    取消导入", GLFW_KEY_BACKSPACE);
        else
            button(18, height - 108, 210, 38, "B     导入示例安装座", GLFW_KEY_B);
        button(18, height - 60, 210, 38, drawing ? "Tab    附近实物" : "Tab    返回蓝图", GLFW_KEY_TAB,
               !drawing);
    }
    if (!drawing) {
        int current = int(std::find(close.begin(), close.end(), b.subject) - close.begin());
        int first = std::max(0, current - 11);
        for (int j = first; j < int(close.size()) && j - first < 14; ++j) {
            int id = close[j];
            auto p = g.inspect(id);
            row(j - first, p.name, nearChoice + j, id == b.subject,
                id > 0   ? str("%02d", id)
                : remote ? "X"
                         : "E");
        }
        if (close.size() > 14)
            text("上下键浏览全部", 26, height - 149, 14, soft);
    }
    text(crop(part.name, 21), left + 26, 36, 22, pale);
    if (drawing && a.product >= Custom)
        button(right - 111, 19, 92, 32, "删除蓝图", GLFW_KEY_DELETE);
    else if (b.subject)
        text(str("ID  %03d", std::abs(b.subject)), right - 23., 37., 14., soft, 1.);
    if (length(part.size) > 0) {
        V d = mountSize(part.size, a.face) * 1000.;
        text(str("%.1f  x  %.1f  x  %.1f  mm", d.x, d.y, d.z), left + 26, 67, 14, soft);
    }
    if (!neutral && a.socket >= Hull) {
        double x = left + 22, y = base - 47, dx = (span - 44.) / 8.;
        button(x, y, dx - 2., 32, "A", GLFW_KEY_A);
        text(str("%+.0f", a.along * 1000.), x + dx * 1.5, y + 16, 14, teal, .5);
        button(x + dx * 2., y, dx - 2., 32, "D", GLFW_KEY_D);
        button(x + dx * 3., y, dx - 2., 32, "S", GLFW_KEY_S);
        text(str("%+.0f", a.across * 1000.), x + dx * 4.5, y + 16, 14, teal, .5);
        button(x + dx * 5., y, dx - 2., 32, "W", GLFW_KEY_W);
        button(x + dx * 6., y, dx * 2. - 2., 32, str("M  %.0f mm", 1000. * b.increment()), GLFW_KEY_M);
        text("Z  居中", right - 24, 66, 13, soft, 1.);
    } else if (!check.hull())
        text("拖动旋转    滚轮缩放", right - 23, base - 26, 13, soft, 1.);
    if (!neutral) {
        if (orientable(a.product))
            button(left + 23., 88, 99, 31, str("F   %s", orientations[a.face]), GLFW_KEY_F);
        if (b.assembly.size() > 1 || a.socket == Hull) {
            double kg = 0.;
            for (auto& item : b.assembly)
                kg += item.kg;
            text(str("%s  %d   /   %s",
                     b.selected.onboard() ? (g.rackFor(b.assembly).inside ? "舱内"
                                             : g.flight.kit.imported()    ? "外置架"
                                                                          : "货架")
                                          : "组合",
                     int(b.assembly.size()), mass(kg).c_str()),
                 right - 23, 104, 14, b.conflict ? gold : teal, 1.);
        }
        if (b.subject > 0 && b.conflict && b.report.empty())
            text(b.conflict, left + 22, base - 74, 15, gold);
    }
    bool drawingInfo = drawing && a.product >= Custom && b.report.empty() && !b.stage && b.magnify <= 1.;
    if (!b.report.empty() || b.stage || drawingInfo) {
        const char* labels[] = {"", "读取本地设计", "转换实体", "检查封闭性", "生成显示网格"};
        auto msg =
            b.stage ? std::string(labels[std::clamp(b.stage, 0, 4)]) + "    /    Esc  后台继续" : b.report;
        if (drawingInfo) {
            const auto& item = w.library.at(a.product - Custom);
            auto copies = unsigned(item.mesh->copies()), faces = unsigned(item.mesh->indices.size() / 3);
            msg = copies > 1 ? str("源网格 %u 面    /    %u 组 × %u 面", item.faces, copies, faces)
                             : str("源网格 %u 面    /    近景 %u 面", item.faces, faces);
        }
        double x = left + 19, y = base - 74;
        tile(x, y - 17, measure(msg, 14) + 23, 34, tint(rail, .96));
        text(msg, x + 11, y, 14, drawingInfo ? teal : gold);
    }

    tile(left + 22, base, span - 44, 1, low);
    double x = left + 22, dx = (span - 44) / 4.;
    if (!neutral) {
        auto feed = a.feed;
        bool editable = matterChoice(a.product) && drawing;
        if (editable) {
            button(x, base + 14, 34, 35, "<", GLFW_KEY_LEFT);
            text(feeds[int(feed)].name, x + dx * .93, base + 31, 16, teal, .5);
            button(x + dx * 1.86 - 34, base + 14, 34, 35, ">", GLFW_KEY_RIGHT);
            button(x + dx * 2, base + 14, 35, 35, "-", GLFW_KEY_MINUS);
            button(x + dx * 2 + 41, base + 14, dx * 2 - 82, 35, str("%.3g x", a.scale), GLFW_KEY_0);
            button(x + dx * 4 - 35, base + 14, 35, 35, "+", GLFW_KEY_EQUAL);
        } else {
            text(matterChoice(a.product) ? feeds[int(feed)].name : "多材料装配", x + 4, base + 32, 16, teal);
            text(a.product == JetPod      ? "E   登船    B   接电"
                 : a.product == Rover     ? "C    接入驾驶"
                 : a.product == Collector ? "近场光伏充电"
                 : a.product == DroneBay  ? "无人机补能"
                                          : "可移动现有部件",
                 x + dx * 4 - 2, base + 32, 14, soft, 1.);
        }
        for (int i = 0; i < Sockets; ++i) {
            double w = (span - 44) / Sockets;
            button(x + i * w, base + 65, w - 3, 36, fittings[i], fitChoice + i, int(a.socket) == i);
        }
        button(x, base + 117, 42, 36, "Q", GLFW_KEY_Q);
        text(str("%+.0f deg", a.yaw * 180. / pi), x + 96, base + 135, 14, pale, .5);
        button(x + 151, base + 117, 42, 36, "R", GLFW_KEY_R);
        if (a.socket >= Roof)
            button(right - 216, base + 117, 194, 36,
                   a.parent ? str("G   上级    %02d", a.parent) : "G   选择上级", GLFW_KEY_G);
        else if (ui.trial && drawing && a.product == JetPod && a.socket == Loose && !g.site() && !g.outpost() &&
                 flat(g.body.pos, initial) < 55. && g.body.pos.x > -11.)
            button(right - 216, base + 117, 194, 36, "Y   去下水坡", GLFW_KEY_Y);
        else if (a.product == JetPod && a.socket == Loose)
            text("朝向水面放置", right - 24, base + 135, 14, soft, 1.);
        else
            text(a.socket == Hull    ? "变轨预算按总载荷更新"
                 : a.socket == Fixed ? "固定在当前地表"
                                     : "放在视线正前方",
                 right - 24, base + 135, 14, soft, 1.);
    } else {
        text("用料估算", x, base + 23, 16, pale);
        auto rowPart = [&](int i, Constituent m) {
            double dx = (span - 44.) / 2.;
            double u = x + (i % 2) * dx;
            double y = base + 49 + 26 * (i / 2);
            text(feeds[int(m.feed)].name, u, y, 14., soft);
            text(str("%.2f L", m.litres), u + dx - 20., y, 14., teal, 1.);
        };
        if (b.subject == scanEV) {
            for (int i = 0; i < int(roadMaterials.size()); i++)
                rowPart(i, roadMaterials[i]);
            text("拆车后可打印勘探车", x, base + 156, 14., gold);
        } else if (b.subject == scanHull) {
            auto m = g.flight.kit.material(g.boost);
            rowPart(0, {Feed::Frame, m.frame});
            rowPart(1, {Feed::Circuit, m.wiring});
            text("拆船后需重新组装再升空", x, base + 112, 15., gold);
        } else if (b.subject <= scanDonor && b.subject > scanDonor - int(nodes.size())) {
            auto& item = nodes[scanDonor - b.subject];
            auto materials = item.materials();
            for (int i = 0; i < int(materials.size()); ++i)
                if (materials[i].litres > 0.)
                    rowPart(i, materials[i]);
            text("回收后按元素质量入库", x, base + (item.roadRatio > 0 ? 156 : 134), 15., gold);
        }
    }
    double sx = right + 22, tx = width - 22;
    text(part.litres < .1 ? str("%.2f mL", part.litres * 1000.) : str("%.3f L", part.litres), sx, 39, 21, pale);
    text(mass(part.bill.mass()), tx, 39, 20, teal, 1.);
    text("材料体积", sx, 70, 14, soft);
    text("质量", tx, 70, 14, soft, 1.);
    tile(sx, 96, tx - sx, 1, low);
    text("元素", sx, 121, 14, soft);
    text(drawing ? "需要" : "回收", sx + 151, 121, 14, soft, 1.);
    text("库存", tx, 121, 14, soft, 1.);
    const double totalMass = std::max(1.e-18, part.bill.mass());
    for (int i = 0; i < Elements; ++i) {
        double y = 156. + i * 30.;
        double amount = part.bill.kg[i], stored = w.store.kg[i];
        bool lowStock = drawing && amount > stored + 1.e-9;
        auto c = lowStock ? gold : amount > 0. ? teal : soft;
        if (lowStock)
            shadeEdge(sx - 8., y - 14., tx - sx + 15., 28., tint(gold, .094), tint(gold, .011));
        text(symbol[i], sx, y, 15.6, c);
        tile(sx + 29, y - 2, 39, 4, low);
        tile(sx + 29, y - 2, 39 * sqrt(amount / totalMass), 4, c);
        text(mass(amount), sx + 151, y, 15, lowStock ? gold : pale, 1.);
        text(mass(stored), tx, y, 14, soft, 1.);
    }
    tile(sx, 517, tx - sx, 1, low);
    text("总储备", sx, 543, 15, soft);
    text(mass(w.store.mass()), tx, 543, 17, pale, 1.);
    if (drawing) {
        int missing = w.store.shortOf(part.bill);
        const auto* why = b.conflict;
        text(why ? (missing >= 0 ? str("缺 %s    %s", symbol[missing],
                                       mass(part.bill.kg[missing] - w.store.kg[missing]).c_str())
                                 : why)
                 : str("材料可制  %d  件", w.store.batches(part.bill)),
             sx, height - 106, 15, why ? gold : teal);
        button(sx, height - 75, tx - sx, 49, "Enter    打印", GLFW_KEY_ENTER, !why);
    } else {
        if (!neutral)
            button(sx, height - 122, tx - sx, 44, "Enter    重新装配", GLFW_KEY_ENTER, !b.conflict);
        button(sx, height - 70, tx - sx, 44, "X    拆解回收", GLFW_KEY_X, neutral);
    }
}
} // namespace tide
