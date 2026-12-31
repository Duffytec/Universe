{
    auto previous = std::make_unique<Game>(g);
    auto before = std::make_unique<Display>(app.ui);
    auto& u = app.ui;
    g = scene(1846);
    u.title = u.paused = u.map = u.flatMap = u.alternate = false;
    u.trial = true;
    u.road = {};
    u.driver.release();
    u.scout.release();
    auto origin = g.car.pos;
    auto face = forward(g.car.yaw);
    press(GLFW_KEY_M);
    u.zoom = 2.84;
    paint();
    auto select = [&](V at) {
        int ww, hh;
        glfwGetWindowSize(w, &ww, &hh);
        double x = (u.canvasX - 318.) * .5 + at.x * u.canvasY / u.globeSpan(g);
        double y = u.canvasY * .513 + at.z * u.canvasY / u.globeSpan(g);
        app.mouse(x * ww / u.canvasX, y * hh / u.canvasY);
        app.click(GLFW_PRESS);
        app.click(GLFW_RELEASE);
        finishRoad();
        paint();
    };
    select(face * 110.);
    require(u.road.active() && u.road.pinned && u.road.trail && !u.driver.engaged() &&
                flat(u.road.line.back(), origin + face * 110.) < .08,
            "off-road map preview at actual point");
    clickAction(GLFW_KEY_J);
    require(!u.map && u.driver.moving() && u.driver.trail, "launch terrain drive from road chart");
    for (int i = 0; i < 580; ++i)
        app.advance({});
    require(flat(g.car.pos, origin) > 6. && u.driver.moving(), "forest drive");
    Control stop;
    stop.brake = .7;
    app.advance(stop);
    require(!u.driver.engaged() && u.road.trail, "brake retains terrain chart");
    press(GLFW_KEY_J);
    require(u.driver.moving() && u.driver.trail, "resume terrain drive");
    press(GLFW_KEY_M);
    paint();
    press(GLFW_KEY_N);
    require(!u.road.active() && !u.driver.engaged(), "end cross-country route");
    press(GLFW_KEY_M);
    g = scene(1846);
    press(GLFW_KEY_M);
    u.zoom = 2.84;
    paint();
    select(-face * 110.);
    require(u.streetPick && !u.road.active() && u.roadNote[0], "blocked stop gives a reason");
    press(GLFW_KEY_J);
    require(u.map && !u.driver.engaged() && !app.roadSearch.busy(), "blocked stop cannot depart");
    press(GLFW_KEY_N);
    press(GLFW_KEY_M);
    g = std::move(*previous);
    app.ui = std::move(*before);
    log << "Earth forest pin, route preview, drive, manual brake, resume, cancellation and blocked pin OK\n";
}
