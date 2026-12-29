#pragma once
#include "Roads.h"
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
        bool automatic = false, onMap = false;
    } next;
    struct Result {
        Query source;
        RoadPlan plan;
    };
    bool waiting = false, ignore = false;
    std::shared_ptr<std::atomic_bool> stop;
    std::future<Result> job;
    void launch() {
        waiting = ignore = false;
        stop = std::make_shared<std::atomic_bool>(false);
        job = std::async(std::launch::async, [q = next, flag = stop] {
            return Result{q, planRoad(q.origin, q.face, q.target, q.automatic, flag.get())};
        });
    }

  public:
    ~RoadRequest() { cancel(); }
    void submit(V origin, V face, V target, bool automatic, bool onMap) {
        next = {origin, face, target, automatic, onMap};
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
    bool poll(RoadPlan& plan, V& origin, bool& onMap) {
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
        origin = result.source.origin;
        onMap = result.source.onMap;
        return true;
    }
};
} // namespace tide
