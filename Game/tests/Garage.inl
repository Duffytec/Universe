{
    app.clearDrive();
    g = Game{};
    paint();
    press(GLFW_KEY_2);
    require(app.ui.garage.active && app.menu() && !g.freeDrive, "garage preview locked in survival");
    clickAction(GLFW_KEY_G);
    require(g.freeDrive && app.menu(), "garage free drive");
    auto stamp = g.proper;
    for (int k = 0; k < 3; ++k) {
        clickAction(vehicleGroup + k);
        for (int i = 0; i < Game::garageCount; ++i) {
            int group = i < MotorSkin::Inspection ? 0 : i < MotorSkin::Count ? 1 : 2;
            if (k != group)
                continue;
            clickAction(vehicleChoice + i);
            require(app.ui.garage.selected == i && g.proper == stamp, "all previews while paused");
            auto& b = r.scenes[g.site()].moving;
            require(std::any_of(b.begin(), b.end(), [](const auto& x) { return !x.empty(); }),
                    "no physical model in garage");
        }
    }
    clickAction(vehicleGroup + 1);
    clickAction(vehicleChoice + MotorSkin::Shuttle);
    clickAction(vehiclePaint + 4);
    V tint = app.ui.garage.finish();
    require(tint.x > .7 && tint.y < .12, "red livery");
    clickAction(GLFW_KEY_ENTER);
    require(!app.menu() && g.roadSeat() && g.roadSkin().bus() && g.roadSkin().paint() == tint,
            "transfer from bus preview");
    auto id = g.roadSkin().key;
    press(GLFW_KEY_2);
    press(GLFW_KEY_3);
    press(GLFW_KEY_ESCAPE);
    require(g.roadSkin().key == id && g.roadSkin().bus() && g.mode == Mode::Car, "cancel shuttle replacement");
    press(GLFW_KEY_2);
    press(GLFW_KEY_3);
    clickAction(vehicleChoice + MotorSkin::Count + Quad::Micro);
    clickAction(GLFW_KEY_J);
    require(!app.menu() && g.mode == Mode::Drone && g.quad.type == Quad::Micro && app.ui.scout.current(g),
            "automatic microquad from gallery");
    app.clearDrive();
    g = Game{};
    startExercise(g, Exercise::AvenueDay);
    g.setFreeDrive(true);
    g.velocity = 7.8;
    auto p = g.car;
    press(GLFW_KEY_2);
    clickAction(vehicleChoice + 7);
    clickAction(GLFW_KEY_J);
    finishRoad();
    require(!app.menu() && g.roadSeat() && g.coach == 7 && g.velocity == 7.8 && g.car.pos == p.pos &&
                app.ui.driver.moving(),
            "garage automatic takeover retains velocity");
    Control manual;
    manual.direct = true;
    manual.move = 1.;
    app.advance(manual);
    require(!app.ui.driver.engaged() && g.velocity > 7.7, "manual control resumes");
    app.clearDrive();
    for (auto scene : {Exercise::Count, Exercise::ShopWalk, Exercise::RangeWalk}) {
        g = Game{};
        if (scene == Exercise::Count)
            equipTrial(g);
        else
            startExercise(g, scene, 0);
        g.setFreeDrive(true);
        press(GLFW_KEY_2);
        clickAction(vehicleGroup + 1);
        clickAction(vehicleChoice + MotorSkin::Shuttle);
        if (scene == Exercise::ShopWalk) {
            clickAction(GLFW_KEY_ENTER);
            require(g.roadSeat() && !app.ui.driver.engaged(), "manual delivery");
            press(GLFW_KEY_J);
        } else
            clickAction(GLFW_KEY_J);
        finishRoad();
        require(!app.menu() && app.ui.driver.moving() && g.roadSkin().bus(), "depart by coach");
        auto start = g.car.pos;
        int impacts = 0;
        for (int i = 0; i < 120 * 40 && app.ui.driver.moving() && flat(start, g.car.pos) < 47.; ++i) {
            app.advance({});
            impacts += g.water.contacts > 0;
        }
        require(!impacts && flat(start, g.car.pos) > 30., "garage route from the street");
        if (scene == Exercise::RangeWalk)
            require(app.ui.driver.state == RoadPilot::Arrived && std::abs(g.velocity) < .23, "bridge stop");
        app.clearDrive();
    }
    g = Game{};
    equipTrial(g);
    g.setFreeDrive(true);
    press(GLFW_KEY_2);
    clickAction(vehicleGroup + 1);
    clickAction(vehicleChoice + MotorSkin::Inspection);
    clickAction(vehiclePaint + 4);
    clickAction(GLFW_KEY_ENTER);
    require(g.roadSkin().survey() && !g.roadSkin().sealed() && g.roadSkin().paint() == tint,
            "operational survey body and tint");
    g.roadPitch = .132;
    g.roadBank = -.091;
    g.motion.pitch = .054;
    g.motion.roll = .031;
    g.motion.heave = .041;
    paint();
    V axis = right(g.car.yaw);
    V up = axis.Cross(forward(g.car.yaw, g.roadPitch + g.motion.pitch)) * cos(g.roadBank + g.motion.roll) -
           axis * sin(g.roadBank + g.motion.roll);
    V aperture = g.car.pos + V{0., g.motion.heave, 0.} + up * 1.892;
    auto& batch = r.scenes[0].moving;
    auto nearLens = [&]() {
        for (const auto& item : batch[Tube]) {
            auto v = item.center;
            V center = V{v.x, v.y, v.z} + batch.origin;
            if (length(center - aperture) < .001)
                return true;
        }
        return false;
    };
    require(nearLens(), "lidar housing follows suspension");
    press(GLFW_KEY_5);
    press(GLFW_KEY_7);
    require(length(View(g, width, height).pos - aperture) < .001 && !nearLens(),
            "lidar lens has no self occlusion");
    press(GLFW_KEY_ESCAPE);
    app.clearDrive();
    log << "Garage 17 live previews, paint, cancel, automatic flight, rolling exchange and manual override "
           "OK\n";
}
