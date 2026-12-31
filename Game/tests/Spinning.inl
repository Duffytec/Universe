{
    auto original = std::make_unique<Game>(g);
    auto display = std::make_unique<Display>(app.ui);
    app.ui.title = app.ui.paused = false;
    g = scene(1831);
    g.kit.close();
    auto captures = app.path.parent_path() / (app.path.stem().string() + "-turns");
    r.sensor.folder = captures;
    press(GLFW_KEY_3);
    press(GLFW_KEY_4);
    auto& s = r.sensor;
    auto& ring = s.trail;
    int quality = r.stats.quality;
    require(g.kit.path && g.kit.rotary && !g.kit.hold && ring.rotary && ring.count == 1,
            "continuous survey entry");
    const int limit = ScanTrail::ringSlots(quality, 4);
    auto start = ring.base;
    paint();
    require(r.stats.calls == 2 && r.stats.visible == 0 && ring.count == 1, "cached interval");
    // Capture from a real steering input while testing both time bases.
    Control cmd;
    cmd.move = 1.;
    cmd.direct = true;
    for (int j = 0; j < limit * 2 + 5; ++j) {
        cmd.turn = j > 3 ? .7 : 0.;
        for (int u = 0; u < 5; ++u)
            g.step(cmd);
        paint();
        require(r.primary.w == ScanTrail::raster(quality) && r.primary.h == r.primary.w, "quadrant raster");
        const auto& p = ring.samples[ring.head];
        V expected = forward(azimuth(start.z) + ((j + 1) & 3) * (.5 * pi));
        require(expected.Dot(p.z) > .999999 && p.sx == 1. && p.sy == 1., "sector bearing");
    }
    require(ring.count == limit && ring.travel() > .15 && s.complete() && ring.hertz() > 0., "ring history");
    require(std::abs(wrap(azimuth(start.z) - g.car.yaw)) > .005, "yaw did not change");
    // The atlas is completely populated after the wrap. Check colour
    // classification and local coordinates on all sides of the vehicle.
    auto elements = size_t(s.frame.beams) * s.frame.rings * 4;
    std::vector<uint16_t> raw(elements * limit);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, s.points);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA_INTEGER, GL_UNSIGNED_SHORT, raw.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    size_t count = 0, rejected = 0, active = 0, seen[4]{};
    double worst = 0., edge = 0.;
    for (int face = 0; face < limit; ++face) {
        const auto& pose = ring.samples[face];
        float T[16];
        pose.matrix(ring.base, T);
        auto column = [&](int i) { return V{T[i], T[i + 1], T[i + 2]}; };
        for (size_t j = face * elements; j < (face + 1) * elements; j += 4) {
            if (!raw[j + 2])
                continue;
            bool moving = raw[j] & ScanTrail::transient;
            if (!ring.retain(face, raw[j])) {
                ++rejected;
                continue;
            }
            if (moving)
                ++active;
            V ray = pose.point(raw[j], raw[j + 1], raw[j + 2]);
            V world = pose.centre + ray;
            V measured = ring.base.axes(world - ring.base.centre);
            V local =
                column(12) + (column(0) * ((raw[j] & 32767) + .5) + column(4) * (raw[j + 1] + .5) + column(8)) *
                                 (raw[j + 2] / 256.);
            worst = std::max(worst, length(measured - local));
            edge = std::max(edge, std::abs(asin(ray.y / length(ray))));
            ++seen[face % 4];
            ++count;
        }
    }
    log << "Rotary " << ring.hertz() << " Hz, " << count << " returns, moving " << active << " removed "
        << rejected << ", max projection error " << worst << " m, pitch " << edge * 180. / pi << " deg, "
        << raw.size() * 2 << " B\n";
    for (auto n : seen)
        require(n > elements / 32, "blind sector");
    require(active && rejected && worst < .0001 && edge < .532 && raw.size() * 2 <= 2 * 1024 * 1024,
            "angular grid");
    auto head = ring.head;
    press(GLFW_KEY_5);
    require(g.kit.trueColour && ring.head == head, "colour resample");
    press(GLFW_KEY_9);
    require(g.kit.hold && s.frozen(g) && r.stats.calls == 2 && ring.head == head, "freeze rotating head");
    press(GLFW_KEY_8);
    s.pump(true);
    require(s.result == Reading::Saved, "turn export");
    bool found = false;
    for (auto& entry : fs::directory_iterator(captures)) {
        std::ifstream f(entry.path() / "calibration.txt");
        std::string doc((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (doc.find("rotation_quadrants 4\n") != std::string::npos &&
            doc.find("returns " + std::to_string(count) + "\n") != std::string::npos)
            found = true;
    }
    require(found, "rotary exports include pose, range and rotation");
    press(GLFW_KEY_9);
    press(GLFW_KEY_7);
    require(!g.kit.rotary && !ring.rotary && g.kit.path && ring.count == 1, "return to linear survey");
    press(GLFW_KEY_3);
    require(!g.sensing() && !s.points && !ring.count, "release spinning scanner");
    // The fifth exposure fills the otherwise blind cone under a drone.
    g = scene(2159);
    for (int j = 0; j < 5; ++j) {
        for (int u = 0; u < 4; ++u)
            g.step({});
        paint();
    }
    require(s.complete() && ring.rotary && ring.sectors == 5 && ring.head == 4, "downward acquisition");
    const auto& down = ring.samples[4];
    require(down.z.y < -.999 && down.y.Dot(ring.base.z) > .999, "nadir axis");
    glBindFramebuffer(GL_FRAMEBUFFER, s.fb);
    glReadPixels(0, 4 * s.frame.rings, s.frame.beams, s.frame.rings, GL_RGBA_INTEGER, GL_UNSIGNED_SHORT,
                 raw.data());
    int below = 0, ground = 0;
    for (size_t i = 0; i < elements; i += 4) {
        if (!raw[i + 2])
            continue;
        auto v = down.point(raw[i], raw[i + 1], raw[i + 2]);
        if (std::abs(v.x) + std::abs(v.z) < 6. && v.y < -2.) {
            ++below;
            if (std::abs(down.centre.y + v.y - g.floorAt(down.centre + v)) < 1.)
                ++ground;
        }
    }
    log << "Nadir " << below << " direct returns, " << ground << " on terrain from " << s.frame.floor << " m\n";
    require(below > 20 && ground > 10, "ground blind cone");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    press(GLFW_KEY_8);
    s.pump(true);
    require(s.result == Reading::Saved && ring.count == 5 && ring.head == 4,
            "downward export reused the live sweep");
    press(GLFW_KEY_4);
    require(g.kit.panorama && !ring.count && !g.kit.path, "airborne to parked ring");
    press(GLFW_KEY_ESCAPE);
    g = std::move(*original);
    app.ui = std::move(*display);
    app.focusMotor = {};
    app.first = true;
    s.folder.clear();
    checkGL("rotary survey");
}
