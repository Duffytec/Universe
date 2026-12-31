#pragma once
#include "World.h"
#include <future>

namespace tide {
// A dense pile of floats or a long wait may require many contacts. Change
// no live poses, inventory or clocks until the complete new state is ready.
class ShoreRequest {
    using Image = std::unique_ptr<Game>;
    std::future<Image> task;
    std::shared_ptr<std::atomic_bool> stop;
    double yaw = 0., pitch = 0., start = 0.;
    bool shown = false;

  public:
    ~ShoreRequest() { cancel(); }
    bool running() const { return task.valid(); }
    bool waiting() const { return running() && !stop->load(std::memory_order_relaxed); }
    void cancel() {
        if (running())
            stop->store(true, std::memory_order_relaxed);
    }
    static bool dense(const Game& game) {
        if (game.system != 1 || game.phase != Phase::Ground || game.mode != Mode::Foot)
            return false;
        int count = 0;
        for (const auto& p : game.work.pieces) {
            if (p.site != 1 || p.onboard() || (p.base >= 0 && game.work.pieces[p.base].fixed()))
                continue;
            count += p.helm >= 0 ? 3 : 1;
            if (count >= 4)
                return true;
        }
        return false;
    }
    template <class Action> bool begin(Game& game, double now, Action action) {
        if (running())
            return true;
        if (!dense(game))
            return false;
        try {
            auto copy = std::make_unique<Game>(game);
            yaw = game.body.yaw;
            pitch = game.body.pitch;
            start = now;
            shown = false;
            stop = std::make_shared<std::atomic_bool>(false);
            copy->tideAbort = stop;
            task = std::async(std::launch::async, [image = std::move(copy), action]() mutable {
                action(*image);
                image->tideAbort.reset();
                return std::move(image);
            });
        } catch (const std::exception&) {
            game.say("暂时无法快进    现场已保留");
        }
        return true;
    }
    void poll(Game& game, double now) {
        if (!running())
            return;
        if (task.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            if (waiting() && !shown && now - start > .085) {
                game.say("潮汐快进    Esc 取消");
                shown = true;
            }
            return;
        }
        const bool use = waiting();
        try {
            auto result = task.get();
            if (use) {
                // The camera still responds while the simulation catches up.
                if (game.body.yaw != yaw || game.body.pitch != pitch) {
                    result->body.yaw = game.body.yaw;
                    result->body.pitch = game.body.pitch;
                }
                result->distanceFactor = game.distanceFactor;
                result->kit = game.kit;
                game = std::move(*result);
            }
        } catch (const std::exception&) {
            if (use)
                game.say("快进中断    现场已保留");
        }
        stop.reset();
    }
};
} // namespace tide
