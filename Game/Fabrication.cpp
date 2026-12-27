#include "Palette.h"
#include <cstdio>

namespace tide {
namespace {
using namespace palette;
template <class... A> std::string value(const char* format, A... a) {
    char str[140];
    std::snprintf(str, sizeof(str), format, a...);
    return str;
}
std::string weight(double kg) {
    if (kg < 1.e-8)
        return "0";
    if (kg < .001)
        return value("%.1f mg", kg * 1.e6);
    if (kg < 1.)
        return value("%.1f g", kg * 1000.);
    if (kg < 100.)
        return value("%.2f kg", kg);
    if (kg < 10000.)
        return value("%.1f kg", kg);
    return value("%.2f t", kg * .001);
}
} // namespace
void Worktable::select(int i) {
    selection = std::clamp(i, 0, 4);
    boost = false;
    spin = selection == 4 ? .77 : selection == 1 ? 2.5 : 2.28;
    tilt = selection == 2 ? .60 : selection == 1 ? .461 : .326;
    magnify = selection == 1 ? 1.48 : 1.36;
}
void Worktable::action(Game& g, int k) {
    if (k == GLFW_KEY_E || k == GLFW_KEY_ESCAPE) {
        g.command(Command::Use);
        return;
    }
    if (k >= workStep && k < workStep + 5)
        return select(k - workStep);
    if (k == GLFW_KEY_UP || k == GLFW_KEY_W)
        return select((selection + 4) % 5);
    if (k == GLFW_KEY_DOWN || k == GLFW_KEY_S)
        return select((selection + 1) % 5);
    if (k == GLFW_KEY_HOME)
        return select(g.stage);
    if (selection == 4) {
        if (k == GLFW_KEY_TAB || k == GLFW_KEY_RIGHT || k == GLFW_KEY_LEFT)
            boost = !boost;
        if (k == workDrive || k == workDrive + 1)
            boost = k == workDrive + 1;
    }
    if (k == GLFW_KEY_ENTER) {
        if (selection != g.stage)
            return select(g.stage);
        k = boost ? GLFW_KEY_2 : GLFW_KEY_1;
    }
    if (k != GLFW_KEY_1 && !(k == GLFW_KEY_2 && g.stage == 4))
        return;
    bool fast = k == GLFW_KEY_2;
    if (selection != g.stage)
        select(g.stage);
    boost = fast;
    int before = g.stage;
    g.command(fast ? Command::BoostBuild : Command::Build);
    if (g.stage != before && g.factory)
        select(g.stage);
}

void Hud::drawFabricator(const Game& g, const Display& ui) {
    const auto& t = ui.table;
    int index = t.selection >= 0 ? t.selection : std::clamp(g.stage, 0, 4);
    bool fast = index == 4 && t.boost, active = index == g.stage;
    auto& recipe = plans[index];
    auto bill = recipe.bill(fast);
    auto& stock = g.work.store;
    int gap = stock.shortOf(bill);
    bool ready = gap < 0;
    double litres = recipe.litres() + (fast ? 5. : 0.);
    double left = 235., right = width - 311., span = right - left;
    double cx = (left + right) * .5, shelf = height - 173., y0 = (height - 700.) * .5;
    plinth(left, right, shelf);
    engine->displayPart(g, scanHull, {}, {}, t.spin, t.tilt, t.magnify, int((left + 6.) * scale),
                        int((height - shelf + 36.) * scale), int((span - 12.) * scale),
                        int((shelf - 82.) * scale), nullptr, index + int(fast));
    glViewport(0, 0, int(std::lround(width * scale)), int(std::lround(height * scale)));
    // Assembly, viewing and purchasing use the same plan and element weights.
    tile(left, 0., 1., height, rule);
    tile(right, 0., 1., height, rule);
    text("泊位制造台", 26., y0 + 35., 21., white);
    text(value("%d / 5", g.stage), left - 26., y0 + 36., 15., ice, 1.);
    text("装配顺序", 26., y0 + 86., 14., muted);
    for (int i = 0; i < 5; ++i) {
        double y = y0 + 140. + i * 85.;
        bool chosen = i == index, done = i < g.stage, here = i == g.stage;
        bool over = hotspot(12., y - 37., left - 24., 74., workStep + i);
        if (chosen || over)
            tile(12., y - 37., left - 24., 74., chosen ? selected : rule);
        if (chosen)
            tile(12., y - 37., 2., 74., ice);
        if (i != 4)
            tile(39., y + 13., 1., 59., rule);
        if (done) {
            line(32., y, 38., y + 5., 2., ice);
            line(38., y + 5., 48., y - 6., 2., ice);
        } else if (here)
            marker(39., y, 8.4, amber);
        else
            circle(39., y, 4.1, rule, 1.6);
        text(plans[i].name, 68., y - 11., 17., chosen || here || over ? white : muted);
        text(done   ? "已安装"
             : here ? "待制造"
                    : value("第 %d 步", i + 1),
             68., y + 15., 13., here ? amber : muted);
        text(value("%.1f L", chosen ? litres : plans[i].litres()), left - 23., y + 15., 13.,
             chosen ? ice : muted, 1.);
    }
    text("↑ ↓    预览部件", 26., height - 148., 14., muted);
    button(18., height - 110., left - 36., 38., "Home   当前工序", GLFW_KEY_HOME);
    button(18., height - 61., left - 36., 39., "E     离开", GLFW_KEY_E);
    text(recipe.name, left + 26., 34., 23., white);
    text(weight(bill.mass()), right - 26., 34., 18., ice, 1.);
    text("拖动旋转     滚轮缩放", cx, shelf - 26., 13., muted, .5);
    tile(left + 24., shelf, span - 48., 1., rule);
    const char* help[] = {"装好接管器后，按 C 连接港区无人车。", "含 1.63 kg 飞行器及地面站。按 V 接入无人机。",
                          "飞船骨架将送到发射泊位，下一步安装密封舱。", "装好密封舱和推进器后即可升空。",
                          "选择推力和排气速度，完成后可在泊位用 U 改装。"};
    text(help[index], left + 26., shelf + 28., 16., white);
    if (index == 4) {
        double buttonW = (span - 64.) * .5;
        button(left + 26., shelf + 54., buttonW, 42., "标准    408 kN", workDrive, !fast);
        button(right - buttonW - 26., shelf + 54., buttonW, 42., "加力    615 kN", workDrive + 1, fast);
    } else {
        text("结构件", left + 26., shelf + 72., 14., muted);
        text(value("%.2f L", recipe.frame), left + 101., shelf + 72., 21., ice);
        text("机电件", cx + 10., shelf + 72., 14., muted);
        text(value("%.2f L", recipe.electronics), cx + 78., shelf + 72., 21., ice);
    }
    if (!active) {
        text(index < g.stage ? "已完成此工序" : "需先完成前序装配", left + 26., shelf + 131., 15., muted);
        button(right - 240., shelf + 109., 214., 44., "Enter    回到当前工序", GLFW_KEY_HOME, true);
    } else {
        std::string hint;
        if (!ready) {
            auto source = g.goal();
            if (source.type == Target::Node)
                hint = value("%s    %.0f m", source.name, length(source.pos - g.body.pos));
            else
                hint = fast && g.canBuild() ? "标准型材料足够" : "可拆解设备或到野外采矿";
        } else if (index == 4)
            hint = "Tab   切换      1 标准    2 加力";
        else
            hint = "1    或    Enter    确认";
        text(hint, left + 26., shelf + 131., 15., ready ? muted : amber);
        if (ready)
            button(right - 239., shelf + 109., 213., 44.,
                   fast ? "2    制造加力型" : "1    制造" + std::string(recipe.name),
                   fast ? GLFW_KEY_2 : GLFW_KEY_1, true);
        else
            button(right - 239., shelf + 109., 213., 44., "E    返回采集", GLFW_KEY_E);
    }
    double x = right + 22., end = width - 24.;
    text("元素储备", x, y0 + 35., 18., white);
    text(weight(stock.mass()), end, y0 + 35., 18., ice, 1.);
    tile(x, y0 + 64., end - x, 1., rule);
    text("元素", x, y0 + 90., 14., muted);
    text("需要", x + 145., y0 + 90., 14., muted, 1.);
    text("可用", end, y0 + 90., 14., muted, 1.);
    for (int i = 0; i < Elements; ++i) {
        double y = y0 + 130. + i * 38.;
        double need = bill.kg[i], have = stock.kg[i];
        bool missing = have < need * (1. - 1.e-11);
        text(symbol[i], x, y, 16., missing ? amber : ice);
        tile(x + 32., y - 2., 34., 3., rule);
        tile(x + 32., y - 2., 34. * saturate(have / std::max(need, 1.e-16)), 3., missing ? amber : ice);
        text(weight(need), x + 145., y, 14., white, 1.);
        text(weight(have), end, y, 14., missing ? amber : muted, 1.);
    }
    tile(x, y0 + 587., end - x, 1., rule);
    text(ready ? "扣除后剩余" : "优先补足", x, y0 + 618., 15., muted);
    text(ready ? weight(std::max(0., stock.mass() - bill.mass()))
               : std::string(symbol[gap]) + "    " + weight(bill.kg[gap] - stock.kg[gap]),
         end, y0 + 618., 18., ready ? ice : amber, 1.);
    text("电芯每地球时补充一枚，上限四枚", x, y0 + 670., 14., muted);
}
} // namespace tide
