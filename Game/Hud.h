#pragma once
#include "Render.h"
#include <string_view>
namespace tide {
struct Display {
    bool trial = false, muted = false, hidden = false, paused = false, map = false, perf = false,
         automatic = true, reset = false;
    double angle = .28, incline = .38, zoom = 1, pointerX = .5, pointerY = .5;
    int quality = 2;
};
struct Hud {
    struct Color {
        float r, g, b, a;
    };
    struct Point {
        float x, y, u, v;
        Color col;
    };
    struct Glyph {
        float u, v, advance;
    };
    std::unordered_map<uint32_t, Glyph> glyph;
    std::vector<Point> points;
    Program program;
    GLuint vao = 0, buffer = 0, atlas = 0;
    double width = 0, height = 0, scale = 1;
    float du = 0, dv = 0;
    void init(const fs::path& assets);
    void render(const Game& g, const Catalog& stars, const Display& ui, const Stats& stats, int w, int h);
    void drawMap(const Game& g, const Catalog& stars, const Display& ui);
    void drawPlay(const Game& g, const View& v, const Display& ui, const Stats& stats);
    void drawFabricator(const Game& g);
    void drawPause(const Display& ui);
    void line(double x, double y, double x2, double y2, double size, Color c);
    void tile(double x, double y, double w, double h, Color c, float u = -1, float v = 0, float su = 0,
              float sv = 0);
    void circle(double x, double y, double r, Color c, double stroke = 1, int sides = 40);
    void diamond(double x, double y, double r, Color c);
    double measure(std::string_view s, double size);
    void text(std::string_view s, double x, double y, double size, Color c, double align = 0);
    void key(const char* s, double x, double y);
    void panel(double x, double y, double w, double h);
    ~Hud();
};
} // namespace tide
