#include "Sound.h"
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#endif
namespace tide {
void Mixer::fill(int16_t* samples, int count, const Game& g, bool silent) {
    const int stamp = int(g.mode) * 100000 + g.stage * 10000 + int(g.taken) * 10 + int(g.phase) +
                      g.survey * 1000 + int(g.sampled) * 4000;
    if (previous >= 0 && stamp != previous)
        impact = 1;
    previous = stamp;
    if (g.mode == Mode::Foot && std::abs(g.bob - steps) > pi) {
        steps = g.bob;
        impact = .45;
    }
    const double speed = std::abs(g.velocity);
    double freq = g.mode == Mode::Car     ? 42. + speed * 3.
                  : g.mode == Mode::Drone ? 139. + 9 * sin(clock * 4.)
                  : g.mode == Mode::Ship  ? 51. + speed * .55
                                          : 0.;
    double air = g.orbit() ? 0. : g.system == 2 ? .35 : .4 + std::max(0., 1. - std::abs(g.eye().x + 7) * .073);
    for (int i = 0; i < count; i++) {
        clock += 1. / 24000;
        double n = random.next() * 2 - 1.;
        low += .036 * (n - low);
        mid += .27 * (n - mid);
        wash += .009 * (n - wash);
        motor += .0012 * (freq - motor);
        phase += 2 * pi * motor / 24000.;
        if (phase > 2 * pi)
            phase -= 2 * pi;
        volume += .002 * ((silent ? 0. : 1.) - volume);
        rush += .0006 * (g.flash - rush);
        double surf = air * (.30 + .13 * sin(clock * 1.17) + .1 * sin(clock * .63)) * (low * .38 + mid * .12);
        double engine = std::min(motor * .038, 1.) * (.045 * sin(phase) + .019 * sin(phase * 2) + .08 * low);
        double contact =
            impact * (low * .64 + mid * .24 + sin(clock * 577) * .038) + n * .135 * pow(impact, 7.);
        double portal = rush * (wash * 2.2 + low * .54 + mid * .18);
        impact *= .9984;
        if (impact < 1.e-7)
            impact = 0;
        samples[i] = int16_t(29200 * std::clamp(volume * (surf + engine + contact + portal), -.85, .85));
    }
}
struct Sound::Output {
    Mixer mix;
#ifdef _WIN32
    HWAVEOUT out = nullptr;
    static constexpr int blocks = 5, size = 480;
    int16_t data[blocks][size]{};
    WAVEHDR header[blocks]{};
    int next = 0;
    ~Output() {
        if (out) {
            waveOutReset(out);
            for (auto& h : header)
                if (h.dwFlags & WHDR_PREPARED)
                    waveOutUnprepareHeader(out, &h, sizeof(h));
            waveOutClose(out);
        }
    }
#endif
};
Sound::Sound() {
#ifdef _WIN32
    WAVEFORMATEX fmt{WAVE_FORMAT_PCM, 1, 24000, 48000, 2, 16, 0};
    auto d = std::make_unique<Output>();
    if (waveOutOpen(&d->out, WAVE_MAPPER, &fmt, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR)
        return;
    for (int i = 0; i < Output::blocks; i++) {
        auto& h = d->header[i];
        h.lpData = reinterpret_cast<char*>(d->data[i]);
        h.dwBufferLength = sizeof(d->data[i]);
        if (waveOutPrepareHeader(d->out, &h, sizeof(h)) != MMSYSERR_NOERROR)
            return;
    }
    device = std::move(d);
#endif
}
Sound::~Sound() = default;
void Sound::update(const Game& g, bool silent) {
#ifdef _WIN32
    if (!device)
        return;
    auto& d = *device;
    if (silent && d.mix.volume < .001)
        return;
    for (int i = 0; i < Output::blocks; i++) {
        auto& h = d.header[d.next];
        if (h.dwFlags & WHDR_INQUEUE)
            break;
        d.mix.fill(d.data[d.next], Output::size, g, silent);
        if (waveOutWrite(d.out, &h, sizeof(h)) != MMSYSERR_NOERROR) {
            device.reset();
            return;
        }
        d.next = (d.next + 1) % Output::blocks;
    }
#else
    (void)g;
    (void)silent;
#endif
}
} // namespace tide
