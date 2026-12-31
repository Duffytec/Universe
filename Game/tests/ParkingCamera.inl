{
    auto previous = std::make_unique<Game>(g);
    g = scene(1893);
    double speed = g.velocity;
    press(GLFW_KEY_7);
    require(RearLens::live(g) && g.velocity == speed, "rear camera must not brake");
    press(GLFW_KEY_6);
    require(RearLens::live(g) && g.kit.mode == FieldKit::LowLight, "parking night camera");
    press(GLFW_KEY_6);
    require(RearLens::live(g) && g.kit.mode == FieldKit::Depth, "parking depth camera");
    press(GLFW_KEY_7);
    require(!g.sensing(), "return from bumper view");
    int clear = 0, checks = 0, invalid = 0;
    double worst = 0.;
    for (int kind = 0; kind < MotorSkin::Bike; ++kind) {
        g = scene(1891 + kind);
        g.kit.park();
        g.wheelAngle = 0.;
        g.velocity = -1.;
        RearLens fit(g);
        // Anchor to the forward-most vertex of the test estate. Geometry
        // positions, not the centre of the car or a collision sphere.
        auto& model = stock(Estate);
        double nose = model.span.z * .5 - model.centre.z;
        int count = int(g.traffic.fleet.rest.size());
        for (double gap : {-1., .33, .672, 1.58, 3.73}) {
            g.traffic.fleet.rest.resize(count);
            if (gap > 0.) {
                V p = g.car.pos + fit.back * (fit.length + gap + nose);
                g.traffic.fleet.rest.push_back({bayMotor(p, g.car.yaw, fit.up, 3), {}});
            }
            r.sensor.lastProbe = -1.;
            paint();
            glFinish();
            r.sensor.pump();
            const double d = r.sensor.range;
            if (gap < 0.) {
                if (d < 0.)
                    ++clear;
                else
                    log << "Self-return or roadway " << kind << " at " << d << " m\n";
            } else {
                ++checks;
                worst = std::max(worst, std::abs(d - gap));
                if (d < gap - .009 || d > gap + .123) {
                    log << "Rear body " << kind << " expected " << gap << " m, returned " << d << " m\n";
                    ++invalid;
                }
            }
        }
    }
    log << "Rear camera probes " << clear << " clear, " << checks << " distances, " << invalid
        << " invalid, max " << worst << " m\n";
    int projected = 0, located = 0;
    for (int shot : {1967, 1968, 1969, 1976, 1978}) {
        g = scene(shot);
        RearLens a(g);
        View v(g, width, height);
        r.begin();
        r.draw(g, width, height);
        std::vector<unsigned char> pixels(4 * width * height);
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        r.finish();
        // Numerically integrate the rear axle and the two bumper corners.
        // The GPU uses a closed form inverse to find these curves per pixel.
        int used = 0, found = 0;
        V axle = g.car.pos + a.back * (a.length - a.overhang);
        double yaw = 0.;
        for (int j = 1; j <= 400; ++j) {
            double delta = .01 * tan(g.wheelAngle) / (2. * g.runningGear().halfBase);
            axle += (a.back * cos(yaw + .5 * delta) + a.rightAxis * sin(yaw + .5 * delta)) * .01;
            yaw += delta;
            if (j % 7)
                continue;
            V z = a.back * cos(yaw) + a.rightAxis * sin(yaw);
            V x = a.rightAxis * cos(yaw) - a.back * sin(yaw);
            for (double s : {-1., 1.}) {
                V point = axle + z * a.overhang + x * (a.halfWidth * s);
                point.y = g.floorAt(point);
                double u, t;
                if (!v.project(point, u, t))
                    continue;
                int cx = int((1. - u) * width * .5), cy = int((1. + t) * height * .5);
                if (cx < 7 || cx >= width - 7 || cy < 7 || cy >= height - 7)
                    continue;
                ++used;
                bool bright = false;
                for (int yy = cy - 5; yy <= cy + 5; ++yy)
                    for (int xx = cx - 5; xx <= cx + 5; ++xx) {
                        auto p = &pixels[(yy * width + xx) * 4];
                        bright |= (p[1] > 133 && p[1] > p[0] + 43 && p[2] > p[0] + 24) ||
                                  (p[0] > 136 && p[0] > p[2] + 73);
                    }
                found += bright;
            }
        }
        log << "Backing rails " << shot << " " << found << "/" << used << "\n";
        projected += used;
        located += found;
    }
    require(clear == MotorSkin::Bike && !invalid, "rear obstacle reading");
    require(projected > 240 && located > .92 * projected, "steering prediction not on ground");
    g = std::move(*previous);
    paint();
    checkGL("rear view guidance");
}
