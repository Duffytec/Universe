#include "World.h"
#include "Practice.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace tide;
namespace {
void require(bool ok, const char* msg) {
    if (!ok)
        throw std::runtime_error(msg);
}
void checkpoint(Game& g, bool active) {
    std::filesystem::path path = "shoreline.test.save";
    require(g.save(path), "save incident");
    Game h;
    require(h.load(path), "restore incident");
    require(length(g.pad() - h.pad()) < 1.e-8 && g.wash.free == h.wash.free &&
                length(g.wash.velocity - h.wash.velocity) < 1.e-9 &&
                length(g.wash.spin - h.wash.spin) < 1.e-9 && length(h.wash.up() - g.wash.up()) < 1.e-9 &&
                h.work.pieces.size() == g.work.pieces.size(),
            "hull save");
    std::ifstream file(path, std::ios::binary);
    std::string raw((std::istreambuf_iterator<char>(file)), {});
    file.close();
    auto start = raw.find("\nWASH "), end = raw.find("\nEND", start);
    require(start != std::string::npos && end != std::string::npos, "hull section");
    if (active) {
        raw.replace(start, end - start, "\nWASH 1 2 0 0 0 0 0 0 0 0 0 0 0");
        std::ofstream(path, std::ios::binary) << raw;
        Game reject;
        require(!reject.load(path), "invalid quaternion");
        for (int j = 0; j < 20; ++j) {
            g.step({});
            h.step({});
        }
        require(length(h.pad() - g.pad()) < .014 && length(h.wash.up() - g.wash.up()) < .007,
                "resume mid-wave");
    } else {
        raw.erase(start, end - start);
        raw.replace(raw.find("FARTIDE "), 10, "FARTIDE 33");
        std::ofstream(path, std::ios::binary) << raw;
        Game old;
        require(old.load(path) && !old.wash.free, "v33 compatible");
    }
    std::filesystem::remove(path);
}
void trial(bool side, bool capsule) {
    Game g;
    shoreTrial(g, side, capsule);
    require(g.work.pieces.size() == 3, "load test buoys");
    auto& a = g.work.pieces[0];
    auto& b = g.work.pieces[1];
    auto& post = g.work.pieces[2];
    V pad = g.pad(), fixed = a.p, loose = b.p;
    require(a.fixed() && !b.fixed() && !post.fixed(), "moorings");
    checkpoint(g, false);
    double high = 0., shift = 0., in = loose.z, out = 0., low = 1., crest = 0.;
    int bow = 0;
    while (g.proper < 64.) {
        g.step({});
        if (g.proper < 50.)
            require(!g.wash.free && length(g.pad() - pad) < 1.e-8, "premature hit");
        if (side && g.proper > 53.45 && g.proper < 53.46) {
            require(g.wash.wet > .05, "ship not afloat");
            g.board();
            require(g.mode == Mode::Foot && g.wash.free, "boarding under water");
            checkpoint(g, true);
        }
        require(length(a.p - fixed) < 1.e-8, "anchor dragged");
        require(g.swim.wet < .001, "observation ridge flooded");
        for (int i = 0; i < g.water.count; ++i)
            bow += g.water.wakes[i].source == WaterFrame::Bow;
        high = std::max(high, g.pad().y - pad.y);
        shift = std::max(shift, flat(g.pad(), pad));
        low = std::min(low, g.wash.up().y);
        in = std::min(in, b.p.z);
        out = std::max(out, b.p.z - in);
        crest = std::max(crest, g.waterAt(pad));
    }
    std::cout << (capsule ? "capsule" : "landed") << (side ? " across" : " head") << " loft " << high
              << " drift " << shift << " up " << low << " final " << g.wash.up().y << " quiet " << g.wash.quiet
              << " buoy " << loose.z - in << " return " << out << " post " << post.pitch << " crest " << crest
              << " spray " << bow << std::endl;
    require(high > .86 && shift > 4. && crest > 4. && bow > 24, "missing impact");
    require(g.wash.free && g.wash.quiet > .7 && length(g.wash.velocity) == 0., "did not settle");
    require(g.wash.tipped() == side && (side || g.wash.up().y > .94), "righting moment");
    require(loose.z - in > 9. && out > 3. && std::abs(post.pitch) > 1.1, "cargo transport");
    if (side) {
        g.board();
        require(g.mode == Mode::Foot, "tipped boarding");
        g.body.pos = g.pad() + V(1., 0., 0.);
        g.command(Command::Alternate);
        require(!g.lowFlight() && g.wash.tipped(), "tipped ignition");
    }
    g.command(Command::Recall);
    require(length(g.pad() - pads[1]) < .001 && !g.wash.free, "dry recovery");
}
} // namespace
int main() {
    trial(false, false);
    trial(false, true);
    trial(true, true);
    for (int i = 0; i < 4; ++i) {
        Game g;
        shoreTrial(g, true);
        auto start = std::chrono::steady_clock::now();
        if (!i) {
            Control c;
            c.wait = true;
            g.step(c);
        }
        if (i == 1) {
            g.satellites[1] = scanTime;
            g.waitOnShore(24.);
        }
        if (i == 2)
            g.command(Command::TideWait);
        if (i == 3) {
            g.earth = g.ocean().period * .5 * g.ratio();
            Control c;
            c.wait = true;
            g.step(c);
        }
        auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        std::cout << "time skip " << i << " up " << g.wash.up().y << " z " << g.pad().z << " cost " << ms
                  << " ms" << std::endl;
        if (i != 3) {
            require(g.wash.tipped() && g.pad().z < -15., "skipped wave");
            require(std::abs(g.work.pieces[2].pitch) > 1.1 && g.work.pieces[1].p.z < -5.,
                    "skipped loose cargo");
        } else
            require(!g.wash.free, "neap tide launched ship");
    }
}
