{
    auto previous = std::make_unique<Game>(g);
    int cameraMarks = 0, exteriorMarks = 0, nearCar = 0, overpaint = 0;
    for (int i = 1983; i <= 1993; ++i) {
        g = scene(i);
        auto plan = projectedTrip(g, i);
        require(plan.active(), "empty road glass test");
        const auto cue = plan.cue(g.car.pos, forward(g.car.yaw));
        View v(g, width, height);
        r.begin();
        r.draw(g, width, height);
        const int w = r.primary.w, h = r.primary.h;
        std::vector<unsigned char> plain(4 * width * height), marked(plain.size());
        std::vector<float> depth(w * h);
        glBindTexture(GL_TEXTURE_2D, r.primary.depth);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, GL_FLOAT, depth.data());
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, plain.data());
        hud.projectRoad(g, v, plan, cue);
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, marked.data());
        r.finish();
        int count = 0, car = 0, bad = 0;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                int idx = 4 * (x + width * y);
                int change = 0;
                for (int k = 0; k < 3; ++k)
                    change = std::max(change, std::abs(int(plain[idx + k]) - int(marked[idx + k])));
                count += change > 25;
                if (i != 1987 && i != 1988)
                    continue;
                double d = depth[int((y + .5) * h / height) * w + int((x + .5) * w / width)];
                double metres = .08 / ((1. - d) + d * .08 / 32768.);
                if (metres > 26.)
                    continue;
                V rel = v.pos - g.car.pos +
                        (v.z + v.x * (v.sx * (2. * (x + .5) / width - 1.)) +
                         v.y * (v.sy * (2. * (y + .5) / height - 1.))) *
                            metres;
                double offset = rel.Dot(forward(g.car.yaw));
                if (offset > 7.75 && offset < 13.01 && std::abs(rel.Dot(right(g.car.yaw))) < 1.04 &&
                    rel.y > .41) {
                    ++car;
                    bad += change > 3;
                }
            }
        nearCar += car;
        overpaint += bad;
        (v.exterior ? exteriorMarks : cameraMarks) += count;
        log << "Street guidance " << i << " marks " << count << " car " << car << " overdraw " << bad << "\n";
    }
    require(cameraMarks > 420 && exteriorMarks > 1100 && nearCar > 300 && !overpaint,
            "street projections or foreground car occlusion");
    g = std::move(*previous);
    paint();
    checkGL("road projection");
}
