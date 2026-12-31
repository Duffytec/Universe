{
    auto prior = std::make_unique<Game>(g);
    int total = 0;
    for (int id : {2169, 2170}) {
        g = scene(id);
        require(!g.traffic.fleet.rest.empty(), "test car missing");
        const auto& car = g.traffic.fleet.rest.back().car;
        auto one = std::make_unique<Scene>();
        one->urban.bays.push_back(car);
        one->stalls.empty.push_back(1);
        r.begin();
        r.draw(g, width, height);
        int w = r.primary.w, h = r.primary.h, n = w * h;
        View v(g, width, height);
        std::vector<unsigned char> before(n * 4), after(n * 4);
        std::vector<float> first(n), second(n);
        auto read = [&](auto& colour, auto& depth) {
            r.primary.bind();
            glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, colour.data());
            glReadPixels(0, 0, w, h, GL_DEPTH_COMPONENT, GL_FLOAT, depth.data());
        };
        read(before, first);
        auto calls = r.stats.calls;
        r.tyreShadows(*one, v);
        require(calls == r.stats.calls, "shadow left behind in vacated bay");
        one->stalls.empty[0] = 0;
        r.tyreShadows(*one, v);
        require(calls + 1 == r.stats.calls, "contact batch");
        read(after, second);
        require(first == second, "corrupted range scan");
        int changed = 0;
        V right = unit(car.up.Cross(-forward(car.yaw))), f = car.up.Cross(right), size = car.skin.size();
        for (int k = 0; k < n; ++k) {
            require(after[4 * k + 3] == before[4 * k + 3], "changed rain mask");
            if (after[4 * k] == before[4 * k] && after[4 * k + 1] == before[4 * k + 1] &&
                after[4 * k + 2] == before[4 * k + 2])
                continue;
            require(after[4 * k] <= before[4 * k] && after[4 * k + 1] <= before[4 * k + 1] &&
                        after[4 * k + 2] <= before[4 * k + 2],
                    "contact lightened");
            ++changed;
            V ray =
                v.z + v.x * ((2. * (k % w + .5) / w - 1.) * v.sx) + v.y * ((2. * (k / w + .5) / h - 1.) * v.sy);
            V p = (v.pos - car.pos) + ray * (.08 / (1. - first[k] * (1. - .08 / 32768.)));
            require(std::abs(p.Dot(car.up)) < .45 && std::abs(p.Dot(right)) < size.x * .5 + .58 &&
                        std::abs(p.Dot(f)) < size.z * .5 + .58,
                    "shadow outside footprint");
        }
        require(changed > 30, "missing contact patch");
        total += changed;
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, width, height);
        r.finish();
        checkGL("tyre shadows");
    }
    log << "Wheel contact " << total << " darkened pixels, depth and weather masks identical\n";
    g = std::move(*prior);
    paint();
}
