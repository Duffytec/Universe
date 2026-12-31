#include "Sound.h"
#include <fstream>
#include <iostream>
#include <iomanip>
#include <thread>
using namespace tide;
int main(int argc, char** argv) {
    auto dir = std::filesystem::path(argv[0]).parent_path() / "data";
    if (argc > 1 && argv[1][0] != '-')
        dir = argv[1];
    loadLunarStates(dir);
    Game g;
    g.stage = 5;
    g.system = 1;
    g.boost = true;
    g.board();
    g.phase = Phase::Space;
    g.ship = {landing, 0, asin(unit(gate - landing).y)};
    g.command(Command::Pilot);
    Mixer m;
    std::ofstream raw;
    if (argc > 1 && std::string(argv[1]) == "--pcm")
        raw.open("passage.pcm", std::ios::binary);
    if (argc > 1 && std::string(argv[1]) == "--silent-device") {
        Sound output;
        if (!output.available())
            return 2;
        for (int i = 0; i < 15; ++i) {
            output.update(g, true);
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        return 0;
    }
    int16_t block[200];
    int current = 0, slow = 0, cycles = 0;
    double previous = 0;
    struct Stats {
        double power = 0, peak = 0, step = 0, engine = 0;
        int size = 0;
    };
    Stats levels[3];
    for (int k = 0; k < 3600; ++k) {
        g.step({});
        int where = g.transit() ? 1 : g.trips ? 2 : 0;
        if (where != current) {
            current = where;
            ++cycles;
        }
        if (where == 1)
            ++slow;
        m.fill(block, 200, g, false);
        if (raw.is_open())
            raw.write(reinterpret_cast<char*>(block), sizeof(block));
        Stats& s = levels[where];
        for (int16_t q : block) {
            double x = q / 32768.;
            s.step = std::max(s.step, std::abs(x - previous));
            previous = x;
            s.peak = std::max(s.peak, std::abs(x));
            s.power += x * x;
            ++s.size;
        }
        if (where == 1 && g.duration > .4 && m.inTunnel < .999)
            return 3;
    }
    if (cycles != 2 || slow * tick < 3. || slow * tick > 21.)
        return 4;
    std::cout << std::fixed << std::setprecision(2);
    auto db = [](double x) { return 20. * std::log10(std::max(x, 1.e-12)); };
    for (auto& s : levels) {
        auto rms = sqrt(s.power / s.size);
        std::cout << s.size / 24000. << " s   peak " << db(s.peak) << " dBFS   RMS " << db(rms)
                  << " dBFS   max sample step " << s.step << "\n";
        if (s.peak > .13 || s.step > .065 || rms < .002)
            return 5;
    }
    if (levels[1].power / levels[1].size > levels[0].power / levels[0].size)
        return 6;
    for (int j = 0; j < 20; ++j)
        m.fill(block, 200, g, true);
    for (auto s : block)
        if (std::abs(s) > 2)
            return 7;
    auto quiet = m, full = m;
    int16_t q[200], f[200];
    for (int i = 0; i < 100; i++) {
        quiet.fill(q, 200, g, false, .3);
        full.fill(f, 200, g, false, 1.);
    }
    if (std::abs(quiet.volume - .3) > .00001 || std::abs(full.volume - 1.) > .00001)
        return 8;
    for (int j = 0; j < 200; j++)
        if (std::abs(q[j] - .3 * f[j]) > 1.5)
            return 9;
    Mixer lunar;
    Game moon;
    moon.mode = Mode::Ship;
    moon.phase = Phase::Lander;
    for (int i = 0; i < 25; i++) {
        lunar.fill(q, 200, moon, false);
        for (auto x : q)
            if (x != 0)
                return 10;
    }
    moon.luna.nozzle = .21;
    int peak = 0;
    for (int i = 0; i < 25; i++) {
        lunar.fill(q, 200, moon, false);
        for (auto x : q)
            peak = std::max(peak, abs(int(x)));
    }
    if (peak < 300 || peak > 4000)
        return 11;
    std::cout << "Lunar coast silent, thrust peak " << db(peak / 32768.) << " dBFS\n";
    auto street = std::make_unique<Game>();
    street->stage = 2;
    street->command(Command::Car);
    street->thirdPerson = false;
    street->rain.set(Rain::Shower, true);
    Game& drive = *street;
    Mixer downpour, dry;
    double energy = 0.;
    int maxDiff = 0;
    for (int frame = 0; frame < 150; ++frame) {
        drive.rain.rate = 1.;
        downpour.fill(q, 200, drive, false);
        drive.rain.rate = 0.;
        dry.fill(f, 200, drive, false);
        for (int j = 0; j < 200; j++) {
            double diff = (q[j] - f[j]) / 32768.;
            energy += diff * diff;
            maxDiff = std::max(maxDiff, std::abs(int(q[j]) - int(f[j])));
        }
    }
    double rms = sqrt(energy / 30000.);
    std::cout << "Windscreen rain " << db(rms) << " dBFS peak delta " << maxDiff << "\n";
    if (rms < .003 || rms > .052 || maxDiff > 8300)
        return 12;
    drive.rain.rate = 1.;
    for (int i = 0; i < 60; ++i)
        downpour.fill(q, 200, drive, true);
    for (int16_t x : q)
        if (std::abs(int(x)) > 2)
            return 13;
    return 0;
}
