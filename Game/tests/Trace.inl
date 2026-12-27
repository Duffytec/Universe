// One uncut game take. 60 Hz BGRA frames go to a pipe and the game's own
// 24 kHz dry mix goes to flight.pcm. No codec, extra assets or network at runtime.
void traceFlight(GLFWwindow* w, Render& r, Hud& hud, const Catalog& cat, int width, int height,
                 std::ostream& log, bool clean, int quality) {
#ifdef _WIN32
    HANDLE stream = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!stream || GetFileType(stream) != FILE_TYPE_PIPE)
        throw std::runtime_error("Expected a BGRA pipe");
#endif
    std::ofstream sound("flight.pcm", std::ios::binary);
    Controller app(w, fs::path{}, cat);
    app.ui.title = true;
    app.key(GLFW_KEY_F10);
    app.ui.hidden = clean;
    app.ui.quality = quality;
    app.ui.automatic = false;
    Adaptive{}.update(r.stats, app.ui);
    std::vector<uint8_t> pixels(size_t(width) * height * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    int frame = 0, prior = -1, passage = 0;
    Mixer mix;
    while (frame < 7200 && app.ui.guided) {
        auto& g = app.game;
        if (int(g.phase) != prior) {
            prior = int(g.phase);
            log << "frame " << frame << "  t " << frame / 60. << "  phase " << prior << "  system " << g.system
                << "\n";
        }
        passage += g.transit() ? 1 : 0;
        r.begin();
        r.draw(g, width, height);
        hud.render(g, cat, app.ui, r.stats, width, height);
        r.finish();
        glReadPixels(0, 0, width, height, GL_BGRA, GL_UNSIGNED_BYTE, pixels.data());
        if (frame % 120 == 0)
            checkGL("flight readback");
#ifdef _WIN32
        DWORD n = 0;
        if (!WriteFile(stream, pixels.data(), DWORD(pixels.size()), &n, nullptr) || n != pixels.size())
            throw std::runtime_error("BGRA pipe closed");
#else
        if (!std::cout.write(reinterpret_cast<char*>(pixels.data()), pixels.size()))
            throw std::runtime_error("BGRA pipe closed");
#endif
        for (int j = 0; j < 2; ++j) {
            int16_t pcm[200];
            mix.fill(pcm, 200, g, false);
            sound.write(reinterpret_cast<const char*>(pcm), sizeof(pcm));
            if (app.ui.guided)
                app.advance({});
        }
        if (!sound)
            throw std::runtime_error("PCM write");
        ++frame;
        glfwPollEvents();
    }
    log << "Frames " << frame << " passage " << passage << " end system " << app.game.system << "\n";
    if (app.ui.guided || app.game.phase != Phase::Ground || app.game.system != 1 || passage < 300 ||
        passage > 1800)
        throw std::runtime_error("Incomplete trial");
}
