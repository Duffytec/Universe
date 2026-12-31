{
    // Aim the driver's blade through the actual eye ray. The depth should
    // first be on the road, then on the moving arm at the fitted pane.
    auto old = std::make_unique<Game>(g);
    require(r.meshCount[Apex] - r.apexScuttle == 2142 * 3, "parked wiper islands");
    int count = 0;
    double worst = 0.;
    for (int i = 0; i < MotorSkin::Bike; ++i) {
        g = scene(2091 + i);
        auto pane = Windscreen::fit(g);
        auto basis = Windscreen::at(g);
        double high = pane.drop * pane.slant() / pane.rise + pane.recess();
        double angle = std::atan2(-pane.centre - pane.pivot(0), high);
        double u = (pane.park() - angle) / (pane.park() - pane.end());
        double outward = .5 * (u < .5 ? sqrt(.5 * u) : 1. - sqrt(.5 - .5 * u));
        double distance = pane.base - pane.drop * pane.run / pane.rise;
        V point = g.driverEye() + basis.front * distance;
        auto& blades = g.rain.blades;
        double clear = 0., hit = 0., error = 0.;
        for (int step = 0; step < 2; ++step) {
            blades.elapsed = step == 0 ? blades.span : blades.span * (i % 2 ? 1. - outward : outward);
            paint();
            require(r.wetFrame && r.rear.count, "rain and mirror active");
            auto cam = View(g, width, height);
            double x, y;
            require(cam.project(point, x, y), "blade outside camera");
            float depth[5 * 5];
            r.primary.bind();
            glReadPixels(int(.5 * (x + 1.) * r.primary.w) - 2, int(.5 * (y + 1.) * r.primary.h) - 2, 5, 5,
                         GL_DEPTH_COMPONENT, GL_FLOAT, depth);
            double closest = 32768.;
            for (float zn : depth)
                closest = std::min(closest, .08 / (1. - zn * (1. - .08 / 32768.)));
            if (!step)
                clear = closest;
            else {
                hit = closest;
                error = std::abs(closest - (point - cam.pos).Dot(cam.z));
            }
        }
        if (error > .061 || clear - hit < .1)
            log << "Windscreen " << i << " depth " << clear << " -> " << hit << " error " << error << "\n";
        else
            ++count;
        worst = std::max(worst, error);
    }
    log << "Wipers " << count << " clear / covered, worst depth error " << worst << " m\n";
    require(count == MotorSkin::Bike, "wiper did not cross the sight line");
    g = std::move(*old);
    paint();
}
