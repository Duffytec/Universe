{
    // Detect a stale texture or a steering rim clipping a number in the
    // real scene, before the separate HUD is composited. Sample a small
    // speed window in the primary target in test builds only.
    auto previousCockpit = std::make_unique<Game>(g);
    int tested = 0, checked = 0, errors = 0, covered = 0, checks = 0;
    const int masks[] = {63, 6, 91, 79, 102, 109, 125, 7, 127, 111};
    for (int kind = 0; kind < MotorSkin::Count; ++kind) {
        g = scene(1891 + kind);
        g.motion.lateral = 0.;
        for (auto point : std::array<std::pair<int, double>, 11>{{{0, 0.},
                                                                  {73, .119},
                                                                  {-19, -.191},
                                                                  {138, .032},
                                                                  {65, -.062},
                                                                  {87, .094},
                                                                  {29, .165},
                                                                  {-13, -.117},
                                                                  {206, .057},
                                                                  {8, .28},
                                                                  {6, -.37}}}) {
            if (g.cycling()) {
                point.first = std::abs(point.first) % 48;
                point.second *= 1.45;
                g.motion.roll = -.47 * point.second;
            }
            int value = std::abs(point.first);
            g.velocity = point.first / 3.6;
            g.wheelAngle = point.second;
            if (value == 19 || value == 138)
                g.earth = scene(1566).earth;
            paint();
            View camera(g, width, height);
            auto plate = Dashboard::at(g);
            double x, y;
            require(camera.project(plate.centre, x, y), "speed window outside driving view");
            if (!plate.readable(camera, r.primary.h))
                continue;
            ++tested;
            const bool showBackup = Dashboard::backup(g) > .79;
            if (showBackup) {
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                glViewport(0, 0, width, height);
                glClearColor(0.f, 0.f, 0.f, 1.f);
                glClear(GL_COLOR_BUFFER_BIT);
                hud.render(g, cat, app.ui, r.stats, width, height);
                int left = int(width - 138 * hud.scale), bottom = int(58 * hud.scale);
                int span = int(94 * hud.scale), rows = int(43 * hud.scale);
                std::vector<unsigned char> area(4 * span * rows);
                glReadPixels(left, bottom, span, rows, GL_RGBA, GL_UNSIGNED_BYTE, area.data());
                int lit = 0;
                for (int i = 0; i < span * rows; ++i)
                    lit += area[4 * i] > 138 && area[4 * i + 1] > 138 && area[4 * i + 2] > 138;
                require(lit > 20 * hud.scale * hud.scale, "no visible speed during turn");
                ++checks;
            }
            double z = plate.round ? .00125 : g.roadSkin().sealed() ? .0055 : .001;
            const double scale = plate.round ? (value >= 100 ? .534 : .672) : 1.;
            int columns = value >= 100 ? 3 : value >= 10 ? 2 : 1;
            double mx = 0., my = 0.;
            int w = r.primary.w, h = r.primary.h;
            r.primary.bind();
            int x0 = std::max(0, int(.5 * w * (x + 1.)) - 91), y0 = std::max(0, int(.5 * h * (y + 1.)) - 69);
            int tw = std::min(w - x0, 182), th = std::min(h - y0, 138);
            std::vector<unsigned char> pixels(4 * tw * th);
            glReadPixels(x0, y0, tw, th, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            for (int i = 0; i < columns; i++) {
                int wanted = masks[value % 10];
                value /= 10;
                int seen = 0;
                const double dx[] = {0., .246, .246, 0., -.246, -.246, 0.};
                const double dy[] = {.5, .25, -.25, -.5, -.25, .25, 0.};
                for (int j = 0; j < 7; j++) {
                    double u = (dx[j] + (columns - 1) * .395 - i * .79) * scale / (plate.round ? 1. : 3.38);
                    double v = dy[j] * scale + (plate.round ? .051 : .078);
                    auto p = plate.centre + plate.side * (.5 * plate.width * u) +
                             plate.up * (.5 * plate.height * v) + plate.normal * z;
                    camera.project(p, mx, my);
                    int px = int(.5 * w * (mx + 1.)) - x0, py = int(.5 * h * (my + 1.)) - y0;
                    int bright = 0;
                    for (int b = std::max(0, py - 1); b <= std::min(th - 1, py + 1); ++b)
                        for (int a = std::max(0, px - 1); a <= std::min(tw - 1, px + 1); ++a) {
                            auto rgb = &pixels[4 * (b * tw + a)];
                            bright = std::max(bright, int(std::min({rgb[0], rgb[1], rgb[2]})));
                        }
                    if (bright > 109)
                        seen |= 1 << j;
                }
                if (seen != wanted && showBackup)
                    ++covered;
                else if (seen != wanted) {
                    log << "Dial " << kind << " speed " << point.first << " column " << i << " saw " << seen
                        << " wanted " << wanted << '\n';
                    ++errors;
                }
                ++checked;
            }
        }
        g.panSurface = 1.12;
        require(!Dashboard::at(g).readable(View(g, width, height), height), "side glance needs HUD");
        if (g.cycling() && height >= 700) {
            for (int i : {1962, 1963}) {
                g = scene(i);
                require(Dashboard::at(g).readable(View(g, width, height), height),
                        "speed on turning handlebars");
            }
        }
    }
    log << "Cabin speed " << tested << " panels, " << checked << " digits, " << covered << " behind rim, "
        << checks << " HUD checks, " << errors << " missing\n";
    require(errors == 0 && (height < 700 || tested >= 44), "unreadable driving speed");
    g = std::move(*previousCockpit);
    paint();
    checkGL("instruments");
}
