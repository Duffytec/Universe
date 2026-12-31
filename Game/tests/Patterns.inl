{
    // The ordinary shipyard OBJ must keep its own upload after the
    // repeated-design slot is removed. Reuse its actual vertex format.
    auto pattern = g.work.library.front();
    auto mesh = std::make_shared<Geometry>(*pattern.mesh);
    for (auto& v : mesh->vertices)
        for (auto& p : v.p)
            p /= 4;
    for (int j = 0; j < 8; ++j)
        mesh->pattern.push_back({int16_t(j & 1 ? 17000 : -17000), int16_t(j & 2 ? 16800 : -16800),
                                 int16_t(j & 4 ? 16400 : -16400), int16_t(j * 2)});
    pattern.name = "Contact array";
    pattern.mesh = mesh;
    require(pattern.valid() && g.work.addDesign(pattern) == Custom + 1, "import array");
    int k = FirstDesign + 1;
    unsigned installed = r.designUploads, offsets = r.patternUploads;
    require(r.design(k, g, 2) == 8 && r.design(k, g, 1) == 8 && r.designUploads == installed + 1 &&
                r.patternUploads == offsets + 1 && r.reflected[1],
            "static offsets reused");
    require(r.reduced[k][0].count == int(mesh->detail[0].size()) &&
                r.reduced[k][1].count == int(mesh->detail[1].size()),
            "two detail index ranges");
    Program probe;
    probe.submit(base / "shaders", "world.vert", "depth.frag", false, true);
    probe.link();
    probe.use();
    probe.set("pass", 4);
    probe.set("world", 1);
    probe.set("fov", 1.f, 1.f);
    probe.set("shadowExtent", V(4., 4., 4.));
    probe.frame("camera", V(1., 0., 0.), V(0., 1., 0.), V(0., 0., -1.));
    glBindVertexArray(r.vao[k]);
    glBindBuffer(GL_ARRAY_BUFFER, r.instances[k]);
    Instance pair[2] = {};
    for (int j = 0; j < 2; ++j) {
        pair[j].center = {float(1 + 6 * j), 0.f, -4.f};
        pair[j].x = {1.f, 0.f, 0.f};
        pair[j].y = {0.f, 2.f, 0.f};
        pair[j].z = {0.f, 0.f, 3.f};
        pair[j].mat = -1.f;
    }
    glBufferData(GL_ARRAY_BUFFER, sizeof(pair), pair, GL_STREAM_DRAW);
    GLuint feedback = 0;
    glGenBuffers(1, &feedback);
    glBindBuffer(GL_TRANSFORM_FEEDBACK_BUFFER, feedback);
    int n = int(mesh->vertices.size());
    std::vector<float> actual(2 * 8 * n * 6);
    glBufferData(GL_TRANSFORM_FEEDBACK_BUFFER, actual.size() * sizeof(float), nullptr, GL_STREAM_READ);
    glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, feedback);
    glEnable(GL_RASTERIZER_DISCARD);
    glBeginTransformFeedback(GL_POINTS);
    glDrawArraysInstanced(GL_POINTS, 0, n, 16);
    glEndTransformFeedback();
    glGetBufferSubData(GL_TRANSFORM_FEEDBACK_BUFFER, 0, actual.size() * sizeof(float), actual.data());
    glDisable(GL_RASTERIZER_DISCARD);
    glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, 0);
    glDeleteBuffers(1, &feedback);
    glBindVertexArray(r.blank);
    glVertexAttrib3f(10, 0, 0, 0);
    double error = 0., skew = 0.;
    for (int j = 0; j < 16; ++j)
        for (int i = 0; i < n; ++i) {
            auto& v = mesh->vertices[i];
            auto& q = mesh->pattern[j % 8];
            float* data = &actual[(j * n + i) * 6];
            V point = V(1. + 6 * (j / 8), 0., -4.), normal;
            for (int a = 0; a < 3; a++) {
                double s = (j & (1 << a)) ? -1. : 1.;
                point[a] += (a + 1) * (v.p[a] * s + q[a]) / 65534.;
                normal[a] = v.n[a] * s / (1. + a);
            }
            auto d = length(point - V(data[0], data[1], data[2]));
            auto e = length(unit(normal) - V(data[3], data[4], data[5]));
            require(std::isfinite(d + e), "CAD sample finite");
            error = std::max(d, error);
            skew = std::max(e, skew);
        }
    log << "Printed pattern " << 16 * n << " vertices, maximum placement error " << error << " m, normal error "
        << skew << ", idle uploads 0\n";
    require(error < .000002 && skew < .000002, "GPU printed transforms");
    g.work.library.pop_back();
    paint();
    require(r.designUploads == installed + 1, "no reupload of original");
}
