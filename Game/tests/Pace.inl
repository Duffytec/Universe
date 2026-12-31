{
    auto prior = std::make_unique<Game>(g);
    auto user = app.ui.driver;
    auto plan = std::move(app.ui.road);
    app.ui.driver.release();
    g = scene(1989);
    app.ui.road = projectedTrip(g, 1989);
    press(GLFW_KEY_EQUAL);
    require(app.ui.driver.pacing() && app.ui.driver.setKph == 10, "pace key");
    press(GLFW_KEY_EQUAL);
    require(app.ui.driver.setKph == 15, "pace step");
    press(GLFW_KEY_MINUS);
    Control steer;
    steer.direct = true;
    steer.strafe = .23;
    for (int j = 0; j < 15; ++j)
        app.advance(steer);
    require(g.wheelAngle > .02 && app.ui.driver.pacing() && app.ui.driver.setKph == 10,
            "pace kept player steering");
    Control over;
    over.move = 1.;
    over.direct = true;
    app.advance(over);
    require(app.ui.driver.overriding && app.ui.driver.pacing(), "pace accelerator override");
    press(GLFW_KEY_6);
    app.advance({});
    require(g.sensing() && app.ui.driver.pacing() && !app.ui.driver.overriding, "pace while observing");
    press(GLFW_KEY_0);
    Control accelerated;
    accelerated.wait = true;
    const double t = g.proper;
    app.advance(accelerated);
    require(std::abs(g.proper - t - 6. * tick) < 1.e-5, "pace time acceleration");
    Control brake;
    brake.brake = .45;
    app.advance(brake);
    require(!app.ui.driver.engaged() && g.brakeLights(), "brake releases pace");
    press(GLFW_KEY_EQUAL);
    press(GLFW_KEY_J);
    require(app.ui.driver.engaged() && !app.ui.driver.pacing(), "activate full driver from pace");
    press(GLFW_KEY_J);
    require(!app.ui.driver.engaged(), "return to manual control");
    log << "Speed control, human steering, time warp, lens, brake release and automatic route handoff OK\n";
    g = std::move(*prior);
    app.ui.driver = user;
    app.ui.road = std::move(plan);
    paint();
}
