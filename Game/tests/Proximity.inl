{
    auto prior = std::make_unique<Game>(g);
    auto& ui = app.ui;
    auto driver = ui.driver;
    auto plan = std::move(ui.road);
    ui.driver.release();
    g = scene(2169);
    ui.road = projectedTrip(g, 1987);
    press(GLFW_KEY_J);
    require(ui.driver.engaged() && !ui.driveLidar, "proximity default");
    press(GLFW_KEY_9);
    require(ui.driver.engaged() && ui.driveLidar && !g.sensing(), "proximity while driving");
    Control c;
    c.strafe = .36;
    c.direct = true;
    app.advance(c);
    require(!ui.driver.engaged() && ui.driveLidar, "steer with proximity");
    // Measure the actual coloured points in the forward portion of the
    // HUD, including the change of colour when steering clear of a car.
    int through = 0, clear = 0, seen = 0;
    bool ready = r.moonMesh.height != 0;
    for (int id : {2165, 2169, 2170, 2179, 2180, 2178}) {
        g = scene(id);
        if (g.onRock())
            r.moonMesh.prepare(true, true, g.onMars());
        View v(g, width, height);
        r.begin();
        r.draw(g, width, height);
        auto budget = r.stats.calls;
        auto old = r.sensor.points;
        glClear(GL_COLOR_BUFFER_BIT);
        require(hud.proximity(g, v, ui), "missing proximity");
        require(r.stats.calls == budget + 2 && old == r.sensor.points, "extra scanning buffers");
        int viewport[4];
        glGetIntegerv(GL_VIEWPORT, viewport);
        require(!viewport[0] && !viewport[1] && viewport[2] == width && viewport[3] == height,
                "proximity changed viewport");
        double px = std::min(width / 1160., height / 720.);
        int side = std::max(4, int(48 * px));
        std::vector<unsigned char> tile(4 * side * side);
        glReadPixels(int(px * 96.), int(px * 108.), side, side, GL_RGBA, GL_UNSIGNED_BYTE, tile.data());
        r.finish();
        int hot = 0, ice = 0;
        for (size_t k = 0; k < tile.size(); k += 4) {
            int red = tile[k], green = tile[k + 1], blue = tile[k + 2];
            hot += red > 148 && red > green + 13 && green > 83 && blue < 122;
            ice += green > 124 && blue > 109 && green > red * 1.2;
        }
        if (id == 2169 || id == 2170) {
            through += hot;
            require(hot >= 9, "proximity missed front car");
        } else {
            clear += hot;
            if (id == 2179 || id == 2180)
                seen += ice;
        }
    }
    if (!ready)
        r.moonMesh.prepare(false, false);
    log << "Driving scan " << through << " hot pixels ahead, " << clear << " on clear paths, " << seen
        << " cool returns while turning\n";
    require(seen > 28 && clear * 20 < through, "proximity surface or steering colour");
    g = scene(2169);
    press(GLFW_KEY_9);
    require(!ui.driveLidar && !g.sensing(), "return to road map");
    g = std::move(*prior);
    ui.driver = driver;
    ui.road = std::move(plan);
    paint();
    checkGL("proximity");
}
