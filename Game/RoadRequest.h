#pragma once
#include "Roads.h"
#include "Parking.h"
#include <chrono>
#include <future>
#include <memory>

namespace tide {
// Never launch a second search while the first one holds world pages.
// Fast clicks replace the pending destination. A suspended expedition can
// invalidate the answer without waiting for the thread to finish.
class RoadRequest {
    struct Query {
        V origin, face, target;
        bool automatic = false, onMap = false, preview = false, pinned = false, pullOut = false;
        std::shared_ptr<const Departure> departure;
    } next;
    struct Result {
        Query source;
        RoadPlan plan;
        RouteChart chart;
    };
    bool waiting = false, ignore = false;
    std::shared_ptr<std::atomic_bool> stop;
    std::future<Result> job;
    void launch() {
        waiting = ignore = false;
        stop = std::make_shared<std::atomic_bool>(false);
        job = std::async(std::launch::async, [q = next, flag = stop] {
            Result result{q,
                          q.pullOut  ? q.departure->plan(q.target, q.automatic, flag.get(), q.pinned)
                          : q.pinned ? pinStreet(q.origin, q.face, q.target, flag.get())
                                     : planRoad(q.origin, q.face, q.target, q.automatic, flag.get()),
                          {}};
            if (q.pinned && q.departure && !result.plan.active() && !flag->load(std::memory_order_relaxed))
                result.plan = q.departure->acrossCountry(q.target, flag.get());
            // Some islands have no through-road. Offer a drive to the local
            // centre if there is no reachable outlying junction ahead.
            if (q.preview && q.automatic && !result.plan.active())
                result.plan = planRoad(q.origin, q.face, q.target, false, flag.get());
            if (q.preview && result.plan.active())
                result.chart = RouteChart::survey(result.plan, flag.get());
            return result;
        });
    }

  public:
    ~RoadRequest() { cancel(); }
    void submit(V origin, V face, V target, bool automatic, bool onMap, bool preview = false,
                const Game* vehicle = nullptr, bool pinned = false) {
        next = {origin, face, target, automatic, onMap, preview, pinned, false, {}};
        if (vehicle && vehicle->roadSeat() && !vehicle->site()) {
            auto key = vehicle->roadSkin().key;
            next.pullOut =
                std::abs(vehicle->velocity) < 1.9 &&
                (key.bay() || key.source == MotorSource::Cycle || key.source == MotorSource::Salvage);
            if (pinned || next.pullOut)
                next.departure = std::make_shared<Departure>(*vehicle);
        }
        if (job.valid()) {
            stop->store(true, std::memory_order_relaxed);
            waiting = true;
        } else
            launch();
    }
    void cancel() {
        waiting = false;
        ignore = true;
        if (stop)
            stop->store(true, std::memory_order_relaxed);
    }
    bool busy() const { return job.valid() && (waiting || !ignore); }
    bool poll(RoadPlan& plan, V& origin, bool& onMap, RouteChart* chart = nullptr) {
        if (!job.valid() || job.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return false;
        auto result = job.get();
        if (waiting) {
            launch();
            return false;
        }
        if (ignore)
            return false;
        plan = std::move(result.plan);
        if (chart)
            *chart = std::move(result.chart);
        origin = result.source.origin;
        onMap = result.source.onMap;
        return true;
    }
};
} // namespace tide
