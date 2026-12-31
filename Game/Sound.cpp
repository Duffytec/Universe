#include "Sound.h"
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#elif defined(TIDE_PULSE)
#include <condition_variable>
#include <mutex>
#include <thread>
#include <pulse/simple.h>
#endif
namespace tide {
void Mixer::fill(int16_t* samples, int count, const Game& g, bool silent, double level) {
    const int stamp = int(g.mode) * 100000 + g.stage * 10000 + int(g.taken) * 10 + int(g.phase) +
                      g.survey * 1000 + int(g.sampled) * 4000;
    if (previous >= 0 && stamp != previous && g.mode != Mode::Ship) {
        if (previous / 100000 == int(Mode::Ship)) {
            steps = g.bob;
            impact = 0.;
        } else
            impact = .65;
    }
    if (g.mode == Mode::Ship)
        impact = 0;
    previous = stamp;
    if (g.mode == Mode::Foot && std::abs(g.bob - steps) > pi) {
        steps = g.bob;
        impact = .45;
    }
    const double speed = g.deep() ? 100. * std::abs(g.beta()) : std::abs(g.velocity);
    double freq = g.mode == Mode::Car ? 42. + speed * 3.
                  : g.mode == Mode::Drone
                      ? (g.quad.live ? g.quad.rpm() / 36. : 139.) * (1. + .008 * sin(clock * 4.))
                  : g.mode == Mode::Ship ? 51. + speed * .55
                                         : 0.;
    double air = g.orbit() ? 0. : g.system == 2 ? .35 : .4 + std::max(0., 1. - std::abs(g.eye().x + 7) * .073);
    if (g.system == 1 && !g.orbit()) {
        auto t = g.ocean();
        air = .8 + .7 * saturate(t.amplitude / 40.) * exp(-std::abs(t.centre) * .004);
    }
    if (g.mode == Mode::Ship && !g.orbit()) {
        double outside = g.phase == Phase::Descending ? g.duration : 6. - g.duration;
        air *= smooth((outside - 2.7) / 3.3);
        freq *= smooth((6. - outside) / .7);
    }
    if (g.powered()) {
        double thrust = g.launch.power();
        air = .4 * exp(-std::max(0., g.launch.altitude()) * .15) + .5 * saturate(g.launch.q / 33000.) +
              .86 * thrust;
        freq = thrust * (33. + g.launch.acceleration * 7. + (g.launch.level ? 12. : 0.));
    }
    if (g.entering()) {
        air = .09 + .83 * saturate(g.descent.pressure / 27000.) + .22 * g.descent.canopy;
        freq = 32. * saturate(g.descent.pressure / 16000.) + 44. * g.descent.throttle;
    }
    if (g.lowFlight()) {
        air = .08 + (g.system == 1 ? .32 : .12) * saturate(g.velocity / .071);
        freq = std::sqrt(g.luna.nozzle) * 72.;
    }
    if (g.onRock()) {
        // Hull vibration in a vacuum, with a subdued pressure-dependent rush during Mars entry.
        air = g.onMars() && g.landingRock() ? .24 * smooth(g.luna.radar.q * .00014) : 0.;
        if (g.landingRock())
            freq = std::sqrt(g.luna.nozzle) * 72.;
        else if (g.mode == Mode::Car)
            freq = std::min(100., speed * 5.8);
        else
            freq = 0.;
    }
    double slip = 0.;
    if (g.mode == Mode::Car && !g.onRock()) {
        const auto& d = g.motion;
        impact = std::max(impact, .49 * d.shock * d.shock);
        double surface = 0.;
        int n = g.work.pilot ? 6 : 4;
        for (int k = 0; k < n; ++k)
            surface += std::abs(d.tyres[k].surface) / n;
        // The drivetrain follows wheel speed even during wheelspin.
        freq = std::min(280., (surface * 5.1 + 22.) * saturate(surface * .8));
        slip = .055 * smooth(speed / 25.) + d.skid * (g.alpine ? .124 : .181);
    }
    if (g.sailing()) {
        const auto& drive = g.helmPod()->drive;
        double rpm = .5 * (std::abs(drive.port) + std::abs(drive.starboard));
        freq = std::sqrt(rpm) * 103.;
        air += .51 * saturate(speed / 8.) + .18 * drive.wet * rpm;
    }
    if (g.airborneCamera()) {
        // Keep rotor rate in sync while following the player's car.
        freq = g.quad.rpm() / 36.;
        slip *= .045;
        impact = 0.;
    }
    const double strain = g.vibration();
    double under = g.immersed(), splash = g.mode == Mode::Foot ? g.swim.splash : 0.;
    const double rain = g.rainZone() ? g.rain.rate * (1. - under) : 0.;
    const bool windscreen = g.roadSeat() && !g.cycling() && !g.airborneCamera() && !g.thirdPerson;
    const double spray = g.rainZone() && g.roadSeat() && !g.airborneCamera() && g.motion.paved
                             ? g.rain.film * smooth(speed / 21.)
                             : 0.;
    const bool wet = rain > 0. || spray > 0. || shower > 1.e-6 || hiss > 1.e-6;
    if (wet && windscreen)
        air *= 1. - .67 * rain;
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
        volume += .002 * ((silent ? 0. : std::clamp(level, 0., 1.)) - volume);
        rush += .0008 * (strain - rush);
        inTunnel += .00104 * ((g.transit() ? 1. : 0.) - inTunnel);
        double surf = air * (.30 + .13 * sin(clock * 1.17) + .1 * sin(clock * .63)) * (low * .38 + mid * .12);
        surf = surf * (1. - under * .88) + wash * under * .54 + splash * (.17 * mid + .28 * low);
        double engine = std::min(motor * .038, 1.) * (.045 * sin(phase) + .019 * sin(phase * 2) + .08 * low);
        tyre += .002 * (slip - tyre);
        double contact = tyre * (mid - .7 * low) + impact * (low * .64 + mid * .24 + sin(clock * 577) * .038) +
                         n * .135 * pow(impact, 7.);
        if (wet) {
            // Reuse the pressure noise for the tread hiss. A sparse
            // excitation and a damped two-pole response make the bead
            // impacts intermittent, with a lower resonance in the cab.
            shower += .0014 * (rain - shower);
            hiss += .002 * (spray - hiss);
            double pulse = n > 1. - .018 * shower ? .0115 * n : 0.;
            double old = drops;
            drops = (windscreen ? 1.82 : 1.51) * drops - .914 * coat + pulse;
            coat = old;
            surf += (windscreen ? .53 : 1.) * ((mid - .57 * low) * (.066 * shower + .137 * hiss) +
                                               (n - mid) * (.016 * shower + .023 * hiss)) +
                    (drops - coat) * 2.74;
        }
        if (g.onRock())
            contact *= .41;
        // Inside a pressure hull the pilot hears structural vibration, not an
        // exterior shock. The two damped modes have a smooth, phase-locked envelope.
        double portal = 0.;
        if (inTunnel > .0004) {
            double strainAngle = clock * (2 * pi * 31.5) + wash * .9;
            double flex = .022 * sin(strainAngle) + .015 * sin(clock * (2 * pi * 47.2));
            double shake = rush * rush * (.46 + .54 * std::abs(sin(strainAngle * .038)));
            // A soft secondary panel buzz follows the same load as the view roll.
            double panel = (.006 * sin(strainAngle * 3.75 + low) + .028 * mid) * shake;
            portal = rush * (flex + .049 * wash) + panel;
            engine *= 1. - inTunnel;
        }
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
#elif defined(TIDE_PULSE)
    using Buffer = std::array<int16_t, 480>;
    pa_simple* out = nullptr;
    std::array<Buffer, 3> ring{};
    std::mutex lock;
    std::condition_variable ready;
    size_t front = 0, queued = 0;
    bool close = false;
    std::thread thread;
    void play() {
        for (;;) {
            Buffer block;
            {
                std::unique_lock guard(lock);
                ready.wait(guard, [this]() { return queued || close; });
                if (close)
                    return;
                block = ring[front];
                front = (front + 1) % ring.size();
                --queued;
            }
            // pa_simple_write can block. Never call it on the frame thread.
            if (pa_simple_write(out, block.data(), sizeof(block), nullptr) < 0) {
                std::lock_guard guard(lock);
                close = true;
                return;
            }
        }
    }
    ~Output() {
        {
            std::lock_guard guard(lock);
            close = true;
        }
        ready.notify_one();
        if (thread.joinable())
            thread.join();
        if (out)
            pa_simple_free(out);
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
#elif defined(TIDE_PULSE)
    pa_sample_spec spec{PA_SAMPLE_S16NE, 24000, 1};
    auto d = std::make_unique<Output>();
    // 40 ms server target plus a three-block client queue.
    pa_buffer_attr attr{UINT32_MAX, 1920, 960, 480, UINT32_MAX};
    d->out = pa_simple_new(nullptr, "universe", PA_STREAM_PLAYBACK, nullptr, "universe", &spec, nullptr, &attr,
                           nullptr);
    if (!d->out)
        return;
    d->thread = std::thread(&Output::play, d.get());
    device = std::move(d);
#endif
}
Sound::~Sound() = default;
void Sound::update(const Game& g, bool silent, double level) {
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
        d.mix.fill(d.data[d.next], Output::size, g, silent, level);
        if (waveOutWrite(d.out, &h, sizeof(h)) != MMSYSERR_NOERROR) {
            device.reset();
            return;
        }
        d.next = (d.next + 1) % Output::blocks;
    }
#elif defined(TIDE_PULSE)
    if (!device)
        return;
    auto& d = *device;
    if (silent && d.mix.volume < .001)
        return;
    std::unique_lock guard(d.lock);
    if (d.close) {
        guard.unlock();
        device.reset();
        return;
    }
    while (d.queued < d.ring.size()) {
        auto& b = d.ring[(d.front + d.queued) % d.ring.size()];
        d.mix.fill(b.data(), int(b.size()), g, silent, level);
        ++d.queued;
    }
    guard.unlock();
    d.ready.notify_one();
#else
    (void)g;
    (void)silent;
    (void)level;
#endif
}
} // namespace tide
