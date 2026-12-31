{
    int shown = 0, exact = 0, occluded = 0, rounded = 0, shifted = 0;
    // A full batch of vehicles aligned along one sight line. Every ring must
    // be reachable at a real pixel, even along the edge of a small canvas.
    int stress = 0;
    for (auto size : {std::pair{800, 450}, {1024, 768}, {1920, 1080}, {3440, 1440}}) {
        VehiclePick stack;
        stack.width = size.first;
        stack.height = size.second;
        for (int k = 0; k < 128; ++k) {
            VehiclePick::Mark m;
            m.motor.distance = 100. + k;
            m.x0 = m.y0 = 0.;
            m.x1 = m.y1 = 1.;
            for (auto& row : m.mask)
                row = 0xffff;
            if (k >= 96) {
                m.x = .997;
                m.y = .988;
            }
            stack.marks.push_back(m);
        }
        stack.placeMarkers();
        require(stack.hit(.5, .5, false) == 0, "initial reticle chose a displaced mark");
        double unit = std::min(stack.width / 1160., stack.height / 720.);
        for (int k = 0; k < int(stack.marks.size()); ++k) {
            auto& m = stack.marks[k];
            int px = int(std::round(m.x * stack.width)), py = int(std::round(m.y * stack.height));
            for (int dx = -1; dx <= 1; ++dx)
                for (int dy = -1; dy <= 1; ++dy) {
                    require(stack.hit(double(px + dx) / stack.width, double(py + dy) / stack.height) == k,
                            "overlapping vehicle rings");
                    ++stress;
                }
            require(py >= 64 * unit && py <= stack.height - 87 * unit, "marker under command bar");
        }
        require(stack.hit(1. - 88. * unit / stack.width, 1. - 47. * unit / stack.height) < 0,
                "hover through transfer button");
    }
    log << "Vehicle pick stress " << stress << " pointer samples OK\n";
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
            int pixel = p.hit(std::round(a.x * width) / width, std::round(a.y * height) / height);
            if (pixel >= 0 && p.marks[pixel].motor.unit.skin.key == a.motor.unit.skin.key)
                ++rounded;
            if (std::hypot((a.x - a.anchorX) * width, (a.y - a.anchorY) * height) > 1.)
                ++shifted;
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
            app.mouse(std::round(ww * x), std::round(hh * y));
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
    log << "Vehicle visibility tests " << shown << " handed off, marker centres " << exact
        << ", integer clicks " << rounded << ", moved " << shifted << ", hides " << occluded
        << " van, query ms " << seconds * 1000. / 30. << "\n";
    require(shown > 8 && exact == shown && rounded == shown, "readable transfer targets");
}
