#include "Hud.h"
#include "Sound.h"
#include <chrono>
#include <cstdlib>
#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#endif
#include <fstream>
#include <iostream>
#include <iomanip>
#include <sstream>

using namespace tide;
namespace {
void capture(const std::string& name, int w, int h) {
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    std::vector<unsigned char> rgb(w * h * 3);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    std::ofstream out(name + ".ppm", std::ios::binary);
    out << "P6\n" << w << " " << h << "\n255\n";
    for (int y = h - 1; y >= 0; --y)
        out.write((char*)rgb.data() + y * w * 3, w * 3);
    if (!out)
        throw std::runtime_error("Cannot write screenshot");
}
Game scene(int n) {
    Game g;
    g.proper = 23;
    g.earth = 23;
    g.toastTime = 0;
    if (n == 1) {
        g.body = {{-4., 0, 12}, -.96, .07};
    }
    if (n == 2) {
        g.stage = 5;
        g.body = {{-3., 0, -22.}, .26, .035};
        g.taken = 255;
    }
    if (n == 3) {
        g.stage = 5;
        g.command(Command::Drone);
        g.drone = {{-41, 29, 42}, .53, -.35};
    }
    if (n == 4 || n == 5 || n == 6) {
        g.stage = 5;
        g.board();
        g.phase = Phase::Space;
        g.ship = {n == 4 ? landing : gate * .625 + landing * .375, 0, .268};
        g.toastTime = 0;
        if (n == 6) {
            g.cross(gate + unit(landing - gate) * throat, unit(gate - landing));
            g.flash = 0;
            g.toastTime = 0;
        }
    }
    if (n == 11) {
        g.returned = true;
        g.sampled = true;
        g.stage = 5;
        g.route = 2;
    }
    if (n == 17 || n == 18 || n == 19) {
        g.stage = 5;
        g.board();
        g.duration = n == 17 ? 1.7 : n == 18 ? 3.35 : 5.48;
        g.step({});
        g.toastTime = 0;
    }
    if (n == 20 || n == 21) {
        g.stage = 5;
        g.board();
        g.phase = Phase::Space;
        g.ship = {gate + unit(landing - gate) * (n == 20 ? 65. : 45.), 0, .268};
        g.toastTime = 0;
    }
    if (n == 16) {
        g.stage = 5;
        g.board();
        g.phase = Phase::Space;
        g.system = 0;
        g.trips = 2;
        g.toGate = false;
        g.ship = {{0, 210, -677}, pi, -.67};
        g.toastTime = 0;
    }
    if (n == 14 || n == 15) {
        g.stage = 5;
        g.system = 2;
        g.route = 2;
        g.trips = 3;
        g.returned = g.sampled = true;
        g.dock();
        g.toastTime = 0;
        if (n == 15) {
            g.mode = Mode::Drone;
            g.drone = {{-16, 16, 20}, 2.81, -.21};
        }
    }
    if (n == 9) {
        g.metal = 3;
        g.cell = 2;
        g.factory = true;
    }
    if (n == 12) {
        g.stage = 2;
        g.mode = Mode::Car;
        g.car.pos = {15, 0, -5};
    }
    if (n == 13) {
        g.body = {{-3, 0, -5.9}, -1.3, 0};
        g.stage = 4;
        g.cell = 3;
        g.metal = 1;
        g.factory = true;
    }
    if (n == 7 || n == 8) {
        g.stage = 5;
        g.system = 1;
        g.trips = 1;
        g.dock();
        g.toastTime = 0;
        if (n == 8)
            g.body = {{6.7, 0, 15}, pi - .02, .23};
    }
    return g;
}
} // namespace
namespace {
fs::path saveFolder() {
#ifdef _WIN32
    if (auto p = _wgetenv(L"LOCALAPPDATA"))
        return fs::path(p) / L"Duffytec" / L"Universe";
#else
    if (auto p = getenv("XDG_DATA_HOME"))
        return fs::path(p) / "Duffytec" / "Universe";
    if (auto p = getenv("HOME"))
        return fs::path(p) / ".local" / "share" / "Duffytec" / "Universe";
#endif
    return fs::current_path() / "records";
}
fs::path executable(char* arg) {
#ifdef _WIN32
    wchar_t path[32768];
    if (GetModuleFileNameW(nullptr, path, 32768))
        return fs::path(path).parent_path();
#elif defined(__linux__)
    if (fs::exists("/proc/self/exe"))
        return fs::read_symlink("/proc/self/exe").parent_path();
#endif
    return fs::absolute(arg).parent_path();
}
struct Controller {
    GLFWwindow* win;
    fs::path path;
    Display ui;
    Game game;
    std::unique_ptr<Game> suspended;
    bool fullscreen = false, first = true, readOnly = false;
    int wx = 0, wy = 0, ww = 0, wh = 0;
    double lastX = 0, lastY = 0;
    Controller(GLFWwindow* w, fs::path file) : win(w), path(std::move(file)) {}
    bool menu() const { return ui.map || ui.paused || game.factory; }
    void cursor() {
        glfwSetInputMode(win, GLFW_CURSOR, menu() ? GLFW_CURSOR_NORMAL : GLFW_CURSOR_DISABLED);
        first = true;
    }
    void store(bool manual) {
        if (suspended) {
            if (manual)
                game.say("试飞不写入存档   /   F6 返回");
            return;
        }
        if (readOnly) {
            if (manual)
                game.say("现有记录异常，已保留原文件");
            return;
        }
        if (!game.save(path)) {
            game.say("无法写入存档");
            return;
        }
        if (manual)
            game.say("已保存");
    }
    void resume() {
        if (suspended) {
            game.say("F6 退出试飞后再读档");
            return;
        }
        if (fs::exists(path)) {
            if (!game.load(path)) {
                readOnly = true;
                game.say("记录无法读取，已暂停自动保存");
            } else
                readOnly = false;
        } else
            game.say("尚无存档");
    }
    void toggleFullscreen() {
        fullscreen = !fullscreen;
        if (fullscreen) {
            glfwGetWindowPos(win, &wx, &wy);
            glfwGetWindowSize(win, &ww, &wh);
            GLFWmonitor* m = glfwGetPrimaryMonitor();
            auto v = glfwGetVideoMode(m);
            glfwSetWindowMonitor(win, m, 0, 0, v->width, v->height, v->refreshRate);
        } else
            glfwSetWindowMonitor(win, nullptr, wx, wy, ww, wh, 0);
        glfwSwapInterval(1);
        first = true;
    }
    void key(int k) {
        if (k == GLFW_KEY_F11) {
            toggleFullscreen();
            return;
        }
        if (k == GLFW_KEY_F6) {
            if (!suspended) {
                store(false);
                suspended = std::make_unique<Game>(std::move(game));
                game = Game();
                game.stage = 5;
                game.boost = true;
                game.taken = 31;
                game.board();
                game.phase = Phase::Space;
                game.ship = {landing, 0, asin(unit(gate - landing).y)};
                game.say("试飞   /   F 穿越虫洞，到达后再按 F 着陆");
            } else {
                game = std::move(*suspended);
                suspended.reset();
                game.say("已恢复原进度");
            }
            ui.trial = bool(suspended);
            ui.reset = ui.paused = ui.hidden = ui.map = false;
            cursor();
            return;
        }
        if (k == GLFW_KEY_F4) {
            if (ui.automatic) {
                ui.automatic = false;
                ui.quality = 2;
            } else if (ui.quality == 0) {
                ui.automatic = true;
                ui.quality = 2;
            } else
                ui.quality--;
            game.say(ui.automatic      ? "自动画质"
                     : ui.quality == 2 ? "高画质"
                     : ui.quality == 1 ? "均衡画质"
                                       : "节能画质");
            return;
        }
        if (ui.map) {
            if ((k == GLFW_KEY_1 || k == GLFW_KEY_2) && game.selectRoute(k == GLFW_KEY_1 ? 1 : 2)) {
                ui.map = false;
                cursor();
            }
            if (k == GLFW_KEY_M || k == GLFW_KEY_ESCAPE) {
                ui.map = false;
                cursor();
            }
            return;
        }
        if (ui.paused) {
            if (k == GLFW_KEY_N && !suspended) {
                if (ui.reset) {
                    std::error_code ec;
                    if (fs::exists(path, ec)) {
                        auto backup = path;
                        backup += "." +
                                  std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) +
                                  ".bak";
                        fs::copy_file(path, backup, ec);
                        if (ec) {
                            ui.paused = false;
                            ui.reset = false;
                            cursor();
                            game.say("备份失败，已保留记录");
                            return;
                        }
                    }
                    game = Game();
                    readOnly = false;
                    ui.paused = false;
                    ui.reset = false;
                    cursor();
                    store(false);
                } else
                    ui.reset = true;
            } else if (k == GLFW_KEY_ESCAPE || k == GLFW_KEY_F1) {
                if (ui.reset)
                    ui.reset = false;
                else {
                    ui.paused = false;
                    cursor();
                }
            } else if (k == GLFW_KEY_Q && !ui.reset)
                glfwSetWindowShouldClose(win, GLFW_TRUE);
            return;
        }
        if (game.factory) {
            if (k == GLFW_KEY_ESCAPE || k == GLFW_KEY_E)
                game.command(Command::Use);
            if (k == GLFW_KEY_1)
                game.command(Command::Build);
            if (k == GLFW_KEY_2 && game.stage == 4)
                game.command(Command::BoostBuild);
            if (!game.factory)
                cursor();
            return;
        }
        switch (k) {
        case GLFW_KEY_ESCAPE:
        case GLFW_KEY_F1:
            ui.paused = true;
            cursor();
            break;
        case GLFW_KEY_M:
            ui.map = true;
            cursor();
            break;
        case GLFW_KEY_E:
            game.command(Command::Use);
            if (game.factory)
                cursor();
            break;
        case GLFW_KEY_C:
            game.command(Command::Car);
            break;
        case GLFW_KEY_B:
            game.command(Command::Battery);
            break;
        case GLFW_KEY_V:
            game.command(Command::Drone);
            break;
        case GLFW_KEY_F:
            game.command(Command::Pilot);
            break;
        case GLFW_KEY_G:
            game.command(Command::Alternate);
            break;
        case GLFW_KEY_R:
            game.command(Command::Recall);
            break;
        case GLFW_KEY_L:
            game.relay.enabled = !game.relay.enabled;
            game.say(game.relay.enabled ? "港区配送机器人   /   本地训练开启，无上传" : "已关闭本地训练");
            break;
        case GLFW_KEY_F7:
            if (!game.relay.episodes)
                game.say("尚无训练结果   /   港区按 L 启动");
            else
                game.say(
                    game.relay.write(
                        path.parent_path() /
                        ("relay-" +
                         std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) + ".json"))
                        ? "梯度已导出到存档目录"
                        : "导出失败");
            break;
        case GLFW_KEY_F2:
            ui.hidden = !ui.hidden;
            break;
        case GLFW_KEY_F3:
            ui.perf = !ui.perf;
            break;
        case GLFW_KEY_F8:
            ui.muted = !ui.muted;
            game.say(ui.muted ? "音效已关闭" : "音效开启");
            break;
        case GLFW_KEY_F5:
            store(true);
            break;
        case GLFW_KEY_F9:
            resume();
            break;
        }
    }
    void mouse(double x, double y) {
        if (ui.map) {
            int w, h;
            glfwGetWindowSize(win, &w, &h);
            if (w && h) {
                ui.pointerX = x / w;
                ui.pointerY = y / h;
            }
        } else if (!menu() && !first)
            game.look((x - lastX) * .00255, (lastY - y) * .00255);
        lastX = x;
        lastY = y;
        first = false;
    }
    double down(int k) const { return glfwGetKey(win, k) == GLFW_PRESS ? 1 : 0; }
    Control input() const {
        Control input;
        input.move = down(GLFW_KEY_W) - down(GLFW_KEY_S);
        input.strafe = down(GLFW_KEY_D) - down(GLFW_KEY_A);
        input.turn = down(GLFW_KEY_RIGHT) - down(GLFW_KEY_LEFT);
        input.tilt = down(GLFW_KEY_UP) - down(GLFW_KEY_DOWN);
        input.sprint = down(GLFW_KEY_LEFT_SHIFT);
        input.wait = down(GLFW_KEY_T);
        input.jump = down(GLFW_KEY_SPACE);
        input.lift = down(GLFW_KEY_SPACE) - down(GLFW_KEY_LEFT_CONTROL);
        return input;
    }
    void bind() {
        glfwSetWindowUserPointer(win, this);
        glfwSetKeyCallback(win, [](GLFWwindow* w, int k, int, int action, int) {
            if (action == GLFW_PRESS)
                static_cast<Controller*>(glfwGetWindowUserPointer(w))->key(k);
        });
        glfwSetCursorPosCallback(win, [](GLFWwindow* w, double x, double y) {
            static_cast<Controller*>(glfwGetWindowUserPointer(w))->mouse(x, y);
        });
        glfwSetScrollCallback(win, [](GLFWwindow* w, double, double y) {
            auto& ui = static_cast<Controller*>(glfwGetWindowUserPointer(w))->ui;
            if (ui.map)
                ui.zoom = std::clamp(ui.zoom * exp(y * .13), .42, 2.25);
        });
        glfwSetWindowFocusCallback(win, [](GLFWwindow* w, int focused) {
            auto& ctl = *static_cast<Controller*>(glfwGetWindowUserPointer(w));
            if (!focused) {
                ctl.store(false);
                if (!ctl.menu())
                    ctl.ui.paused = true;
                ctl.cursor();
            }
            ctl.first = true;
        });
    }
};
struct Adaptive {
    int frames = 0;
    double ms = 0;
    void update(Stats& stats, const Display& d) {
        if (!d.automatic) {
            stats.scale = d.quality == 2 ? 1. : d.quality == 1 ? .85 : .65;
            stats.quality = d.quality;
            frames = 0;
            ms = 0;
            return;
        }
        if (stats.gpu <= 0 || stats.gpu > 200)
            return;
        ++frames;
        ms += stats.gpu;
        if (frames < 48)
            return;
        double avg = ms / frames;
        frames = 0;
        ms = 0;
        if (avg > 15.3)
            stats.scale = std::max(.55, stats.scale - .075);
        else if (avg < 10.5)
            stats.scale = std::min(1., stats.scale + .075);
        stats.quality = stats.scale > .86 ? 2 : stats.scale > .62 ? 1 : 0;
    }
};
void play(GLFWwindow* w, const fs::path& folder, Render& r, Hud& hud, const Catalog& cat) {
    Controller app(w, folder / "voyage.sav");
    if (fs::exists(app.path))
        app.resume();
    app.bind();
    glfwShowWindow(w);
    glfwSwapInterval(1);
    app.cursor();
    double last = glfwGetTime(), counter = last, saveTime = last, acc = 0;
    int frames = 0;
    Sound sound;
    if (!sound.available())
        app.ui.muted = true;
    Adaptive scale;
    while (!glfwWindowShouldClose(w)) {
        if (!glfwGetWindowAttrib(w, GLFW_FOCUSED) || glfwGetWindowAttrib(w, GLFW_ICONIFIED)) {
            glfwWaitEventsTimeout(.3);
            last = glfwGetTime();
            continue;
        }
        if (app.menu())
            glfwWaitEventsTimeout(app.ui.map ? .03 : .15);
        else
            glfwPollEvents();
        int width, height;
        glfwGetFramebufferSize(w, &width, &height);
        double t = glfwGetTime(), dt = std::min(.1, t - last);
        last = t;
        if (width < 1 || height < 1)
            continue;
        auto in = app.input();
        if (!app.menu()) {
            acc += dt;
            while (acc >= tick) {
                app.game.step(in);
                acc -= tick;
            }
            if (t - saveTime > 20) {
                app.store(false);
                saveTime = t;
            }
        } else if (app.ui.map) {
            app.ui.angle += dt * in.turn;
            app.ui.incline = std::clamp(app.ui.incline + dt * in.tilt, -1.5, 1.5);
        }
        sound.update(app.game, app.ui.muted || app.menu());
        if (!app.menu() || !app.ui.automatic)
            scale.update(r.stats, app.ui);
        r.begin();
        if (!app.ui.map)
            r.draw(app.game, width, height);
        else {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, width, height);
            glClear(GL_COLOR_BUFFER_BIT);
        }
        hud.render(app.game, cat, app.ui, r.stats, width, height);
        r.finish();
        r.stats.cpu = (glfwGetTime() - t) * 1000.;
        glfwSwapBuffers(w);
        frames++;
        if (t - counter > .5) {
            r.stats.fps = frames / (t - counter);
            frames = 0;
            counter = t;
            checkGL("play");
        }
    }
    app.store(false);
}
} // namespace
namespace {
#include "tests/Playtest.inl"
double pct(std::vector<double> samples, double p) {
    if (samples.empty())
        return 0;
    std::sort(samples.begin(), samples.end());
    return samples[size_t((samples.size() - 1) * p)];
}
void benchmark(GLFWwindow* window, Render& r, Hud& hud, const Catalog& cat, int w, int h, int frames,
               int quality, bool noSwap, std::ostream& out) {
    Display ui;
    ui.automatic = false;
    ui.quality = quality;
    Adaptive{}.update(r.stats, ui);
    out << std::fixed << std::setprecision(3) << w << "x" << h << " quality " << quality << " scale "
        << r.stats.scale << " frames " << frames << (noSwap ? " finish" : " swap") << "\n";
    out << "scene,fps,wall50_ms,wall95_ms,wall99_ms,cpu50_ms,cpu95_ms,gpu50_ms,gpu95_ms,calls,visible,total,"
           "working_set_MiB,peak_MiB,present95_ms,present99_ms,frames_over_16_67ms\n";
    for (int n : {0, 1, 3, 5, 7, 8, 14}) {
        auto g = scene(n);
        g.message.clear();
        std::vector<double> times, cpu, gpu, present;
        present.reserve(frames);
        times.reserve(frames);
        cpu.reserve(frames);
        gpu.reserve(frames);
        const double angle = g.active().yaw;
        double start = 0, last = 0;
        for (int i = -72; i < frames; i++) {
            if (i == 0) {
                glFinish();
                start = last = glfwGetTime();
            }
            double t = glfwGetTime();
            g.active().yaw = angle + sin(i * .019) * .38;
            g.step({});
            g.step({});
            r.begin();
            r.draw(g, w, h);
            hud.render(g, cat, ui, r.stats, w, h);
            r.finish();
            double submitted = glfwGetTime();
            if (noSwap)
                glFinish();
            else
                glfwSwapBuffers(window);
            glfwPollEvents();
            if (i >= 0) {
                double now = glfwGetTime();
                present.push_back(1000 * (now - submitted));
                times.push_back(1000 * (now - last));
                last = now;
                cpu.push_back(1000 * (submitted - t));
                if (r.stats.gpu > 0)
                    gpu.push_back(r.stats.gpu);
            }
        }
        glFinish();
        double wall = glfwGetTime() - start;
        checkGL("benchmark");
        double mem = 0, peak = 0;
#ifdef _WIN32
        PROCESS_MEMORY_COUNTERS p{};
        if (GetProcessMemoryInfo(GetCurrentProcess(), &p, sizeof(p))) {
            mem = p.WorkingSetSize / 1048576.;
            peak = p.PeakWorkingSetSize / 1048576.;
        }
#endif
        out << n << ',' << frames / wall << ',' << pct(times, .5) << ',' << pct(times, .95) << ','
            << pct(times, .99) << ',' << pct(cpu, .5) << ',' << pct(cpu, .95) << ',' << pct(gpu, .5) << ','
            << pct(gpu, .95) << ',' << r.stats.calls + 1 << ',' << r.stats.visible << ',' << r.stats.total
            << ',' << mem << ',' << peak << ',' << pct(present, .95) << ',' << pct(present, .99) << ','
            << std::count_if(times.begin(), times.end(), [](double ms) { return ms > 1000. / 60.; }) << '\n';
    }
}
} // namespace
int main(int argc, char** argv) {
    bool shots = false, bench = false, clean = false, selftest = false, noSwap = false;
    int width = 1366, height = 768, frames = 360, quality = 2;
    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        if (arg == "--capture")
            shots = true;
        if (arg == "--offscreen")
            noSwap = true;
        if (arg == "--verify")
            selftest = true;
        if (arg == "--clean")
            clean = true;
        if (arg == "--benchmark")
            bench = true;
        if (arg == "--frames" && i + 1 < argc)
            frames = std::clamp(atoi(argv[++i]), 60, 10000);
        if (arg == "--width" && i + 1 < argc)
            width = std::clamp(atoi(argv[++i]), 800, 3840);
        if (arg == "--height" && i + 1 < argc)
            height = std::clamp(atoi(argv[++i]), 450, 2160);
        if (arg == "--quality" && i + 1 < argc)
            quality = std::clamp(atoi(argv[++i]), 0, 2);
    }
    bool test = shots || bench || selftest;
    auto folder = test ? fs::current_path() : saveFolder();
    std::error_code ec;
    fs::create_directories(folder, ec);
    std::ofstream log(folder / "run.log");
    log << std::unitbuf;
    GLFWwindow* window = nullptr;
    try {
        if (!glfwInit())
            throw std::runtime_error("glfwInit failed");
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        if (!test) {
            int x, y, w, h;
            glfwGetMonitorWorkarea(glfwGetPrimaryMonitor(), &x, &y, &w, &h);
            width = std::min({1600, int(w * .9), int(h * .9 * 16 / 9)});
            height = width * 9 / 16;
        }
        window = glfwCreateWindow(width, height, "Universe   /   远潮   FAR TIDE", nullptr, nullptr);
        if (!window)
            throw std::runtime_error("OpenGL 3.3 required");
        glfwSetWindowSizeLimits(window, 800, 450, GLFW_DONT_CARE, GLFW_DONT_CARE);
        glfwMakeContextCurrent(window);
        glfwSwapInterval(0);
        glewExperimental = GL_TRUE;
        if (glewInit() != GLEW_OK)
            throw std::runtime_error("GLEW init failed");
        glGetError();
        glfwGetFramebufferSize(window, &width, &height);
        log << glGetString(GL_RENDERER) << " / " << glGetString(GL_VERSION) << "\n";
        {
            fs::path base = executable(argv[0]);
            Catalog cat;
            cat.read(base / "data");
            Render r;
            r.init(base, cat);
            Hud hud;
            hud.init(base);
            checkGL("hud");
            log << "start " << glfwGetTime() << " s\n";
            if (selftest)
                verify(window, r, hud, cat, width, height, log);
            else if (shots) {
                for (int i = 0; i < 22; i++) {
                    auto g = scene(i);
                    Display ui;
                    ui.hidden = clean;
                    ui.paused = i == 10;
                    ui.map = i == 11;
                    ui.perf = false;
                    ui.quality = quality;
                    ui.automatic = false;
                    Adaptive{}.update(r.stats, ui);
                    r.begin();
                    r.draw(g, width, height);
                    hud.render(g, cat, ui, r.stats, width, height);
                    r.finish();
                    checkGL("frame");
                    capture("shot" + std::to_string(i), width, height);
                    log << i << " visible=" << r.stats.visible << "/" << r.stats.total
                        << " draw calls=" << r.stats.calls << " land=" << r.stats.terrainPatches << '\n';
                }
            } else if (bench)
                benchmark(window, r, hud, cat, width, height, frames, quality, noSwap, log);
            else
                play(window, folder, r, hud, cat);
        }
    } catch (const std::exception& e) {
        log << e.what() << '\n';
        glfwTerminate();
#ifdef _WIN32
        if (!test)
            MessageBoxA(nullptr, e.what(), "Universe", MB_OK | MB_ICONERROR);
#endif
        return 1;
    }
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
