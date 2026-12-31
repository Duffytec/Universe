if (which >= int(Exercise::RelayDrive) && which <= int(Exercise::SpotPark)) {
    auto& u = app.ui;
    auto& d = u.drill;
    require(d.kind == Exercise(which) && g.freeDrive, "trial activation");
    auto run = [&](int limit) {
        Control input;
        input.wait = true;
        for (int j = 0; j < limit && !d.done && !d.laps; ++j)
            app.advance(input);
        paint();
    };
    if (d.kind == Exercise::TimeTrial) {
        require(u.road.circuit && !u.driver.engaged(), "lap starts with manual controls");
        press(GLFW_KEY_J);
        require(u.driver.moving(), "pace car");
        run(120 * 26);
        log << "Lap test " << d.stage << " " << d.now << " " << d.previous << " s, pilot "
            << int(u.driver.state) << " pos " << g.car.pos.x << " " << g.car.pos.z << "\n";
        require(d.laps && d.previous > 20. && d.previousAssisted && d.best == 0.,
                "paced lap cannot set a record");
        Control brake;
        brake.jump = true;
        app.advance(brake);
        require(!u.driver.engaged(), "brake ends assisted lap");
        auto self = d;
        self.assisted = false;
        self.now = 0.;
        self.laps = 0;
        // Cross the same gates in the opposite direction first.
        auto practice = std::make_unique<Game>(g);
        for (int pass = 0; pass < 2; ++pass) {
            for (int i = 0; i <= 1400; ++i) {
                double s = std::fmod(1.5 + (pass ? 1. : -1.) * i / 1400., 1.) * u.road.lengths.back();
                practice->car.pos = u.road.sample(s);
                self.update(*practice, u, 1. / 28.);
            }
            require(self.laps == pass, "directional timing gates");
        }
        require(self.best > 0. && self.best == self.previous && !self.previousAssisted, "unassisted best");
    } else if (d.kind == Exercise::CameraRun) {
        require(u.scout.tracking(), "pursuit in trial");
        u.scout.orbit(.9, .027);
        for (int i = 0; i < 120 * 13 && !d.stage; ++i)
            app.advance({});
        paint();
        require(d.stage && !d.done && u.scout.tracking(), "tracked for ten seconds");
        press(GLFW_KEY_O);
        app.advance({});
        require(d.done && g.roadSeat() && g.roadSkin().key == d.vehicle, "same subject handoff");
    } else if (d.kind == Exercise::RelayDrive) {
        require(app.focusMotor && app.focusMotor.unit.skin.key == g.traffic.key(3), "relay van");
        press(GLFW_KEY_F);
        press(GLFW_KEY_J);
        for (int j = 0; j < 120 * 12 && d.stage == 0; ++j)
            app.advance({});
        paint();
        require(d.first == g.traffic.key(3) && d.stage == 1, "first relay leg");
        run(30);
        require(!d.done && d.progress == 0., "same van does not count twice");
        press(GLFW_KEY_J);
        // Aim down the lane at the nearest visible different vehicle.
        for (int j = 0; j < 72 && !app.focusMotor; ++j) {
            g.panSurface = wrap(j * pi / 36.);
            paint();
        }
        require(bool(app.focusMotor), "another car visible for handoff");
        press(GLFW_KEY_F);
        press(GLFW_KEY_J);
        run(120 * 12);
        require(d.done && d.vehicle != d.first, "two street vehicles driven");
    } else {
        if (d.kind == Exercise::SpotPark) {
            for (int i = 0; i < 4; ++i)
                paint();
            auto& k = g.kit;
            const auto& f = r.sensor.frame;
            require(r.sensor.frozen(g) && k.hold && f.captured == 4 && !d.pinned, "scan trial starts frozen");
            V goal = g.car.pos + forward(g.car.yaw) * 22.;
            goal.y = g.floorAt(goal);
            V offset = goal - f.pos;
            V local{offset.Dot(f.right), offset.Dot(f.up), offset.Dot(f.forward)};
            V up{0., cos(k.tilt), sin(k.tilt)}, ahead{0., -sin(k.tilt), cos(k.tilt)};
            double z = local.Dot(ahead) + k.distance;
            int ww, hh;
            glfwGetWindowSize(w, &ww, &hh);
            app.mouse(ww * (.5 + .5 * local.x * height / (z * .53 * width)),
                      hh * (.5 - .5 * local.Dot(up) / (z * .53)));
            app.click(GLFW_PRESS);
            app.click(GLFW_RELEASE);
            paint();
            glFinish();
            paint();
            require(k.click && k.click == app.fixedReturn, "trial lane point");
            press(GLFW_KEY_J);
            finishRoad();
        } else {
            finishRoad();
            require(u.road.pinned && !u.driver.engaged(), "bus stop manual start");
            press(GLFW_KEY_J);
        }
        require(d.pinned && u.driver.moving(), "target active");
        run(120 * 25);
        log << "Precision stop " << which << " error " << flat(d.target, g.car.pos) << " m, pilot "
            << int(u.driver.state) << "\n";
        require(d.done && u.driver.state == RoadPilot::Arrived && flat(d.target, g.car.pos) < 3.5,
                "arrive and stop");
    }
    press(GLFW_KEY_HOME);
    require(u.trial && !d.done && d.kind == Exercise(which) && !u.driver.engaged() && !d.stage && d.now == 0. &&
                (d.kind != Exercise::TimeTrial || d.laps == 1),
            "restart current exercise");
    log << "Trial " << which << " completed\n";
}
