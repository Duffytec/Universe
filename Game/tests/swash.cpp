#include "World.h"
#include "ShoreRequest.h"
#include <thread>
#include "Practice.h"
#include <chrono>
#include <iostream>
#include <stdexcept>
using namespace tide;
namespace {
void check(bool ok, const char* msg) {
    if (!ok)
        throw std::runtime_error(msg);
}
void arrange(Game& g, V station, double yaw, int variant, bool neap) {
    shoreTrial(g, false);
    auto& w = g.work;
    w.pieces.clear();
    w.next = 1;
    if (neap)
        g.earth += g.ocean().period * .5 * g.ratio();
    // Leave the capsule out of the way. Prints use the ordinary assembly,
    // sockets, inventory and starting elevation, with no injected velocities.
    g.approach.parking = lookout;
    Order base;
    base.product = variant >= 3 ? JetPod : Float;
    base.yaw = yaw;
    V box = w.recipe(base).size;
    g.body = {station + V(0, 0, 2.18 + .5 * hypot(box.x, box.z)), 0., 0.};
    g.body.pos.y = g.floorAt(g.body.pos);
    auto mount = [&](Order a) {
        if (!g.print(a)) {
            std::cerr << variant << " " << a.product << " " << a.socket << " " << g.message << "\n";
            throw std::runtime_error("test rig install");
        }
    };
    mount(base);
    if (variant == 1 || variant == 2) {
        Order deck;
        deck.product = Plate;
        deck.feed = Feed::Aluminium;
        deck.parent = 1;
        deck.socket = Roof;
        deck.scale = .84;
        mount(deck);
        if (variant == 2) {
            Order panel;
            panel.product = Collector;
            panel.socket = Roof;
            panel.scale = .69;
            panel.parent = 2;
            mount(panel);
        }
    }
    if (variant >= 4) {
        for (auto socket : {Port, Starboard}) {
            Order q;
            q.parent = 1;
            q.socket = socket;
            q.along = -.21;
            mount(q);
        }
        if (variant == 5) {
            Order panel;
            panel.product = Collector;
            panel.parent = 1;
            panel.scale = .57;
            panel.socket = Tail;
            mount(panel);
        }
    }
    g.body = {{-15.8, 0., -12.0}, 1.567, -.426};
    g.body.pos.y = g.floorAt(g.body.pos);
    g.satellites[1] = scanTime;
    g.charge = 100.;
    g.attach();
    check(flat(w.pieces[0].p, station) < 1.e-6, "misplaced print");
}
void stable(Game& g) {
    const auto& root = g.work.pieces[0];
    check(std::isfinite(length(root.p) + length(root.v) + root.yaw + root.bank + root.pitch),
          "nonfinite response");
    check(length(root.v) < 30. && root.p.y >= g.floorAt(root.p) + root.foot - .001, "escaped ground");
    for (auto& p : g.work.pieces) {
        check(std::abs(length(p.p - root.p) - length(p.offset)) < 1.e-7, "detached weld");
        check(p.site == 1 && p.wet >= 0 && p.wet < 1.00001, "bad immersion");
    }
}
void pile(int count, bool fixed) {
    Game g;
    shoreTrial(g, false);
    g.work.pieces.clear();
    g.work.store = components(50000., 30000.);
    g.satellites[1] = scanTime;
    g.approach.parking = lookout;
    std::vector<V> start;
    for (int k = 0; k < count; ++k) {
        Order o;
        o.scale = .73;
        o.socket = fixed || k % 19 == 1 ? Fixed : Loose;
        V box = g.work.recipe(o).size;
        int x = (k * 71) % 16, z = (k * 71 / 16) % 16;
        V p{(x - 7.5) * 1.65, 0., (z - 7.5) * 1.53 - 2.3};
        g.body = {p + V(0, 0, 2.18 + .5 * hypot(box.x, box.z)), 0., 0.};
        g.body.pos.y = g.floorAt(g.body.pos);
        check(g.print(o), "pile print");
        start.push_back(g.work.pieces.back().p);
    }
    g.body = {lookout, 1.8, -.26};
    g.body.pos.y = g.floorAt(g.body.pos);
    for (int i = 0; i < 144; ++i)
        g.step({});
    using Timer = std::chrono::steady_clock;
    auto before = g.proper;
    double kick = 0., publish = 0.;
    ShoreRequest request;
    auto action = [](Game& v) { v.waitOnShore(22.); };
    auto begin = Timer::now();
    if (fixed) {
        check(!ShoreRequest::dense(g), "launched wait for anchors");
        g.waitOnShore(22.);
    } else {
        check(request.begin(g, 0., action) && request.waiting(), "surge start");
        kick = std::chrono::duration<double, std::milli>(Timer::now() - begin).count();
        check(g.proper == before, "early commit");
        g.body.yaw = .931;
        while (request.running()) {
            std::this_thread::yield();
            auto frame = Timer::now();
            request.poll(g, .2);
            if (!request.running())
                publish = std::chrono::duration<double, std::milli>(Timer::now() - frame).count();
            else
                check(g.proper == before, "partial publication");
            check(Timer::now() - begin < std::chrono::seconds(10), "hung background wait");
        }
        check(g.body.yaw == .931 && !g.tideAbort, "camera moved while waiting");
    }
    check(g.proper == before + 22., "wait not committed");
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
    int moved = 0;
    for (int j = 0; j < count; ++j) {
        auto& p = g.work.pieces[j];
        double away = flat(p.p, start[j]);
        check(std::isfinite(away + length(p.v)) && away < 90., "unbounded scatter");
        check(!p.fixed() || away < 1.e-8, "anchor shifted");
        moved += away > .4;
    }
    check(fixed || moved > count / 4, "ineffective surf");
    std::cout << (fixed ? "anchored " : "mixed ") << count << " displaced " << moved << " in " << ms
              << " ms dispatch " << kick << " ms publish " << publish << " ms" << std::endl;
    if (!fixed) {
        request.begin(g, 1., action);
        request.cancel();
        check(!request.waiting(), "cancel denied");
        auto now = g.earth;
        while (request.running()) {
            std::this_thread::yield();
            request.poll(g, 1.5);
        }
        check(g.earth == now && !g.tideAbort, "cancelled results published");
    }
}
} // namespace
int main(int argc, char** argv) {
    if (argc > 2 && std::string(argv[2]) == "--pile") {
        for (int n : {16, 64, 128, maxObjects})
            pile(n, false);
        pile(maxObjects, true);
        return 0;
    }
    bool full = argc > 2 && std::string(argv[2]) == "--all";
    int cases = 0, runup = 0, rigid = 0, wet = 0, children = 0;
    double error = 0., average = 0., maxDt = 0., maxDrift = 0., backwash = 0.;
    constexpr double duration = 21.;
    const V stops[] = {{0, 0, -2}, {6.1, 0, -8}, {-7.2, 0, 4}, {9., 0, 1.}, {17.5, 0, -6.}, {-17., 0, -4.}};
    for (bool quiet : {false, true})
        for (double yaw : {0., pi * .5, pi * .32, -pi * .91}) {
            if (!full && (yaw < 0 || yaw == pi * .32))
                continue;
            for (V hold : stops)
                for (int spec = 0; spec < 6; ++spec) {
                    Game live, warp;
                    arrange(live, hold, yaw, spec, quiet);
                    arrange(warp, hold, yaw, spec, quiet);
                    auto& base = live.work.pieces[0];
                    double low = base.p.z, peak = 0, move = 0;
                    bool under = false, part = false;
                    for (int i = 0; i < int(duration / tick + .5); ++i) {
                        live.step({});
                        double away = flat(base.p, hold);
                        peak = std::max(peak, away);
                        low = std::min(low, base.p.z);
                        move = std::max(move, base.p.z - low);
                        under |= base.wet > .02;
                        for (auto& p : live.work.pieces)
                            part |= !p.root() && p.wet > .05;
                        if (i % 60 == 0)
                            stable(live);
                    }
                    auto before = std::chrono::steady_clock::now();
                    warp.waitOnShore(duration);
                    double dt =
                        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before)
                            .count();
                    maxDt = std::max(dt, maxDt);
                    stable(live);
                    stable(warp);
                    double err = length(base.p - warp.work.pieces[0].p);
                    error = std::max(error, err);
                    average += err;
                    ++cases;
                    if (quiet) {
                        check(peak < .001 && flat(hold, warp.work.pieces[0].p) < .001, "neap displacement");
                        ++rigid;
                    } else {
                        runup += peak > 2.;
                        wet += under;
                        children += part;
                        maxDrift = std::max(peak, maxDrift);
                        backwash = std::max(move, backwash);
                        if (err > .12 || full)
                            std::cout << "bank " << hold.x << "," << hold.z << " yaw " << yaw << " load "
                                      << spec << " kg " << base.mass() << " wet " << under << " drift " << peak
                                      << " reverse " << move << " error " << err << " wait " << dt << " ms\n";
                    }
                }
        }
    std::cout << cases << " comparisons " << wet << " wet, " << children << " wet welds, " << runup
              << " moved >2m, " << rigid << " neap dry, longest " << maxDrift << "m backwash " << backwash
              << "m, discrepancy avg " << average / cases << " worst " << error << "m warp " << maxDt << "ms"
              << std::endl;
    check(runup > cases / 6 && children > cases / 10 && backwash > 1.5, "inactive surge");
    check(error < 1.5, "warp missed runup");
}
