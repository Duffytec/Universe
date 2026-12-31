if (which == int(Exercise::AvenueWest)) {
    auto identity = g.roadSkin().key;
    auto before = g.proper;
    press(GLFW_KEY_Y);
    require(g.paired() && u.driver.moving() && !g.airborneCamera(), "launch from moving car");
    press(GLFW_KEY_3);
    auto truckStrip = g.kit.path;
    advance(248);
    require(truckStrip && g.kit.path && g.kit.path != truckStrip && g.kit.mount == 3,
            "strip did not switch lenses on launch");
    press(GLFW_KEY_ESCAPE);
    require(g.airborneCamera() && u.driver.moving() && std::abs(g.proper - before - 248 * tick) < 1.e-7,
            "separate camera clock");
    auto d = g.drone.pos;
    auto p = g.car.pos;
    {
        View film(g, width, height);
        double x, y;
        require(film.exterior && length(film.pos - d) < 1.e-6 &&
                    film.project(app.cameraPilot.subject.unit.centre(), x, y) && std::abs(x) < .12 &&
                    std::abs(y) < .12,
                "camera lost its driver");
    }
    press(GLFW_KEY_6);
    press(GLFW_KEY_8);
    advance(4);
    require(g.kit.mode == FieldKit::Colour && g.kit.capture > 0, "airborne RGB");
    press(GLFW_KEY_ESCAPE);
    press(GLFW_KEY_3);
    advance(118);
    require(g.kit.path && g.kit.mount == 3 && r.sensor.trail.count >= 2 && View(g, width, height).z.y < -.9999,
            "map from moving aerial lens");
    press(GLFW_KEY_9);
    double stop = g.proper;
    auto hold = g.drone.pos, car = g.car.pos;
    advance(4);
    require(g.proper == stop && g.drone.pos == hold && g.car.pos == car, "both plants frozen");
    press(GLFW_KEY_ESCAPE);
    press(GLFW_KEY_V);
    require(g.flyingCamera() && u.driver.moving(), "manual camera automatic car");
    Control sticks;
    sticks.lift = 1.;
    sticks.strafe = .56;
    sticks.direct = true;
    double lift = g.drone.pos.y;
    advance(241, sticks);
    require(u.driver.engaged() && g.drone.pos.y > lift + 6. && flat(g.car.pos, p) > 4. &&
                g.roadSkin().key == identity,
            "dual input");
    press(GLFW_KEY_V);
    advance(3, sticks);
    require(!g.flyingCamera() && g.paired() && u.driver.engaged(), "air input leaked into wheels");
    advance(96);
    press(GLFW_KEY_Y);
    require(!g.paired() && u.driver.engaged(), "return without cancelling driver");
    log << "Car and drone single clock, moving cloud, RGB, manual lens and wheel handback OK\n";
}
