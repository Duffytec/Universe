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
    // A close-up stamp uses 84 rigid instances of the original link.
    // This must use the same number of triangles as the original body.
    g = scene(1824);
    paint();
    const auto& belt = world.axles;
    require(belt.body.shape == EarthMover && belt.shoes.size() == 2 * Crawler::links &&
                r.shoeRanges[1] == 3 * 48 &&
                r.shoeRanges[0] + 2 * Crawler::links * r.shoeRanges[1] == r.meshCount[EarthMover],
            "track and body partition");
    V ahead = forward(g.car.yaw);
    V fixed[2]{v(belt.shoes[7].center), v(belt.shoes[7 + Crawler::links].center)};
    g.motion.tyres[0].spin = .026;
    g.motion.tyres[1].spin = -.026;
    paint();
    for (int k = 0; k < 2; ++k) {
        auto d = v(belt.shoes[7 + k * Crawler::links].center) - fixed[k];
        // The negative phase wraps into the preceding pitch.
        if (k)
            d = v(belt.shoes[6 + Crawler::links].center) - fixed[k];
        require(std::abs(d.Dot(ahead) - (k ? 1. : -1.) * .026 * Crawler::length / (2. * pi)) < .0005,
                "belt drift");
    }
    g.panels[g.coach].strike(17., .3, 1., .1, 1.);
    paint();
    require(r.press.bytes && belt.body.shape == EarthMover, "dented crawler");
    g = std::move(*original);
    paint();
    require(world.axles.body.shape < 0, "stale wheel transforms");
    checkGL("split wheel draws");
    log << "Coach duals and pickup, eight hubs, worst drift " << worst << " m\n";
}
