{
    auto prior = std::make_unique<Game>(g);
    g = scene(2203);
    paint();
    require(g.lamps == Game::Lamps::Adaptive && r.stats.mainBeam > .9f && r.stats.projectors == 1, "open beam");
    press(GLFW_KEY_APOSTROPHE);
    require(g.lamps == Game::Lamps::Dipped && r.stats.mainBeam == 0.f && r.stats.driverLights > .99f,
            "dip stalk");
    press(GLFW_KEY_APOSTROPHE);
    require(g.lamps == Game::Lamps::Main && r.stats.mainBeam == 1.f, "main beam");
    press(GLFW_KEY_APOSTROPHE);
    require(g.lamps == Game::Lamps::Marker && !r.stats.driverLights, "marker setting");
    press(GLFW_KEY_APOSTROPHE);
    require(g.lamps == Game::Lamps::Adaptive && r.stats.mainBeam > .9f, "automatic stalk");
    const auto origin = g.car.pos, f = forward(g.car.yaw), side = right(g.car.yaw);
    int w = r.primary.w, h = r.primary.h;
    std::vector<unsigned char> dark(w * h * 4), current(dark);
    std::vector<float> depth(w * h);
    auto read = [&] {
        r.primary.bind();
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, current.data());
        glReadPixels(0, 0, w, h, GL_DEPTH_COMPONENT, GL_FLOAT, depth.data());
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, width, height);
    };
    g.lamps = Game::Lamps::Marker;
    paint();
    read();
    dark = current;
    int lit = 0, farCount = 0;
    double shift[2]{};
    for (int i = 0; i < 4; ++i) {
        g.lamps = i ? Game::Lamps::Main : Game::Lamps::Dipped;
        g.wheelAngle = i == 3 ? .27 : i == 2 ? -.27 : 0.;
        paint();
        read();
        const View view(g, width, height);
        int nearCount = 0, distant = 0;
        double dx = 0., weight = 0.;
        for (int k = 0; k < w * h; ++k) {
            if (depth[k] >= 1.f)
                continue;
            double difference = current[4 * k + 1] - dark[4 * k + 1];
            if (difference <= 1.)
                continue;
            V ray = view.z + view.x * ((2. * (k % w + .5) / w - 1.) * view.sx) +
                    view.y * ((2. * (k / w + .5) / h - 1.) * view.sy);
            V q = (view.pos - origin) + ray * (.08 / (1. - depth[k] * (1. - .08 / 32768.)));
            double z = q.Dot(f), x = q.Dot(side);
            if (z <= 5. || std::abs(x) > 17. || std::abs(q.y) > 5.)
                continue;
            if (z > 48. && z < 131.)
                ++distant;
            if (z > 11. && z < 37.) {
                dx += difference * x / z;
                weight += difference;
                ++nearCount;
            }
        }
        log << "Lights " << i << " near " << nearCount << " far " << distant << " angle "
            << dx / std::max(weight, 1.) << "\n";
        if (i == 0) {
            lit = nearCount;
            farCount = distant;
        }
        if (i == 1)
            require(distant > farCount + 50, "no high beam reach");
        if (i > 1)
            shift[i - 2] = dx / std::max(weight, 1.);
    }
    require(lit > 500 && shift[1] > shift[0] + .07, "steered light coverage");
    // Inspect the same world-space patch of deck in two captures. Exclude
    // the lead car itself by depth, so this checks the projected shadow.
    g = scene(2200);
    paint();
    read();
    dark = current;
    const auto clearDepth = depth;
    g = scene(2218);
    paint();
    read();
    const View bridge(g, width, height);
    int samples = 0;
    double clear = 0., behind = 0.;
    for (int k = 0; k < w * h; ++k) {
        if (depth[k] >= 1.f || std::abs(depth[k] - clearDepth[k]) > .000001f)
            continue;
        V ray = bridge.z + bridge.x * ((2. * (k % w + .5) / w - 1.) * bridge.sx) +
                bridge.y * ((2. * (k / w + .5) / h - 1.) * bridge.sy);
        V q = (bridge.pos - origin) + ray * (.08 / (1. - depth[k] * (1. - .08 / 32768.)));
        double z = q.Dot(f), x = q.Dot(side);
        if (z > 24. && z < 58. && std::abs(x) < .75 && std::abs(q.y) < 4.) {
            clear += dark[k * 4 + 1];
            behind += current[k * 4 + 1];
            ++samples;
        }
    }
    log << "Lead shadow " << samples << " pixels, " << clear / std::max(samples, 1) << " -> "
        << behind / std::max(samples, 1) << "\n";
    require(samples > 18 && behind < .89 * clear, "beam passing through leading car");
    g = scene(2204);
    paint();
    require(r.stats.mainBeam < .03f, "failed to dip for lead vehicle");
    g = scene(2208);
    paint();
    require(!r.stats.mainBeam && r.stats.driverLights > .5f, "rain should suppress high beams");
    g = scene(2216);
    paint();
    require(!r.stats.projectors && !r.stats.driverLights, "projectors in clear daylight");
    g = scene(2217);
    paint();
    require(r.stats.projectors && r.stats.driverLights > .45f, "wet daylight illumination");
    g = std::move(*prior);
    paint();
    checkGL("adaptive headlights");
}
