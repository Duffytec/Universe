// A moving survey, joined using the actual camera poses. Read the texture
// here only for verification. Normal play reads data only on measurement/export.
{
    auto state = std::make_unique<Game>(g);
    auto ui = std::make_unique<Display>(app.ui);
    g = scene(1831);
    app.ui.title = app.ui.paused = false;
    auto captures = app.path.parent_path() / (app.path.stem().string() + "-strips");
    r.sensor.folder = captures;
    g.kit.close();
    press(GLFW_KEY_3);
    auto& chain = r.sensor.trail;
    require(g.kit.path && chain.count == 1 && g.kit.mount == 1, "moving survey start");
    auto wide = std::make_unique<Game>(scene(1838));
    View lens(*wide, width, height), mobile(g, width, height);
    require(lens.pos == mobile.pos && lens.z == mobile.z && lens.sx == mobile.sx && lens.sy == mobile.sy,
            "calibrated wide angle road view");
    for (int i = 0; i < 3; ++i)
        paint();
    require(chain.count == 1, "stationary camera consumed slots");
    Control keys;
    keys.move = 1.;
    keys.direct = true;
    for (int j = 0; j < 28; ++j) {
        for (int a = 0; a < 24; ++a)
            g.step(keys);
        paint();
    }
    auto& q = r.sensor.frame;
    int slots = ScanTrail::capacity(r.stats.quality);
    log << "Mapping " << chain.count << "/" << slots << " stations travel " << chain.travel() << " m\n";
    require(chain.count == slots && chain.travel() > 15., "strip wrap");
    const auto size = size_t(q.beams) * q.rings * 4;
    std::vector<uint16_t> raw(size * chain.count);
    require(raw.size() * 2 <= 2 * 1024 * 1024, "mobile scan budget");
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, r.sensor.points);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA_INTEGER, GL_UNSIGNED_SHORT, raw.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    int self = 0;
    for (size_t j = 0; j < raw.size(); j += 4)
        if (raw[j + 2] && raw[j + 2] < 256 && (raw[j] & ScanTrail::transient))
            ++self;
    require(!self, "moving scan spent on own vehicle");
    size_t marked = 0, joined = 0;
    double worst = 0.;
    std::vector<V> samples;
    std::vector<int> sources;
    for (int slot = 0; slot < chain.count; ++slot) {
        const auto& p = chain.samples[slot];
        float matrix[16];
        p.matrix(chain.base, matrix);
        for (size_t j = slot * size; j < (slot + 1) * size; j += 4) {
            if (!raw[j + 2])
                continue;
            if (!chain.retain(slot, raw[j])) {
                ++marked;
                continue;
            }
            auto d = chain.base.axes(p.centre - chain.base.centre + p.point(raw[j], raw[j + 1], raw[j + 2]));
            auto column = [&](int i) { return V{matrix[i], matrix[i + 1], matrix[i + 2]}; };
            auto projected =
                column(12) + (column(0) * ((raw[j] & 32767) + .5) + column(4) * (raw[j + 1] + .5) + column(8)) *
                                 (raw[j + 2] / 256.);
            worst = std::max(worst, length(d - projected));
            ++joined;
            samples.push_back(d);
            sources.push_back(slot);
        }
    }
    log << "Moving survey " << joined << " valid, " << marked << " transient points omitted, matrix error "
        << worst << " m " << raw.size() * 2 << " bytes\n";
    require(worst < .0001 && joined > size * chain.count / 16 && marked > 10, "dynamic filtering");
    press(GLFW_KEY_5);
    require(g.kit.path && g.kit.trueColour && chain.count == slots, "map colours");
    press(GLFW_KEY_9);
    double now = g.proper;
    app.advance({});
    require(g.kit.hold && g.proper == now && r.stats.calls == 2 && r.stats.visible == 0, "paused mobile scan");
    press(GLFW_KEY_8);
    r.sensor.pump(true);
    require(r.sensor.result == Reading::Saved, "strip export");
    bool found = false;
    for (auto& file : fs::directory_iterator(captures)) {
        std::ifstream in(file.path() / "calibration.txt");
        std::string doc((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (doc.find("strip " + std::to_string(slots) + "\n") != std::string::npos &&
            doc.find("returns " + std::to_string(joined) + "\n") != std::string::npos)
            found = true;
    }
    require(found, "calibrated PLY");
    // Select a point from the historical section, behind the car, after
    // rotating the camera. Check against raw, independent double precision.
    auto& k = g.kit;
    k.yaw = .17;
    k.tilt = 1.29;
    k.distance = 59.;
    V fwd{sin(k.yaw) * cos(k.tilt), -sin(k.tilt), cos(k.yaw) * cos(k.tilt)};
    V up{sin(k.yaw) * sin(k.tilt), cos(k.tilt), cos(k.yaw) * sin(k.tilt)};
    V side{cos(k.yaw), 0., -sin(k.yaw)};
    V centre = chain.base.axes(chain.samples[chain.source(0)].centre - chain.base.centre) * .38;
    centre.y = -std::min(q.floor, k.distance * .65);
    V eye = centre - fwd * k.distance;
    double cost = 100., u = -1., v = -1.;
    for (size_t i = 0; i < samples.size(); ++i) {
        auto d = samples[i] - eye;
        auto z = d.Dot(fwd);
        if (z < .18 || samples[i].z > -12. || sources[i] == chain.head)
            continue;
        double x = .5 + .5 * d.Dot(side) * height / (z * .53 * width);
        double y = .5 - .5 * d.Dot(up) / (z * .53);
        double err = std::hypot(x - .53, y - .68);
        if (err < cost) {
            u = x;
            v = y;
            cost = err;
        }
    }
    require(cost < .23, "history in view");
    g.kit.sample(++app.shutters, u, v);
    paint();
    glFinish();
    paint();
    require(r.stats.sensor.marks == 1 && r.stats.sensor.picked && r.sensor.anchors[0].z < -8.,
            "historic return");
    double gap = 1.e5;
    for (size_t i = 0; i < samples.size(); ++i)
        if (sources[i] != chain.head)
            gap = std::min(gap, length(r.sensor.anchors[0] - samples[i]));
    log << "Historic GPU depth pick error " << gap << " m\n";
    require(gap < .00015, "frozen map point belongs to history");
    press(GLFW_KEY_9);
    press(GLFW_KEY_7);
    require(!k.hold && k.mount == 2 && chain.count == slots && !r.stats.sensor.marks, "rear mobile scan");
    press(GLFW_KEY_3);
    require(!g.sensing() && !r.sensor.points && !chain.count, "release mobile map");
    g = scene(1834);
    g.kit.close();
    press(GLFW_KEY_3);
    require(g.kit.path && g.kit.mount == 3 && chain.count == 1, "drone defaults to nadir");
    press(GLFW_KEY_4);
    require(g.kit.rotary && chain.rotary && chain.count == 1 && g.kit.mount == 1, "drone to rotary");
    press(GLFW_KEY_4);
    require(g.kit.panorama && !chain.count && !g.kit.path, "live ring to still");
    press(GLFW_KEY_ESCAPE);
    g = std::move(*state);
    app.ui = std::move(*ui);
    app.focusMotor = {};
    app.first = true;
    r.sensor.folder.clear();
    checkGL("mobile map");
}
