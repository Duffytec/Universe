// Diagnostic only. Alternate ordinary and guarded submissions of the
// very same pose and compare every raw return before exporting or drawing.
void checkBeams(Render& r, int w, int h, int quality, std::ostream& log) {
    if (!r.sensor.sparse)
        throw std::runtime_error("Cannot compare survey paths without 2-pixel points");
    r.stats.quality = quality;
    r.stats.scale = 1.;
    r.land.synchronous = true;
    using Word = std::array<uint16_t, 4>;
    auto sample = [&](Game& g, bool guarded, std::vector<Word>& data) {
        r.sensor.sparse = guarded;
        r.begin();
        r.draw(g, w, h);
        auto& s = r.sensor;
        int nx = s.frame.beams, ny = s.frame.rings;
        data.resize(size_t(nx) * ny);
        glBindFramebuffer(GL_FRAMEBUFFER, s.fb);
        int index = g.kit.panorama ? s.frame.captured - 1 : s.trail.head;
        glReadPixels(0, ny * index, nx, ny, GL_RGBA_INTEGER, GL_UNSIGNED_SHORT, data.data());
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        r.finish();
        checkGL("beam data");
    };
    int poses = 0, different = 0, colours = 0, self = 0, valid = 0;
    int beams = 0, positions = 0, sectors = 0;
    std::vector<Word> ref, alt, check;
    for (int id : {1831, 1832, 1833, 1834, 1835, 1836, 1837, 1867, 1868, 1566,
                   1645, 1842, 2156, 2159, 2160, 2161, 2162, 2163, 1699, 1643}) {
        auto game = std::make_unique<Game>(scene(id));
        auto& g = *game;
        if (!g.fieldView())
            continue;
        bool stationary = id == 1699 || id == 1643;
        if (id < 2156)
            g.kit.trail(9000 + id, id % 4);
        g.kit.zoom = (id % 3 == 2 ? .861 : id % 3 == 1 ? 1. : 1.247);
        int drift = 0, tint = 0;
        Control keys;
        keys.move = 1.;
        keys.direct = true;
        // Exercise all vertical texture offsets including the wrap back
        // to row zero. Allow the driver to reach road speed first.
        const bool run = id == 1833 || id == 1834;
        if (run)
            for (int i = 0; i < 360; ++i)
                g.step(keys);
        for (int frame = 0; frame < (run ? 36 : 12); ++frame) {
            keys.strafe = run ? .074 * sin(frame * .6) : frame > 5 ? .38 : .0;
            if (stationary && frame % 4 == 0)
                g.kit.survey(17401 + id + frame);
            if (!stationary)
                for (int i = 0; i < (run ? 30 : 8); ++i)
                    g.step(keys);
            if (!g.sensing())
                break;
            auto posed = r.sensor.frame;
            auto history = r.sensor.trail;
            auto replay = [&](bool guarded, std::vector<Word>& data) {
                r.sensor.frame = posed;
                r.sensor.trail = history;
                sample(g, guarded, data);
            };
            if (!frame)
                replay(false, check);
            replay(false, ref);
            replay(true, alt);
            if (alt != ref)
                replay(false, check);
            for (size_t i = 0; i < ref.size(); ++i) {
                ++beams;
                valid += bool(ref[i][2]);
                if (ref[i] == alt[i])
                    continue;
                if (ref[i] != check[i]) {
                    ++self;
                    continue;
                }
                if (ref[i][0] != alt[i][0] || ref[i][1] != alt[i][1] || ref[i][2] != alt[i][2]) {
                    if (drift < 2)
                        log << " #" << frame << " beam " << i << " expected " << ref[i][0] << "," << ref[i][1]
                            << "," << ref[i][2] << " got " << alt[i][0] << "," << alt[i][1] << "," << alt[i][2]
                            << "\n";
                    ++drift;
                } else
                    ++tint;
            }
            if (!stationary) {
                auto& used = g.kit.rotary ? sectors : positions;
                used |= 1 << r.sensor.trail.head;
            }
            ++poses;
        }
        different += drift;
        colours += tint;
        log << id << " mount " << g.kit.mount << " depth changes " << drift << " colour " << tint << "\n";
    }
    log << "Guarded scans " << poses << " poses " << beams << " rays " << valid << " hits, depth changes "
        << different << ", colour " << colours << ", scene changed on full redraw " << self << "\n";
    log << "Visited row groups " << positions << " forward, " << sectors << " rotating\n";
    int all = (1 << ScanTrail::capacity(quality)) - 1;
    if (poses < 280 || different || colours || valid < beams / 4 || self > beams / 100 || positions != all ||
        sectors != all)
        throw std::runtime_error("Guarded scan mismatch");
}
