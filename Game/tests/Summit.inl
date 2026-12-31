{
    auto prior = std::make_unique<Game>(g);
    g = scene(2223);
    paint();
    const View view(g, width, height);
    int w = r.primary.w, h = r.primary.h;
    int row = int(std::round(.5 * h * (1. - view.z.y / (view.y.y * view.sy))));
    require(row > 2 && row < h - 2 && r.shadowExtent.x > 1000., "alpine shadow frustum");
    std::vector<unsigned char> band(w * 4 * 4);
    std::vector<float> depths(w * 4);
    auto read = [&] {
        r.primary.bind();
        glReadPixels(0, row - 2, w, 4, GL_RGBA, GL_UNSIGNED_BYTE, band.data());
        glReadPixels(0, row - 2, w, 4, GL_DEPTH_COMPONENT, GL_FLOAT, depths.data());
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, width, height);
    };
    read();
    // Air above level and air in front of the furthest mountains must
    // agree. Reject foreground and fractional silhouette samples.
    int valid = 0;
    double contrast = 0.;
    for (int i = 0; i < w / 4; i++) {
        bool sky = true;
        for (int j = 0; j < 4; j++)
            sky = sky && depths[i + w * j] > .9999999f;
        if (!sky)
            continue;
        ++valid;
        int delta = 0;
        for (int j = 1; j < 4; j++)
            for (int c = 0; c < 3; c++)
                delta = std::max(delta, std::abs(band[(i + w * j) * 4 + c] - band[(i + w * (j - 1)) * 4 + c]));
        contrast += delta;
    }
    double jump = contrast / std::max(1, valid);
    log << "Alpine horizon " << valid << " samples, mean strongest channel step " << jump << " over "
        << r.shadowExtent.x * 2. << " m shadow span\n";
    require(valid >= w / 32 && jump < 4.5, "band at mountain horizon");
    g = scene(925);
    paint();
    require(r.shadowExtent.x < 208., "high altitude shadow still active on foot");
    g = std::move(*prior);
    paint();
    checkGL("snowline and horizon");
}
