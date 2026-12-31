// Through the real hotkeys, on the same graphics context as the player.
{
    auto state = std::make_unique<Game>(g);
    auto ui = std::make_unique<Display>(app.ui);
    g = scene(1564);
    app.ui.title = app.ui.paused = false;
    auto captures = app.path.parent_path() / (app.path.stem().string() + "-captures");
    r.sensor.folder = captures;
    press(GLFW_KEY_5);
    require(g.kit.mode == FieldKit::Sweep && r.sensor.points, "scanner power on");
    // Compare thousands of returns to the original pixel depths, not a
    // terrain approximation or a separately rendered test surface.
    auto f = r.sensor.frame;
    std::vector<uint16_t> hits(size_t(f.rings) * f.beams * 4);
    std::vector<float> depth(size_t(f.width) * f.height);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, r.sensor.points);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA_INTEGER, GL_UNSIGNED_SHORT, hits.data());
    glBindTexture(GL_TEXTURE_2D, r.primary.depth);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, GL_FLOAT, depth.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    int count = 0;
    double worst = 0., worstNear = 0., sum = 0.;
    for (size_t j = 0; j < hits.size(); j += 4) {
        if (!hits[j + 2])
            continue;
        ++count;
        int x = hits[j], y = hits[j + 1];
        require(x < f.width && y < f.height, "beam outside sensor");
        double z = hits[j + 2] / 256., d = depth[size_t(y) * f.width + x];
        double truth = .08 / (1. - d * (1. - .08 / 32768.));
        double err = std::abs(z - truth);
        worst = std::max(worst, err);
        if (z <= 32.)
            worstNear = std::max(worstNear, err);
        sum += err;
        if (err >= .0021 + .0000014 * z * z)
            log << "Scan " << x << " " << y << " depth " << std::setprecision(10) << d << " expected " << truth
                << " actual " << z << " err " << err << " source " << f.width << "x" << f.height << "\n";
        require(z > 0. && z <= 248. && err < .0021 + .0000014 * z * z, "beam depth / range");
    }
    require(count > f.beams * f.rings / 3 && worstNear < .0038, "near scanner precision");
    log << "Depth vs cloud " << count << " returns, mean " << sum / count << " m, max " << worst
        << " m, near max " << worstNear << " m\n";
    press(GLFW_KEY_8);
    r.sensor.pump(true);
    require(r.sensor.result == Reading::Saved && !r.sensor.photo.buffer, "asynchronous shutter");
    auto shot = fs::directory_iterator(captures)->path();
    require(fs::file_size(shot / "camera.bmp") == 54u + size_t((f.width * 3u + 3u) & ~3u) * f.height &&
                fs::file_size(shot / "calibration.txt") > 200 && fs::file_size(shot / "cloud.ply") > 10000,
            "synchronized image cloud and pose");
    press(GLFW_KEY_5);
    press(GLFW_KEY_9);
    auto before = g.proper;
    app.advance({});
    require(g.kit.mode == FieldKit::Cloud && g.kit.hold && g.proper == before && r.stats.calls == 2,
            "inspect without rerender");
    double yaw = g.kit.yaw;
    app.first = false;
    app.click(GLFW_PRESS);
    app.mouse(app.lastX + 68., app.lastY + 13.);
    app.click(GLFW_RELEASE);
    g.kit.magnify(3.);
    paint();
    require(g.kit.yaw != yaw && g.kit.distance < 15. && r.stats.calls == 2, "orbit point cloud");
    press(GLFW_KEY_9);
    press(GLFW_KEY_5);
    require(!g.sensing() && !r.sensor.fb && !r.sensor.points, "release scanner");
    press(GLFW_KEY_4);
    auto scan = r.sensor.frame;
    double epoch = g.proper;
    require(scan.panorama && g.kit.hold && scan.captured == 1 && scan.views() == 4 && scan.sx == 1. &&
                scan.sy == 1. && !r.sensor.frozen(g),
            "ring start over live view");
    std::vector<uint16_t> packed(size_t(scan.rings) * scan.beams * scan.views() * 4);
    std::vector<float> localDepth(size_t(scan.width) * scan.height);
    require(packed.size() * 2 <= 2 * 1024 * 1024, "survey budget");
    int all = 0;
    log << "360 survey";
    for (int side = 0; side < 4; ++side) {
        if (side == 1)
            press(GLFW_KEY_8);
        else if (side)
            paint();
        app.advance({});
        require(g.proper == epoch && r.sensor.frame.captured == side + 1 && r.sensor.frozen(g) == (side == 3) &&
                    r.stats.sensor.panels == side + 1,
                "one quadrant per frame");
        if (side < 3)
            require(!r.sensor.photo.fence, "partial survey exported");
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, r.sensor.points);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA_INTEGER, GL_UNSIGNED_SHORT, packed.data());
        glBindTexture(GL_TEXTURE_2D, r.primary.depth);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, GL_FLOAT, localDepth.data());
        glBindTexture(GL_TEXTURE_2D, 0);
        int good = 0;
        size_t stride = packed.size() / 4;
        for (size_t j = side * stride; j < (side + 1) * stride; j += 4) {
            if (!packed[j + 2])
                continue;
            int x = packed[j], y = packed[j + 1];
            require(x < scan.width && y < scan.height, "survey sample address");
            double z = packed[j + 2] / 256., d = localDepth[size_t(y) * scan.width + x];
            double truth = .08 / (1. - d * (1. - .08 / 32768.));
            require(std::abs(z - truth) < .0021 + .0000014 * z * z, "quadrant uses current ranged pixel");
            ++good;
        }
        require(good > scan.beams * scan.rings / 5, "empty angular sector");
        log << " " << good;
        all += good;
    }
    r.sensor.pump(true);
    require(r.sensor.result == Reading::Saved, "survey shutter");
    bool joined = false;
    for (auto& file : fs::directory_iterator(captures)) {
        if (file.path() == shot || !file.is_directory())
            continue;
        auto dir = file.path();
        std::ifstream in(dir / "calibration.txt");
        std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (data.find("views 4") != std::string::npos &&
            data.find("returns " + std::to_string(all) + "\n") != std::string::npos)
            joined = !fs::exists(dir / "camera.bmp") && fs::file_size(dir / "cloud.ply") >= 15 * size_t(all);
    }
    require(joined, "all sectors share a single calibrated PLY");
    paint();
    require(r.stats.calls == 2 && r.stats.visible == 0, "frozen ring bypasses scene");
    log << ", total " << all << " in " << packed.size() * 2 << " bytes, held draw calls " << r.stats.calls
        << "\n";
    {
        // Select two real angular samples through native window coordinates.
        // Verify that the GPU returns a member of the sampled point set, not
        // a distance reconstructed from a distant surface under the mouse.
        auto& k = g.kit;
        double a = k.yaw, b = k.tilt;
        V rAxis{cos(a), 0., -sin(a)}, up{sin(a) * sin(b), cos(b), cos(a) * sin(b)};
        V ahead{sin(a) * cos(b), -sin(b), cos(a) * cos(b)};
        auto vertex = [&](size_t j) {
            double z = packed[j + 2] / 256.;
            double x = ((packed[j] + .5) * 2. / scan.width - 1.) * z;
            double y = ((packed[j + 1] + .5) * 2. / scan.height - 1.) * z;
            auto face = j / (packed.size() / 4);
            return face == 1 ? V{z, y, -x} : face == 2 ? V{-x, y, -z} : face == 3 ? V{-z, y, x} : V{x, y, z};
        };
        int ww, hh;
        glfwGetWindowSize(w, &ww, &hh);
        auto aim = [&](double fx, double fy) {
            double u = 0., v = 0., cost = 1.e10;
            for (size_t j = 0; j < packed.size(); j += 4) {
                if (!packed[j + 2])
                    continue;
                auto q = vertex(j) + ahead * k.distance;
                double z = q.Dot(ahead);
                if (z < .18)
                    continue;
                double x = .5 + .5 * q.Dot(rAxis) * height / (z * .53 * width);
                double y = .5 - .5 * q.Dot(up) / (z * .53);
                double d = std::hypot(x - fx, y - fy);
                if (d < cost) {
                    cost = d;
                    u = x;
                    v = y;
                }
            }
            require(cost < .067, "visible measurement sample");
            app.mouse(u * ww, v * hh);
            app.click(GLFW_PRESS);
            app.click(GLFW_RELEASE);
            paint();
            require(r.stats.calls == 3 && r.sensor.ruler.fence, "only the measurement patch");
            glFinish();
            paint();
            int i = r.stats.sensor.marks - 1;
            require(i >= 0 && i < 2 && r.stats.calls == 2, "measurement readback returns idle");
            auto mark = r.stats.sensor.pins[i];
            require(std::hypot((mark.x - u) * width, (mark.y - v) * height) < 3.5, "clicked point projection");
            auto sample = r.sensor.anchors[i];
            double gap = 1.e5;
            for (size_t j = 0; j < packed.size(); j += 4)
                if (packed[j + 2])
                    gap = std::min(gap, length(sample - vertex(j)));
            require(gap < .00004, "point belongs to lidar");
            return sample;
        };
        auto left = aim(.413, .569);
        auto right = aim(.596, .55);
        double metres = length(right - left);
        require(metres > 3. && r.stats.sensor.marks == 2 &&
                    std::abs(r.stats.sensor.distance - metres) < 1.e-6 &&
                    std::abs(r.stats.sensor.rise - (right - left).y) < 1.e-6,
                "survey ruler in metres");
        auto start = r.stats.sensor.pins[0];
        app.click(GLFW_PRESS);
        app.mouse(app.lastX + 49., app.lastY + 11.);
        app.click(GLFW_RELEASE);
        paint();
        require(r.stats.calls == 2 && std::abs(r.stats.sensor.distance - metres) < 1.e-6 &&
                    std::abs(start.x - r.stats.sensor.pins[0].x) > .0001,
                "anchors follow orbit");
        log << "Ruler " << metres << " m, rise " << r.stats.sensor.rise << " m; drag preserves world anchors\n";
        press(GLFW_KEY_BACKSPACE);
        require(!r.stats.sensor.marks && !r.sensor.ruler.buffer && !r.sensor.tile, "ruler release");
    }
    press(GLFW_KEY_4);
    require(!g.kit.hold && !g.kit.panorama && r.sensor.frame.views() == 1, "live after survey");
    press(GLFW_KEY_0);
    auto savedQuality = r.stats.quality;
    for (int q : {0, 1, 2}) {
        r.stats.quality = q;
        press(GLFW_KEY_5);
        require(r.sensor.frame.rings == (q == 2 ? 128 : q ? 96 : 64), "adaptive scan allocation");
        press(GLFW_KEY_0);
    }
    r.stats.quality = savedQuality;
    press(GLFW_KEY_6);
    press(GLFW_KEY_7);
    View front(g, width, height);
    press(GLFW_KEY_7);
    View rear(g, width, height);
    press(GLFW_KEY_7);
    require(front.z.Dot(rear.z) < -.9 && View(g, width, height).z.y < -.999, "camera mounts");
    press(GLFW_KEY_6);
    require(g.kit.mode == FieldKit::LowLight, "low light");
    press(GLFW_KEY_6);
    require(g.kit.mode == FieldKit::Depth, "range camera");
    glFinish();
    paint();
    require(r.stats.sensor.metres > .3 && r.stats.sensor.metres < 6., "nadir meter and delayed sample");
    press(GLFW_KEY_ESCAPE);
    require(!g.sensing() && !app.ui.paused, "sensor return");
    g = scene(1649);
    paint();
    require(g.mode == Mode::Drone && View(g, width, height).z.y < -.999, "drone nadir");
    g = scene(1652);
    paint();
    require(g.sailing() && r.sensor.points, "skiff sensor");
    checkGL("field kit");
    g = std::move(*state);
    app.ui = std::move(*ui);
    app.focusMotor = {};
    app.first = true;
    r.sensor.folder.clear();
    log << "Synchronized PLY, RGB, pose, inspection, camera, drone and water OK\n";
}
