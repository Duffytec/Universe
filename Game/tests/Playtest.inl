// Exercise the same command handlers as interactive play, with an isolated save.
// Rendering is intentionally sampled; this is not a throughput benchmark.
void verify(GLFWwindow* w, Render& r, Hud& hud, const Catalog& cat, int width, int height, std::ostream& log) {
    Controller app(
        w,
        fs::current_path() /
            ("smoke-" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) + ".sav"));
    auto require = [](bool ok, const char* what) {
        if (!ok)
            throw std::runtime_error(what);
    };
    auto& g = app.game;
    int frames = 0, minTiles = Render::patches, maxTiles = 0;
    auto paint = [&]() {
        r.begin();
        r.draw(g, width, height);
        if (g.orbit())
            require(r.stats.total == 0 && r.stats.terrainPatches == 0, "ground submissions in orbit");
        if (g.system == 2 && g.mode == Mode::Foot) {
            minTiles = std::min(minTiles, r.stats.terrainPatches);
            maxTiles = std::max(maxTiles, r.stats.terrainPatches);
        }
        hud.render(g, cat, app.ui, r.stats, width, height);
        r.finish();
        checkGL("playtest");
        glfwSwapBuffers(w);
        glfwPollEvents();
        ++frames;
    };
    auto press = [&](int key) {
        app.key(key);
        paint();
    };
    auto advance = [&](int steps, Control in = Control{}) {
        for (int i = 0; i < steps; ++i) {
            if (!app.menu())
                g.step(in);
            if (i % 36 == 0)
                paint();
        }
    };
    auto walk = [&](V target) {
        Control in;
        in.move = 1;
        in.sprint = true;
        for (int i = 0; i < 2200 && flat(g.body.pos, target) > 2.39; i++) {
            g.body.yaw = azimuth(target - g.body.pos);
            g.step(in);
            if (i % 42 == 0)
                paint();
        }
        require(g.interact().type != Target::None, "unreachable interaction");
        press(GLFW_KEY_E);
    };
    press(GLFW_KEY_F1);
    double before = g.earth;
    advance(24);
    require(g.earth == before, "pause");
    press(GLFW_KEY_ESCAPE);
    app.mouse(0, 0);
    app.mouse(200, 0);
    require(std::abs(g.body.yaw - .16) < .01, "mouse look");
    press(GLFW_KEY_M);
    require(app.ui.map, "map");
    press(GLFW_KEY_M);
    for (int i = 0; i < 4; ++i) {
        app.key(GLFW_KEY_F4);
        Adaptive{}.update(r.stats, app.ui);
        paint();
    }
    press(GLFW_KEY_F6);
    require(g.orbit() && app.ui.trial, "trial");
    double dx = 0, dy = 0;
    require(View(g, width, height).project(gate, dx, dy) && std::abs(dx) < 1.e-6 && std::abs(dy) < 1.e-6,
            "off-centre approach");
    press(GLFW_KEY_F);
    advance(680);
    require(g.system == 1, "trial transit");
    press(GLFW_KEY_F5);
    press(GLFW_KEY_F6);
    require(!g.orbit() && !app.ui.trial && g.stage == 0 && g.earth == before, "restored original game");
    Game saved;
    require(saved.load(app.path) && saved.stage == 0, "trial overwrote normal slot");
    press(GLFW_KEY_L);
    for (int i = 0; i < 3; i++)
        walk(nodes[i].pos);
    walk(fabricator);
    require(g.factory, "station UI");
    press(GLFW_KEY_1);
    press(GLFW_KEY_1);
    press(GLFW_KEY_C);
    require(g.mode == Mode::Car, "car");
    Control drive;
    drive.move = 1;
    advance(180, drive);
    press(GLFW_KEY_C);
    press(GLFW_KEY_V);
    require(g.mode == Mode::Drone, "drone");
    drive.lift = 1;
    advance(305, drive);
    press(GLFW_KEY_V);
    require(g.relay.episodes > 0, "courier did not train");
    press(GLFW_KEY_L);
    walk(nodes[3].pos);
    walk(nodes[4].pos);
    walk(fabricator);
    press(GLFW_KEY_1);
    press(GLFW_KEY_1);
    press(GLFW_KEY_2);
    require(g.stage == 5 && g.boost, "assembly");
    log << "manufacturing and both remotes OK\n";
    auto voyage = [&](int target) {
        walk(pads[g.system] + V(0, 0, 2));
        advance(745);
        require(g.orbit(), "takeoff");
        press(GLFW_KEY_F);
        advance(690);
        require(g.system == target && g.orbit(), "wormhole transit");
        press(GLFW_KEY_F5);
        double saved = g.proper;
        advance(30);
        press(GLFW_KEY_F9);
        require(g.proper == saved && g.system == target, "in-flight restore");
        press(GLFW_KEY_F);
        advance(1790);
        require(g.mode == Mode::Foot && g.phase == Phase::Ground && g.system == target, "landing");
        log << "landed at " << target << ", trips " << g.trips << "\n";
    };
    voyage(1);
    Control wait;
    wait.wait = true;
    advance(120, wait);
    require(g.earth - g.proper > 550., "clock differential");
    walk(beacon);
    voyage(0);
    walk(fabricator);
    require(g.returned, "delivery");
    press(GLFW_KEY_M);
    press(GLFW_KEY_2);
    require(g.route == 2 && !app.ui.map, "second route");
    voyage(2);
    for (int j = 0; j < 3; j++)
        walk(surveySite(j));
    require(g.survey == 3, "survey");
    voyage(0);
    press(GLFW_KEY_F5);
    Game restored;
    require(restored.load(app.path) && restored.trips == 4 && restored.survey == 3, "final save");
    require(minTiles > 0 && maxTiles > 0 && maxTiles < Render::patches, "terrain culling");
    require(restored.scanned == g.scanned && restored.scanned > 556., "lost beacon record");
    log << "Red Plain terrain " << minTiles << "-" << maxTiles << "/" << Render::patches
        << " patches on foot, none in orbit\n";
    fs::remove(app.path);
    glFinish();
    checkGL("playtest end");
    log << "PASS " << frames << " rendered frames, delta " << g.earth - g.proper << " s\n";
}
