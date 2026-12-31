{
    auto settle = [&]() {
        // Stop using rendered frames as a clock for the decoder thread.
        // Also keep a draw limit for actual redraw loops.
        const double deadline = glfwGetTime() + 8.;
        unsigned draws = 0;
        while (!app.stillPractice(width, height) && glfwGetTime() < deadline && draws < 96) {
            auto offset = r.lunarTiles.offset;
            if (!app.pumpPractice(r, width, height)) {
                paint();
                ++draws;
            } else {
                require(r.lunarTiles.offset <= offset + LunarLight::budget, "practice transfer budget");
                if (r.lunarTiles.offset == offset)
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
        }
        if (!app.stillPractice(width, height))
            log << "Browser still drawing " << app.ui.exercise << " terrain " << r.land.loading() << " moon "
                << r.lunarTiles.level << " rows " << r.moonMesh.rows << " sky " << app.visibleSky(*app.preview)
                << " focus " << app.browser.focus << " " << app.ui.hit() << '\n';
        require(app.stillPractice(width, height), "idle practice must sleep");
        require(!app.stillPractice(width + 1, height), "resize must redraw practice");
    };
    auto point = [&](int hit) {
        auto& ui = app.ui;
        auto i = std::find_if(ui.actions.begin(), ui.actions.end(), [&](auto& a) { return a.action == hit; });
        require(i != ui.actions.end(), "missing practice pick");
        int w0, h0;
        glfwGetWindowSize(w, &w0, &h0);
        app.mouse((i->x + .5 * i->w) * w0 / ui.canvasX, (i->y + .5 * i->h) * h0 / ui.canvasY);
    };
    clickAction(practiceGroup);
    settle();
    auto draws = app.browser.repaints;
    int replays = 0;
    for (int j = 1; j < exercisesPerGroup; ++j) {
        point(practicePick + j);
        app.ui.uiTime += .038;
        app.settlePractice();
        paint();
        if (r.stats.calls == 1)
            ++replays;
        require(app.prepared == 0 && app.browser.repaints == draws, "transient mouse launched scenery");
    }
    require(replays == 4, "post-only preview hover");
    app.ui.uiTime += .121;
    app.settlePractice();
    paint();
    require(app.ui.exercise == 4 && app.prepared == 4, "settled hover did not load one exercise");
    settle();
    point(practicePick + 1);
    press(GLFW_KEY_RIGHT);
    app.ui.uiTime += .14;
    app.settlePractice();
    require(app.ui.group() == 1 && app.browser.pending < 0, "stale hover after keyboard");
    int before = app.ui.group();
    std::array<int, exerciseGroups> seen{};
    unsigned peak = 0;
    for (int k = 0; k < exerciseGroups; k++) {
        auto step = app.browser.repaints;
        press(GLFW_KEY_D);
        require(!seen[app.ui.group()]++, "repeated exercise page");
        for (int j = 0; j < exercisesPerGroup; ++j) {
            if (j > 0) {
                step = app.browser.repaints;
                press(GLFW_KEY_S);
            }
            settle();
            require(app.ui.choice() == j && app.prepared == app.ui.exercise, "preview scene index");
            peak = std::max(peak, app.browser.repaints - step);
            for (int frame = 0; frame < 16; ++frame) {
                app.ui.uiTime += .095;
                app.settlePractice();
                require(app.stillPractice(width, height), "idle preview loop");
            }
        }
    }
    require(app.ui.group() == before, "keyboard wrap");
    log << "Practice browser " << exerciseGroups << " groups, " << replays << " hover replays, "
        << exerciseCount * 16 << " idle ticks, peak " << peak << " streaming renders, " << app.browser.strips
        << " transfer ticks\n";
}
