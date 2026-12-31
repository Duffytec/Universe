{
    auto before = std::make_unique<Game>(g);
    int checks = 0, active = 0, signal = 0;
    for (int i = 0; i < MotorSkin::Bike; ++i) {
        g = scene(2000 + i);
        V f = forward(g.car.yaw), s = right(g.car.yaw);
        auto& a = g.traffic.fleet.rest[0].car;
        for (int sign : {-1, 1}) {
            auto check = [&](double along, double wide, double rise, double relative, double angle, bool yes) {
                Passing watch(g);
                V pos = g.car.pos + f * along + s * (sign * wide) + V{0., rise, 0.};
                watch.test(pos, g.car.yaw + angle, a.skin.size(), f * (g.velocity + relative));
                require(watch.mask == (yes ? (sign < 0 ? 1 : 2) : 0), "blind area classification");
                ++checks;
            };
            check(-1.4, 3.3, 0., 0., 0., true);
            check(-15., 3.3, .11, 8.2, .02, true);
            check(-16., 3.3, 0., .81, .02, false);
            check(-15., 3.3, .11, -2., 0., false);
            check(-2., 3.3, 0., 0., pi, false);
            check(-1., 3.3, 5.7, 4., 0., false);
            check(-1., 6.56, .2, 0., 0., false);
            check(6., 3.3, 0., 0., 0., false);
            check(-1., 0., 0., 0., 0., false);
        }
        paint();
        auto& rear = r.rear;
        require(rear.count && rear.passing == 3, "both sides lit");
        auto& p = rear.panes[0];
        View v(g, width, height);
        int w = r.primary.w, h = r.primary.h;
        r.primary.bind();
        for (int sign : {-1, 1}) {
            double x, y;
            V point = p.centre + p.dx * (sign * (1. - .47 * length(p.dy) / length(p.dx))) + p.dy * .38;
            if (!v.project(point, x, y))
                continue;
            int col = int((x + 1.) * .5 * w), row = int((y + 1.) * .5 * h);
            unsigned char rgb[4 * 25];
            glReadPixels(col - 2, row - 2, 5, 5, GL_RGBA, GL_UNSIGNED_BYTE, rgb);
            int best = 0, yellow = 0;
            for (int k = 0; k < 25; ++k) {
                auto t = rgb + 4 * k;
                if (t[0] - t[2] > best) {
                    best = t[0] - t[2];
                    yellow = t[1];
                }
            }
            bool good = best > 66 && (sign == g.motion.signals.side() ? yellow < 104 : yellow >= 92);
            if (!good)
                log << "Side warning " << i << " left/right " << sign << " red " << best << " green " << yellow
                    << "\n";
            active += good;
            ++signal;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    log << "Blind area " << checks << " tracks, " << active << "/" << signal << " mirror LEDs\n";
    require(signal > 20 && active == signal, "side indicator visible");
    g = std::move(*before);
    paint();
    checkGL("overtaking");
}
