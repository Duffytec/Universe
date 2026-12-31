{
    int shown = 0, exact = 0, occluded = 0;
    double seconds = 0.;
    for (int number : {1635, 1637, 1662, 1730, 1735, 1564, 1566}) {
        g = scene(number);
        paint();
        // Distant reticles are asynchronous. Enter directly from the
        // first frame for 1735, and after the depth query for 1730.
        if (number == 1730) {
            // A pending range from the previous bicycle must not delay
            // the drone's first sample or overwrite the new selection.
            auto aim = g.aimVehicle({}, View(g, width, height).pos, View(g, width, height).z);
            require(aim && r.sensor.probing == aim.unit.skin.key, "new reticle supersedes pending sample");
            glFinish();
            paint();
        }
        auto preferred = app.focusMotor;
        auto before = g.proper;
        press(GLFW_KEY_1);
        auto& p = app.ui.vehicles;
        require(p.active && p.selected() && !p.marks.empty(), "nonempty motor picker");
        if (number == 1635 || number == 1637 || number == 1662 || number == 1730)
            require(preferred && p.selected()->motor.unit.skin.key == preferred.unit.skin.key,
                    "reticle and pick agree");
        auto key = p.selected()->motor.unit.skin.key;
        if (number == 1735) {
            auto view = View(g, width, height);
            auto target = g.aimVehicle({}, view.pos, view.z);
            require(target && key == target.unit.skin.key, "pick centre before asynchronous reticle");
        }
        for (const auto& a : p.marks) {
            ++shown;
            int hit = p.hit(a.x, a.y);
            if (hit >= 0 && p.marks[hit].motor.unit.skin.key == a.motor.unit.skin.key)
                ++exact;
            auto copy = std::make_unique<Game>(g);
            require(copy->takeWheel(a.motor) && copy->roadSeat() &&
                        copy->roadSkin().key == a.motor.unit.skin.key,
                    "all published vehicles are driveable");
        }
        app.advance({});
        press(GLFW_KEY_TAB);
        require(g.proper == before && r.stats.terrainPatches == 0 && r.stats.calls < 4,
                "select without advancing time or redrawing the street");
        press(GLFW_KEY_LEFT);
        require(p.selected() && p.selected()->motor.unit.skin.key == key, "cycle back to chosen motor");
        if (number == 1635) {
            // Place a phantom of the near van directly behind it on the same ray.
            // No new world draw, this bay must not pass the original depth.
            auto van = p.selected()->motor.unit;
            V eye = View(g, width, height).pos;
            auto behind = bayMotor(eye + (van.centre() - eye) * 2. - V{0., van.skin.size().y * .5, 0.}, van.yaw,
                                   van.up, van.skin.model);
            auto& bays = r.scenes[0].urban.bays;
            bays.push_back(behind);
            glFinish();
            double then = glfwGetTime();
            for (int loop = 0; loop < 30; ++loop)
                p.sampleRoad(r, g, width, height, key);
            seconds = glfwGetTime() - then;
            bays.pop_back();
            require(p.selected() && p.selected()->motor.unit.skin.key == key, "front motor retained");
            for (const auto& a : p.marks)
                require(a.motor.unit.skin.key != behind.skin.key, "hidden van rejected");
            ++occluded;
            press(GLFW_KEY_J);
            require(g.roadSeat() && app.ui.driver.moving() && g.roadSkin().key == key,
                    "one step pick autopilot");
            app.ui.driver.release();
            app.ui.road = {};
        } else if (number == 1730) {
            press(GLFW_KEY_V);
            require(app.ui.scout.tracking() && app.ui.scout.subject.unit.skin.key == key,
                    "one step aerial tracking");
            app.ui.scout.release();
        } else if (number == 1637 || number == 1662 || number == 1735) {
            int ww, hh;
            glfwGetWindowSize(w, &ww, &hh);
            auto x = p.selected()->x, y = p.selected()->y;
            app.mouse(ww * x, hh * y);
            app.click(GLFW_PRESS);
            app.click(GLFW_RELEASE);
            paint();
            require(g.roadSeat() && g.roadSkin().key == key, "pick visible model by mouse");
        } else {
            auto mode = g.mode;
            press(GLFW_KEY_ESCAPE);
            require(!p.active && g.mode == mode && g.proper == before, "cancel vehicle selection");
        }
        require(!p.active && !app.menu(), "close picker");
    }
    app.clearDrive();
    log << "Vehicle visibility tests " << shown << " handed off, marker centres " << exact << ", hides "
        << occluded << " van, query ms " << seconds * 1000. / 30. << "\n";
    require(shown > 8 && exact > shown * .87, "readable transfer targets");
}
