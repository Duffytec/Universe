{
    auto prior = std::make_unique<Game>(g);
    auto options = std::make_unique<Display>(app.ui);
    app.ui.title = app.ui.paused = false;
    for (int id : {1, 3}) {
        g = scene(1840);
        paint();
        press(GLFW_KEY_1);
        auto& picker = app.ui.vehicles;
        int chassis = 0;
        for (auto& m : picker.marks)
            if (m.motor.unit.skin.printed())
                ++chassis;
        require(picker.active && chassis == 2, "two separate printed vehicles");
        for (size_t k = 0;
             k < picker.marks.size() && (!picker.selected()->motor.unit.skin.printed() ||
                                         picker.selected()->motor.unit.skin.key.id != uint64_t(id));
             ++k)
            press(GLFW_KEY_TAB);
        press(GLFW_KEY_F);
        require(g.work.pilot == id && g.mode == Mode::Car && g.work.find(1)->load > 0.,
                "selected a specific rover");
        press(GLFW_KEY_C);
    }
    g = scene(1841);
    paint();
    press(GLFW_KEY_1);
    auto& p = app.ui.vehicles;
    require(p.active && p.marks.size() == 1 && p.selected()->motor.unit.skin.printed(),
            "no city IDs on red plain");
    press(GLFW_KEY_J);
    require(app.ui.scout.current(g) && g.work.pilot, "terrain pilot drives selected rover");
    app.ui.scout.release();
    g = scene(1841);
    g.kit.mode = FieldKit::Cloud;
    g.kit.mount = 1;
    g.kit.yaw = 0.;
    g.kit.hold = true;
    g.kit.tilt = .3;
    paint();
    {
        auto& f = r.sensor.frame;
        auto rel = g.work.pieces.front().p - f.pos;
        V at{rel.Dot(f.right), rel.Dot(f.up), rel.Dot(f.forward) - 11.};
        V tilt{0., cos(g.kit.tilt), sin(g.kit.tilt)};
        double z = g.kit.distance + at.z * tilt.y - at.y * tilt.z;
        double u = .5 + .5 * at.x * height / (z * .53 * width), v = .5 - .5 * at.Dot(tilt) / (z * .53);
        g.kit.sample(++app.shutters, u, v);
        paint();
        glFinish();
        paint();
        require(r.stats.sensor.picked && app.focusMotor && app.focusMotor.unit.skin.printed(),
                "offworld scan pick");
        press(GLFW_KEY_F);
        require(!g.sensing() && g.work.pilot == g.work.pieces.front().id, "board offworld scan");
    }
    g = scene(1844);
    paint();
    glFinish();
    paint();
    require(app.focusMotor && app.focusMotor.unit.skin.key == g.roadSkin().key, "snow vehicle reticle");
    press(GLFW_KEY_F);
    require(g.alpine && g.roadSeat(), "valley ride");
    press(GLFW_KEY_C);
    press(GLFW_KEY_1);
    require(!app.ui.vehicles.active && g.alpine && g.ski.on, "ski lift retains its shortcut");
    g = std::move(*prior);
    app.ui = std::move(*options);
    app.focusMotor = {};
    app.first = true;
    log << "Printed vehicle scene, assembly, rover terrain pilot, cloud and alpine boarding OK\n";
}
