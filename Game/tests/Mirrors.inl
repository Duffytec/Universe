{
    // Check the final in-world image, including the shell, mirror mounts,
    // handedness and depth test. The diagnostic red estate crosses behind
    // every chassis. Moving only that car must refresh the view at the
    // next capture slot; repeating a paused frame must not.
    auto previous = std::make_unique<Game>(g);
    int seen = 0, dim = 0, weak = 999;
    for (int k = 0; k < MotorSkin::Bike; ++k) {
        for (int sign : {-1, 1}) {
            g = scene(1933 + k + (sign == 1 ? MotorSkin::Bike : 0));
            g.panSurface = .46;
            g.tiltSurface = .13;
            g.proper += sign * .099;
            paint();
            auto& rear = r.rear;
            require(rear.count && rear.panes[0].direction == 0.f, "no interior mirror");
            require(rear.feed.w * rear.feed.h * 8 <= 504 * 1024, "rear image storage");
            auto& p = rear.panes[0];
            auto camera = View(g, width, height);
            int w = r.primary.w, h = r.primary.h, red[2]{};
            std::vector<unsigned char> pixels(4 * w * h);
            r.primary.bind();
            glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            for (int y = -6; y <= 6; ++y)
                for (int j = -21; j <= 21; ++j) {
                    if (abs(j) < 5)
                        continue;
                    double x, v;
                    if (!camera.project(p.centre + p.dx * (j / 24.) + p.dy * (y / 7.), x, v))
                        continue;
                    auto* rgb = pixels.data() + 4 * (int((x + 1.) * .5 * w) + int((v + 1.) * .5 * h) * w);
                    if (rgb[0] > rgb[1] + 19 && rgb[0] > rgb[2] + 12)
                        ++red[j > 0];
                }
            weak = std::min(weak, red[sign > 0] - red[sign < 0]);
            if (red[sign > 0] < red[sign < 0] + 7) {
                ++dim;
                log << "Mirror body " << k << " side " << sign << " red returns " << red[0] << "/" << red[1]
                    << '\n';
            }
            ++seen;
        }
        auto id = r.rear.updates;
        paint();
        require(id == r.rear.updates, "stationary camera redraw");
        g.tiltSurface = -1.26;
        paint();
        require(id == r.rear.updates && !r.rear.count, "camera still active looking down");
        g.tiltSurface = 0.;
        g.thirdPerson = true;
        paint();
        require(id == r.rear.updates && !r.rear.count, "exterior camera still draws mirrors");
    }
    log << "Rear view " << seen << " crossings, " << dim << " weak, min red margin " << weak
        << ", idle and exterior culled\n";
    require(!dim, "mirror target not visible on expected side");
    g = std::move(*previous);
    paint();
    checkGL("rear cameras");
}
