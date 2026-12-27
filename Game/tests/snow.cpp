#include "World.h"
#include <iostream>
#include <cstdlib>
using namespace tide;
#define TEST(c)                                                                                                \
    do {                                                                                                       \
        if (!(c)) {                                                                                            \
            std::cerr << __LINE__ << " failed " << #c << "\n";                                                 \
            std::exit(1);                                                                                      \
        }                                                                                                      \
    } while (0)
int main() {
    SnowField f;
    f.follow({0, 0, 0}, 3);
    f.stamp({}, 0., SnowField::Sole);
    TEST(f.cut({}) > .04 && f.cut({.118, 0., 0.}) < 0. && f.cut({0., 0., .3}) == 0.);
    TEST(f.resident() == 4);
    f.follow({0., 0., 35.}, 3);
    TEST(!f.resident());
    f.follow({}, 3);
    TEST(!f.cut({}));
    for (int i = 0; i < 12000; ++i) {
        V p{-13787038.2 + i * .197, 0., -1e6 - i * .087};
        f.follow(p, 0);
        f.stamp(p, .5, SnowField::Tread);
        TEST(f.cut(p) > .05);
        if (!(i % 500))
            TEST(f.resident() < 58);
    }
    Game g;
    g.stage = 5;
    Pilot port = g.car;
    g.command(Command::Peaks);
    Control c;
    c.move = 1.;
    for (int i = 0; i < 200; i++)
        g.step(c);
    std::cout << "Footprints " << g.snowField.marks << " pages " << g.snowField.resident() << "\n";
    TEST(g.snowField.marks >= 8 && g.snowField.marks <= 12);
    g.command(Command::TideWait);
    TEST(g.ski.on && g.thirdPerson);
    auto z = g.body.pos.z;
    double top = 0.;
    for (int i = 0; i < 2400; i++) {
        g.step({});
        top = std::max(top, length(g.ski.v));
        if (i % 360 == 0)
            std::cout << i / 120. << "s z=" << g.body.pos.z << " height " << g.body.pos.y << " speed "
                      << length(g.ski.v) << " air " << g.ski.air << "\n";
        TEST(g.body.pos.y >= g.floorAt(g.body.pos) - .0001 && g.ski.on);
    }
    std::cout << "No pushing: " << g.ski.run << " m, drop " << g.ski.drop << " m peak " << top << " m/s\n";
    TEST(g.body.pos.z - z > 210. && top > 17. && top < 27. && g.ski.drop > 50.);
    c = {};
    c.jump = true;
    g.step(c);
    c.jump = false;
    for (int i = 0; i < 42; i++)
        g.step(c);
    TEST(g.body.pos.y - g.floorAt(g.body.pos) > .43 && g.ski.air > .22);
    uint64_t marks = g.snowField.marks;
    for (int i = 0; i < 22; i++)
        g.step(c);
    TEST(g.snowField.marks == marks);
    for (int i = 0; i < 108; i++)
        g.step(c);
    double oldX = g.body.pos.x;
    c.strafe = .67;
    for (int i = 0; i < 48; i++)
        g.step(c);
    std::cout << "Edge " << g.ski.edge << " x " << g.body.pos.x << " yaw " << g.body.yaw << " skid "
              << g.ski.v.x << " air " << g.ski.air << std::endl;
    TEST(g.ski.edge > .5 && g.body.pos.x - oldX < -.1 && g.ski.v.x < -1.0);
    auto tmp = std::filesystem::path("ski.tmp");
    Game back;
    TEST(g.save(tmp) && back.load(tmp) && back.ski.v.x == g.ski.v.x && back.ski.on);
    std::filesystem::remove(tmp);
    c = {};
    c.move = -1;
    for (int i = 0; i < 650; i++)
        g.step(c);
    TEST(length(g.ski.v) < .3);
    g.command(Command::Alternate);
    TEST(!g.ski.on);
    g.command(Command::Car);
    TEST(g.mode == Mode::Car);
    c.move = 1.;
    for (int i = 0; i < 272; i++)
        g.step(c);
    std::cout << "Snow EV " << g.velocity << " m/s " << g.snowField.marks << " contact stamps "
              << g.snowField.resident() << " tiles\n";
    TEST(g.velocity > 3. && g.snowField.resident() > 6);
    TEST(g.snowField.cut(g.car.pos - forward(g.car.yaw) * 2.15 + right(g.car.yaw) * .816) > .01);
    TEST(g.snowField.cut(g.car.pos - forward(g.car.yaw) * 2.15) < .012);
    g.command(Command::Car);
    g.command(Command::Peaks);
    TEST(!g.alpine && flat(port.pos, g.car.pos) < .001 && g.snowField.pages.empty());
}
