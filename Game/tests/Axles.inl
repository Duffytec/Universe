{
    auto original = std::make_unique<Game>(g);
    auto& world = r.scenes[0];
    double worst = 0.;
    auto v = [](F p) { return V{p.x, p.y, p.z}; };
    for (int kind = 0; kind < 2; ++kind) {
        auto k = kind ? FlatTruck : LowFloorBus;
        auto& groups = r.axleRanges[kind];
        require(groups.front() > 0 && groups.back() == r.meshCount[k], "axle partition");
        for (int i = 1; i < 5; ++i)
            require(groups[i] > groups[i - 1] + 96, "empty tyre submesh");
        g = scene(1814 + 2 * kind);
        paint();
        auto fixed = world.axles;
        require(fixed.body.shape == k && fixed.body.at < world.moving[k].size(), "axle slot");
        auto& info = stock(k);
        auto hub = [&](Instance a, int i) {
            auto p = fixed.hub(k, i) - info.centre;
            return v(a.center) + v(a.x) * (p.x / info.span.x) + v(a.y) * (p.y / info.span.y) +
                   v(a.z) * (p.z / info.span.z);
        };
        g = scene(1815 + 2 * kind);
        paint();
        for (int i = 0; i < 4; ++i) {
            auto& first = fixed.wheels[i];
            auto& spin = world.axles.wheels[i];
            double turn = unit(v(first.x)).Dot(unit(v(spin.x)));
            require(i < 2 ? turn < .96 : turn > .99999, "front-only steering");
            require(unit(v(first.y)).Dot(unit(v(spin.y))) < .77, "wheel roll");
            worst = std::max(worst, length(hub(first, i) - hub(spin, i)));
        }
        require(worst < .00075, "displaced hub");
        g.panels[g.coach].strike(18., -.25, 1., -.36, 1.);
        paint();
        require(r.press.bytes > 0 && world.axles.body.shape == k, "dents with live wheels");
        g.thirdPerson = false;
        paint();
        require(world.axles.body.shape < 0, "cabin drew exterior tyres");
    }
    g = std::move(*original);
    paint();
    require(world.axles.body.shape < 0, "stale wheel transforms");
    checkGL("split wheel draws");
    log << "Coach duals and pickup, eight hubs, worst drift " << worst << " m\n";
}
