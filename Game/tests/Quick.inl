{
    auto restore = std::make_unique<Game>(g);
    auto display = std::make_unique<Display>(app.ui);
    app.ui = Display{};
    app.ui.trial = true;
    auto& a = app.ui.wheelMenu;
    auto open = [&](int slot) {
        auto pos = g.active().pos;
        double t = g.proper;
        require(app.wheel(GLFW_MOUSE_BUTTON_RIGHT, true) && a.active && a.index < 0, "open action wheel");
        paint();
        require(app.stillWheel(width, height) && !app.stillWheel(width + 1, height), "steady action wheel");
        Control input;
        input.move = 1.;
        app.advance(input);
        require(g.active().pos == pos && t == g.proper, "world frozen in commands");
        double d = slot * pi * .25;
        app.mouse(app.lastX + sin(d) * 153., app.lastY - cos(d) * 153.);
        require(a.index == slot && !app.stillWheel(width, height), "wheel gesture");
        paint();
        log << "Wheel redraw " << int(g.mode) << " channel " << int(g.kit.mode) << " calls " << r.stats.calls
            << " surfaces " << r.stats.terrainPatches << "\n";
        require(r.stats.terrainPatches == 0 && r.stats.visible == 0 && r.stats.calls <= 2,
                "reuse paused view on selection");
    };
    auto confirm = [&](int key) {
        require(a.choices[a.index].key == key, "expected context command");
        require(app.wheel(GLFW_MOUSE_BUTTON_RIGHT, false) && !a.active, "release to confirm");
        paint();
    };
    g = scene(1635);
    paint();
    auto id = g.traffic.key(3);
    require(app.focusMotor && app.focusMotor.unit.skin.key == id, "wheel focus");
    open(2);
    confirm(GLFW_KEY_F);
    require(g.roadSeat() && g.roadSkin().key == id, "gesture transfer");
    open(1);
    confirm(GLFW_KEY_J);
    require(app.ui.driver.moving(), "gesture inherited drive");
    open(1);
    confirm(GLFW_KEY_J);
    require(!app.ui.driver.engaged(), "manual control from wheel");
    open(0);
    app.key(GLFW_KEY_ESCAPE);
    require(!a.active && !app.ui.map && !app.ui.paused, "gesture escape");
    open(5);
    confirm(GLFW_KEY_5);
    require(g.kit.mode == FieldKit::Sweep, "gesture scan");
    open(6);
    confirm(GLFW_KEY_6);
    require(g.kit.mode == FieldKit::Colour, "gesture optical camera");
    open(0);
    confirm(GLFW_KEY_0);
    require(!g.sensing(), "close from wheel");
    app.key(GLFW_KEY_LEFT_ALT);
    app.key(GLFW_KEY_DOWN);
    require(a.active && a.index == 4, "keyboard access");
    app.releaseKey(GLFW_KEY_LEFT_ALT, glfwGetTime());
    require(g.kit.hold && g.kit.panorama && !app.wheel(GLFW_MOUSE_BUTTON_RIGHT, true),
            "respect measurement tool");
    press(GLFW_KEY_0);
    g = scene(1730);
    paint();
    glFinish();
    paint();
    open(1);
    confirm(GLFW_KEY_J);
    require(app.ui.scout.tracking(), "gesture vehicle pursuit");
    app.ui.scout.release();
    app.ui.road = {};
    app.inherited = {};
    app.sourceMotor = {};
    for (int index : {1657, 1659, 1652, 1661, 1566, 1637, 1663}) {
        g = scene(index);
        paint();
        open(7);
        require(std::all_of(a.choices.begin(), a.choices.end(),
                            [](auto& choice) { return choice.key && *choice.caption && *choice.explanation; }),
                "complete wheel");
        a.shift(-a.x, -a.y);
        require(a.index == -1 && app.wheel(GLFW_MOUSE_BUTTON_RIGHT, false) && !a.active, "cancel at centre");
    }
    log << "Ground action wheel: transfer, follow, auto / manual, sensors, keyboard, 7 seats, cancelled "
           "release and cached scene OK\n";
    g = std::move(*restore);
    app.ui = std::move(*display);
    app.focusMotor = {};
    app.first = true;
    app.cursor();
}
