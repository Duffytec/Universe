#include "World.h"
#include "Blueprint.h"
#include <chrono>
#include <iostream>
#include <sstream>
using namespace tide;
namespace fs = std::filesystem;
#define TEST(x)                                                                                                \
    do {                                                                                                       \
        if (!(x)) {                                                                                            \
            std::cerr << __LINE__ << " failed " << #x << "\n";                                                 \
            return 1;                                                                                          \
        }                                                                                                      \
    } while (0)
int main(int argc, char** argv) {
    TEST(argc > 1);
    fs::path assets(argv[1]);
    loadRelief(assets);
    loadLunarStates(assets);
    Game g;
    g.work.store = components(7500., 3500.);
    g.stage = 5;
    g.body = {pads[0] + V(.3, 0., 6.), 0., -.24};
    Matter initial = g.work.store;
    Importer in;
    auto design = in.read(assets / "designs" / "Saddle.obj", assets.parent_path());
    TEST(design.error.empty() && g.work.addDesign(design.design) == Custom);
    Order adapter;
    adapter.product = Custom;
    adapter.feed = Feed::Aluminium;
    adapter.scale = 2.;
    adapter.face = 1;
    adapter.yaw = pi * .5;
    TEST(g.print(adapter));
    TEST(std::abs(g.work.find(1)->size.y - .192) < 1.e-5);
    Order panel;
    panel.product = Collector;
    panel.parent = 1;
    panel.socket = Roof;
    TEST(g.print(panel));
    auto cost = g.work.store.mass();
    TEST(!g.print(panel) && g.work.store.mass() == cost);
    auto cycle = adapter;
    cycle.socket = Tail;
    cycle.parent = 2;
    TEST(!g.relocate(1, cycle) && g.work.pieces.size() == 2 && g.work.store.mass() == cost);
    Order plate;
    plate.product = Plate;
    plate.feed = Feed::Carbon;
    plate.socket = Hull;
    plate.scale = 1.5;
    TEST(g.print(plate));
    double total = g.work.payload() + g.work.find(1)->mass();
    auto moved = adapter;
    moved.parent = 3;
    moved.socket = Roof;
    moved.yaw = pi * .5;
    moved.along = .21;
    moved.across = -.18;
    TEST(g.relocate(1, moved));
    TEST(g.work.find(2)->depth == 2 && g.work.find(2)->onboard());
    TEST(std::abs(g.work.find(3)->mass() - total) < 1.e-7 && std::abs(g.flight.cargo - total) < 1.e-7);
    TEST(g.work.contains(3, 2) && g.work.contains(3, 1) && !g.work.contains(1, 3));
    auto bad = moved;
    bad.along = 1.2;
    TEST(!g.relocate(1, bad) && g.work.find(1)->order.along == .21);
    auto second = plate;
    second.along = -1.25;
    second.scale = .8;
    TEST(g.print(second) && g.work.payload() > total);
    auto cap = g.work.store.mass();
    TEST(!g.print(second) && g.work.store.mass() == cap);
    auto file =
        fs::temp_directory_path() /
        ("tide-rig-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".sav");
    Game loaded;
    TEST(g.save(file) && loaded.load(file));
    fs::remove(file);
    TEST(loaded.work.find(1)->order.face == 1);
    TEST(loaded.work.find(1)->order.parent == 3);
    TEST(loaded.work.find(1)->order.along == .21 && loaded.work.find(1)->order.across == -.18);
    TEST(length(loaded.work.find(2)->p - g.work.find(2)->p) < 1.e-8);
    TEST(std::abs(g.flight.cargo - loaded.flight.cargo) < 1.e-8);
    std::cout << "Nested aluminium saddle, collector and two deck plates, total ship load "
              << loaded.flight.cargo << " kg. Parent built last, positions and mass preserved.\n";
    loaded.board();
    for (int i = 0; i < 750; i++)
        loaded.step({});
    TEST(loaded.orbit());
    loaded.system = 2;
    loaded.dock();
    for (auto& p : loaded.work.pieces)
        TEST(p.site == 2 && length(p.p - loaded.pad()) < 6.);
    TEST(!loaded.dismantle(3));
    TEST(loaded.dismantle(4) && loaded.dismantle(2) && loaded.dismantle(1) && loaded.dismantle(3));
    for (int i = 0; i < Elements; ++i)
        TEST(std::abs(loaded.work.store.kg[i] - initial.kg[i]) < 1.e-7);
    TEST(loaded.flight.cargo == 0.);
    auto invalid = g.work;
    invalid.find(3)->order.socket = Roof;
    invalid.find(3)->order.parent = 2;
    std::stringstream image;
    invalid.save(image);
    Workshop reject;
    TEST(!reject.load(image));
    Game sea;
    sea.stage = 5;
    sea.system = 1;
    sea.dock();
    sea.work.store = initial;
    sea.proper = 4.;
    sea.earth = sea.proper * sea.ratio();
    sea.body = {{0, 0, 102.}, pi};
    sea.body.pos.y = sea.waterAt(sea.body.pos) - 1.;
    Order deck;
    deck.product = Plate;
    deck.feed = Feed::Carbon;
    deck.scale = 1.65;
    TEST(sea.print(deck));
    Order floatL;
    floatL.socket = Belly;
    floatL.parent = 1;
    floatL.along = -.435;
    Order floatR = floatL;
    floatR.along = .435;
    TEST(sea.print(floatL) && sea.print(floatR));
    TEST(sea.print(panel));
    sea.body.pos.x = 7.;
    int afloat = 0;
    double support = 0.;
    for (int i = 0; i < 1260; ++i) {
        sea.step({});
        if (i > 540) {
            auto& root = *sea.work.find(1);
            bool dry = sea.waterAt(root.p) < root.p.y - root.size.y * .5;
            if (dry && (sea.work.find(2)->wet > 0. || sea.work.find(3)->wet > 0.))
                ++afloat;
            support += root.volume * root.wet * 1.025;
            TEST(length(sea.work.find(2)->p - root.p) > .32 &&
                 std::abs(length(sea.work.find(2)->p - root.p) - length(sea.work.find(2)->offset)) < 1.e-5);
        }
    }
    auto& boat = *sea.work.find(1);
    double dz = sea.waterAt(boat.p) - boat.p.y;
    std::cout << "Twin-pontoon deck: mass " << boat.mass() << " kg, mean displacement " << support / 719.
              << " kg, signed depth " << dz << " m. Dry-deck ticks with immersed pontoons " << afloat
              << "/719\n";
    TEST(dz < .31 && afloat > 465 && std::abs(support / 719. - boat.mass()) < boat.mass() * .105);
    auto& solar = *g.work.find(2);
    TEST(g.panelFlux(solar, g.localLight()) > .01);
    g.earth += 24100.;
    TEST(g.localLight().y < 0. && g.panelFlux(solar, g.localLight()) == 0.);
    std::cout << "Night cutoff OK\n";
}
