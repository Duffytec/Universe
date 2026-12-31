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
    app.mouse(app.lastX + 68., app.lastY + 13.);
    g.kit.magnify(3.);
    paint();
    require(g.kit.yaw != yaw && g.kit.distance < 15. && r.stats.calls == 2, "orbit point cloud");
    press(GLFW_KEY_9);
    press(GLFW_KEY_5);
    require(!g.sensing() && !r.sensor.fb && !r.sensor.points, "release scanner");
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
