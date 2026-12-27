#include "Palette.h"
#include <cstdio>
namespace tide {
namespace {
using palette::amber;
using palette::fade;
using palette::grid;
using palette::ice;
using palette::muted;
using palette::rule;
using palette::white;
template <class... T> std::string num(const char* f, T... args) {
    char b[90];
    std::snprintf(b, sizeof(b), f, args...);
    return b;
}
static_assert(Stick::A == GLFW_GAMEPAD_BUTTON_A && Stick::Start == GLFW_GAMEPAD_BUTTON_START &&
              Stick::West == GLFW_GAMEPAD_BUTTON_DPAD_LEFT && GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER == 5);
} // namespace
bool Stick::poll(bool cycle) {
    if (cycle || id < 0) {
        int after = id;
        disconnect();
        for (int k = 0; k <= GLFW_JOYSTICK_LAST; k++) {
            int candidate = (after + k + 1) % (GLFW_JOYSTICK_LAST + 1);
            if (!glfwJoystickPresent(candidate))
                continue;
            int count = 0;
            glfwGetJoystickAxes(candidate, &count);
            if (count < 4 && !glfwJoystickIsGamepad(candidate))
                continue;
            id = candidate;
            const char* guid = glfwGetJoystickGUID(id);
            signature = guid ? guid : "";
            if (!bound.empty() && signature != bound)
                defaults();
            const char* name = glfwJoystickIsGamepad(id) ? glfwGetGamepadName(id) : glfwGetJoystickName(id);
            label = name ? name : "USB";
            if (label.size() > 55) {
                size_t cut = 55;
                while (cut > 0 && (uint8_t(label[cut]) & 0xc0) == 0x80)
                    --cut;
                label.resize(cut);
                label += "…";
            }
            break;
        }
    }
    if (id < 0 || !glfwJoystickPresent(id)) {
        disconnect();
        return false;
    }
    const char* guid = glfwGetJoystickGUID(id);
    if (!guid || signature != guid) {
        disconnect();
        return false;
    }
    PadFrame frame;
    GLFWgamepadstate native{};
    if (glfwGetGamepadState(id, &native) == GLFW_TRUE) {
        frame.mapped = true;
        frame.size = 6;
        for (int j = 0; j < 6; ++j)
            frame.axes[j] = native.axes[j];
        for (int j = 0; j <= GLFW_GAMEPAD_BUTTON_LAST; ++j)
            if (native.buttons[j] == GLFW_PRESS)
                frame.buttons |= 1u << j;
    } else {
        int count = 0;
        auto axes = glfwGetJoystickAxes(id, &count);
        if (!axes || count < 4) {
            disconnect();
            return false;
        }
        frame.size = std::min(count, PadFrame::maxAxes);
        for (int j = 0; j < frame.size; ++j)
            frame.axes[j] = axes[j];
    }
    sample(frame);
    return present();
}
void Stick::configure(int key) {
    if (key == cyclePad || key == GLFW_KEY_P) {
        poll(true);
        return;
    }
    if (key == alignPad || key == GLFW_KEY_C) {
        calibrate();
        return;
    }
    if (key >= bindPad && key < bindPad + count) {
        bindAxis(key - bindPad);
        return;
    }
    if (key >= flipPad && key < flipPad + count) {
        if (!present())
            return;
        axis[key - flipPad].sign *= -1;
        bound = signature;
        learn = -1;
        calibration = Off;
        block();
        return;
    }
    if (key == GLFW_KEY_ENTER)
        key = settingPad;
    if (key == settingPad) {
        enabled = !enabled && usable() && calibration != Capture && learn < 0;
        block();
    }
    if (key == settingPad + 1 || key == settingPad + 2)
        dead = std::clamp(dead + (key == settingPad + 1 ? -1 : 1), 0, 30);
    if (key == settingPad + 3 || key == settingPad + 4)
        expo = std::clamp(expo + (key == settingPad + 3 ? -5 : 5), 0, 90);
    if (key == settingPad + 5 && present() && !device.mapped) {
        absolute = !absolute;
        bound = signature;
        enabled = false;
    }
    if (key == settingPad + 6) {
        defaults();
        enabled = false;
    }
    block();
}
void Hud::drawStick(const Stick& s, double x, double y) {
    double w = 640.;
    auto status = s.present() ? s.label : "未发现手柄   /   接入后按 P 检测";
    double size = std::clamp(330. / std::max(1., measure(status, 1.)), 10., 17.);
    text(status, x + 4., y + 21., size, s.present() ? white : muted);
    button(x + 348., y + 1., 122., 39., "P   切换设备", cyclePad);
    button(x + 480., y + 1., 151., 39., s.enabled ? "Enter   停用" : "Enter   启用", settingPad, s.enabled);
    const char* captions[] = {"油门", "横滚", "俯仰", "偏航"};
    const char* prompt[] = {"向上推油门", "向右横滚", "向前推俯仰", "向右偏航"};
    for (int i = 0; i < 4; ++i) {
        double top = y + 58. + 47. * i;
        text(captions[i], x + 4., top + 18., 16., white);
        button(x + 56., top, 116., 36., s.learn == i ? "移动摇杆" : num("轴   %02d", s.axis[i].source + 1),
               bindPad + i, s.learn == i);
        button(x + 180., top, 72., 36., s.axis[i].sign < 0 ? "反向" : "正向", flipPad + i);
        double cx = x + 411., mid = top + 18., v = s.value[i], extent = 132.;
        tile(cx - extent, mid - 1.5, extent * 2., 3., grid);
        for (int k = -4; k <= 4; ++k)
            tile(cx + extent * .25 * k, mid - (k == 0 ? 9. : 5.), 1., k == 0 ? 18. : 10., k ? rule : muted);
        tile(cx + std::min(0., extent * v), mid - 2.5, extent * std::abs(v), 5., ice);
        dot(cx + v * extent, mid, 4.7, s.ready ? amber : ice);
        text(num("%+.2f", v), x + w - 10., mid, 15., s.present() ? white : muted, 1.);
    }
    auto tuner = [&](double left, const char* name, int v, int key) {
        text(name, left, y + 275., 15., muted);
        button(left + 57., y + 256., 38., 38., "−", key);
        text(num("%d%%", v), left + 126., y + 275., 16., white, .5);
        button(left + 156., y + 256., 38., 38., "+", key + 1);
    };
    tuner(x + 4., "死区", s.dead, settingPad + 1);
    tuner(x + 219., "曲线", s.expo, settingPad + 3);
    button(x + 435., y + 256., 196., 38.,
           s.device.mapped ? "标准手柄  /  油门回中"
           : s.absolute    ? "遥控器  /  绝对油门"
                           : "遥控器  /  油门回中",
           s.device.mapped ? 0 : settingPad + 5, s.absolute);
    button(x + 4., y + 311., 172., 38., s.calibration == Stick::Capture ? "C   完成校准" : "C   校准中位和行程",
           alignPad);
    button(x + 185., y + 311., 112., 38., "恢复默认", settingPad + 6);
    auto hint = s.learn >= 0                      ? prompt[s.learn]
                : s.calibration == Stick::Capture ? "各轴推到两端，再按 C"
                : s.calibration == Stick::Invalid ? "行程不足，已保留原设置"
                : !s.present()                    ? "也支持 USB 模拟器遥控器"
                : !s.usable()                     ? "校准四个不同通道"
                : s.calibration == Stick::Done    ? "校准完成"
                : !s.enabled                      ? "点击轴号可重绑通道"
                : !s.neutral() ? (s.absolute ? "退出后对齐油门，其余回中" : "回中并松开按键后接管")
                               : "已就绪   /   退出设置生效";
    text(hint, x + 625., y + 330., 15., s.enabled && s.neutral() ? ice : amber, 1.);
    tile(x + 4., y + 371., 627., 1., rule);
    if (s.device.mapped || !s.present()) {
        text("四旋翼    左杆油门和偏航    右杆俯仰和横滚    X 模式    A 恢复定高", x + 4., y + 398., 15.,
             white);
        text("车辆       左杆转向    RT 加速    LT 刹车    按住 B 倒车    右杆环视", x + 4., y + 431., 15.,
             white);
        text("飞船       左杆油门    右杆转向    A 分级    B 切断或制动    Y 视角", x + 4., y + 464., 15.,
             white);
        text("先松开按键、双杆回中再按 C，之后走满行程。", x + 4., y + 499., 14., muted);
    } else {
        text("先选通道并按提示打杆，按输入方向自动识别轴号和正反。", x + 4., y + 398., 15., white);
        text("绝对油门可从最低位校准。接管时，将油门移到提示位置。", x + 4., y + 431., 15., white);
        text("自稳和角速率模式下，绝对油门直接给定推力比例。", x + 4., y + 464., 15., white);
        text("遥控器仅接管模拟轴，分级、模式切换和恢复定高仍用键盘。", x + 4., y + 499., 14., muted);
    }
}
} // namespace tide
