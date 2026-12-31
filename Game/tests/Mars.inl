if (which >= int(Exercise::MarsOrbit) && which <= int(Exercise::MarsDusk)) {
    auto& u = app.ui;
    if (which == int(Exercise::MarsOrbit)) {
        press(GLFW_KEY_M);
        require(u.layer(g) == 2 && g.flight.martian && !g.mapped(), "Mars solar chart");
        clickAction(GLFW_KEY_G);
        require(u.layer(g) == 10 && u.surveying && !g.mapped(), "Mars H survey screen");
        clickAction(GLFW_KEY_H);
        require(g.drop.primary == marsGravity && g.marsSurvey == 0. && g.lunarSurvey < 0.,
                "release Mars mapper");
        advance(495);
        require(g.marsSurvey > 0. && !g.mapped(), "Mars scan progress");
        for (int j = 0; j < 180; ++j)
            g.stepSatellites(.1, true);
        paint();
        require(g.mapped() && g.lunarSurvey < 0., "Mars scan completion");
        press(GLFW_KEY_TAB);
        clickAction(GLFW_KEY_O);
        require(u.planning && !u.surveying && g.flight.martian, "Mars maneuver from survey");
        clickAction(GLFW_KEY_4);
        const double cost = g.flight.plan.cost();
        require(g.flight.plan.count == 1 && cost > 72. && cost < 117., "Mars deorbit impulse");
        press(GLFW_KEY_5);
        require(!u.lunarCourse && !u.moonError && g.flight.plan.cost() == cost, "Earth presets disabled");
        press(GLFW_KEY_O);
        require(!u.map, "Mars plan exit");
        press(GLFW_KEY_L);
        require(g.onMars() && g.landingRock() && g.luna.program != Lander::Guide, "Mars manual controls");
        press(GLFW_KEY_M);
        require(u.layer(g) == 10 && g.mapped(), "Mars survey follows descent");
        clickAction(GLFW_KEY_M);
        press(GLFW_KEY_L);
        require(g.flight.martian && !g.landingRock(), "Mars orbital handoff");
        press(GLFW_KEY_F);
        require(g.onMars() && g.luna.program == Lander::Guide, "Mars orbit auto descent");
    } else if (which == int(Exercise::MarsEntry)) {
        press(GLFW_KEY_TAB);
        require(g.atPanel(), "Aeroshell dashboard");
        clickAction(GLFW_KEY_B);
        advance(72);
        require(!g.luna.inflate && g.luna.skirt < .94 && g.luna.radar.q > 5., "Aerobrake retraction");
        clickAction(GLFW_KEY_B);
        const double folded = g.luna.skirt;
        advance(85);
        require(g.luna.inflate && g.luna.skirt > folded + .22 && g.luna.skirt < 1., "Progressive opening");
        advance(155);
        require(g.luna.inflate && g.luna.skirt > .93 && g.luna.decel > .1, "Aerobrake expansion");
        press(GLFW_KEY_TAB);
        press(GLFW_KEY_G);
        require(g.luna.program == Lander::Hand, "Entry retrograde toggle off");
        press(GLFW_KEY_G);
        require(g.luna.program == Lander::Retrograde, "Reverse velocity hold");
        press(GLFW_KEY_F);
        require(g.luna.program == Lander::Guide, "Entry re-engage");
        press(GLFW_KEY_X);
        require(g.luna.program == Lander::Hand && !g.luna.throttle, "Entry override");
    } else if (which == int(Exercise::MarsFinal)) {
        press(GLFW_KEY_F);
        for (int j = 0; j < 120 * 95 && !g.luna.landed && !g.luna.crash; ++j)
            app.advance({});
        paint();
        require(g.luna.landed && !g.luna.crash, "Mars final contact");
        press(GLFW_KEY_K);
        require(g.flight.cargo > 2.99, "Mars sample mass");
        press(GLFW_KEY_C);
        require(g.mode == Mode::Car && g.onMars(), "Rover deployment");
    } else if (which == int(Exercise::MarsRover)) {
        press(GLFW_KEY_J);
        require(u.scout.moving(), "Mars driver without map");
        press(GLFW_KEY_J);
        require(!u.scout.engaged(), "Rover manual handoff");
        press(GLFW_KEY_5);
        advance(6);
        press(GLFW_KEY_0);
        press(GLFW_KEY_C);
        require(g.mode == Mode::Foot, "Mars disembark");
    } else {
        bool light = g.moonBeacon;
        press(GLFW_KEY_B);
        require(g.moonBeacon != light, "Mars dusk work lamp");
        press(GLFW_KEY_R);
        require(flat(g.body.pos, {}) < 6.8, "Mars lander recall");
    }
    log << "Mars controls " << which << " OK\n";
}
