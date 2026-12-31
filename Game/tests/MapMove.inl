{
    auto& u = app.ui;
    auto before = std::make_unique<Game>(g);
    const auto old = g.car.pos;
    const double speed = g.velocity;
    const auto paintJob = g.roadSkin().paint();
    auto finish = [&] {
        auto until = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        while (app.moveJob.valid()) {
            require(std::chrono::steady_clock::now() < until, "relocation timeout");
            app.pollMove();
            std::this_thread::yield();
        }
        paint();
    };
    auto findCity = [&](const char* name) {
        press(GLFW_KEY_SLASH);
        require(u.search, "relocation search");
        for (char c : std::string(name))
            app.character(c);
        press(GLFW_KEY_ENTER);
        require(u.canRelocate(g) && u.pointAway && !u.search &&
                    flat(groundPoint(u.destination(g)), townSites()[matchPlace(name).at(0)].pos) < .02,
                "relocation cursor");
    };
    press(GLFW_KEY_M);
    findCity("Tokyo");
    clickAction(GLFW_KEY_L);
    require(u.movePending && g.car.pos == old, "moved before route validation");
    clickAction(GLFW_KEY_ESCAPE);
    finish();
    require(!u.movePending && u.map && g.car.pos == old && g.velocity == speed, "cancelled relocation");
    press(GLFW_KEY_G);
    u.angle = -2.7;
    u.incline = .05;
    u.pointAway = true;
    u.wheel = u.panX = u.panZ = 0.;
    auto sea = groundPoint(u.destination(g));
    paint();
    press(GLFW_KEY_L);
    finish();
    require(u.map && u.moveIssue && g.car.pos == old && g.velocity == speed, "sent car into ocean");
    clickAction(GLFW_KEY_V);
    finish();
    require(!u.map && g.mode == Mode::Drone && flat(g.drone.pos, sea) < .02 && g.car.pos == old &&
                g.drone.pos.y > g.waterAt(g.drone.pos) + 10.,
            "overwater camera");
    press(GLFW_KEY_M);
    findCity("London");
    clickAction(GLFW_KEY_L);
    finish();
    require(!u.map && g.mode == Mode::Drone && g.car.pos == old &&
                flat(g.drone.pos, townSites()[matchPlace("London").at(0)].pos) < .02,
            "drone reposition");
    g = std::move(*before);
    press(GLFW_KEY_M);
    findCity("Shanghai");
    clickAction(GLFW_KEY_L);
    finish();
    require(!u.map && !u.driver.engaged() && !u.road.active() && g.roadSeat() &&
                g.traffic.fleet.current.key == key && g.roadSkin().paint() == paintJob &&
                g.body.pos == g.car.pos && g.velocity == 0. &&
                flat(g.car.pos, townSites()[matchPlace("Shanghai").at(0)].pos) < 42.,
            "cross-city move");
    require(!g.traffic.available(2), "relocation duplicated a traffic ID");
    press(GLFW_KEY_J);
    finishRoad();
    require(u.driver.moving(), "autopilot after relocation");
    // The first crossroads is busy. Check actual progress and contacts
    // over a signal cycle, not instantaneous speed during a yield.
    auto origin = g.car.pos;
    int waiting = 0, ticks = 0;
    while (ticks < 42 * 120 && u.driver.moving() && flat(g.car.pos, origin) < 52.) {
        app.advance({});
        ++ticks;
        waiting += u.driver.state == RoadPilot::Crossing;
        require(!g.water.contacts, "collision leaving map cursor");
    }
    log << "Map departure " << flat(g.car.pos, origin) << " m in " << ticks * tick << " s, yielding "
        << waiting * tick << " s\n";
    require(u.driver.moving() && flat(g.car.pos, origin) >= 52., "no departure after relocation");
    Control direct;
    direct.strafe = .7;
    app.advance(direct);
    require(!u.driver.engaged(), "manual takeover after transfer");
    log << "Map transfer: cancel, ocean, remote drone, ground, autonomous departure and steering override OK\n";
}
