#include "spawn_manager.h"

namespace convoy {

SpawnManager::SpawnManager(int max_advances_per_frame, double timeout_s)
    : max_advances_per_frame_(max_advances_per_frame > 0 ? max_advances_per_frame : 1)
    , timeout_s_(timeout_s > 1.0 ? timeout_s : 12.0) {}

uint64_t SpawnManager::bump_generation_and_cancel_all() {
    ++generation_;
    for (auto& req : queue_) {
        req.canceled = true;
    }
    return generation_;
}

void SpawnManager::cancel_slot(int slot_index) {
    for (auto& req : queue_) {
        if (req.slot_index == slot_index) {
            req.canceled = true;
        }
    }
}

uint64_t SpawnManager::enqueue(
    int slot_index,
    int crew_index,
    SpawnKind kind,
    ModelKey model_key,
    const Vec3& pos,
    float heading_rad,
    double now_s) {

    SpawnRequest req;
    req.request_id = next_request_id_++;
    req.generation_id = generation_;
    req.slot_index = slot_index;
    req.crew_index = crew_index;
    req.kind = kind;
    req.model_key = model_key;
    req.position = pos;
    req.heading_rad = heading_rad;
    req.queued_at_s = now_s;
    queue_.push_back(req);
    return req.request_id;
}

void SpawnManager::tick(INativeAdapter& adapter, double now_s, const CompletionCallback& cb) {
    int advances = 0;
    size_t i = 0;
    while (i < queue_.size() && advances < max_advances_per_frame_) {
        SpawnRequest& req = queue_[i];
        const bool stale = req.canceled || (req.generation_id != generation_);

        // Never even start a task that was canceled before dispatch.
        if (stale && !req.dispatched) {
            SpawnResult res{req.request_id, req.generation_id, req.slot_index, req.crew_index, req.kind, false, true, {}};
            queue_.erase(queue_.begin() + static_cast<ptrdiff_t>(i));
            if (cb) cb(res);
            continue;
        }

        ++advances;

        if (!req.dispatched) {
            req.dispatched = true;
            req.backend_handle = (req.kind == SpawnKind::Vehicle)
                ? adapter.spawn_vehicle_begin(req.model_key, req.position, req.heading_rad)
                : adapter.spawn_ped_begin(req.model_key, req.position, req.heading_rad);
            if (req.backend_handle == 0) {
                SpawnResult res{req.request_id, req.generation_id, req.slot_index, req.crew_index, req.kind, false, stale, {}};
                queue_.erase(queue_.begin() + static_cast<ptrdiff_t>(i));
                if (cb) cb(res);
                continue;
            }
        }

        EntityRef made{};
        const SpawnPollStatus st = adapter.spawn_poll(req.backend_handle, made);
        const bool timed_out = (st == SpawnPollStatus::Pending) && ((now_s - req.queued_at_s) > timeout_s_);

        if (st == SpawnPollStatus::Pending && !timed_out) {
            ++i;
            continue;
        }

        if (timed_out) {
            adapter.spawn_cancel(req.backend_handle);
        }

        // If canceled/stale while in flight, immediately delete any late-arriving entity!
        if (stale && st == SpawnPollStatus::Ready && made.valid()) {
            adapter.delete_entity(made);
            ++canceled_cleanups_;
            made = EntityRef{};
        }

        SpawnResult res;
        res.request_id = req.request_id;
        res.generation_id = req.generation_id;
        res.slot_index = req.slot_index;
        res.crew_index = req.crew_index;
        res.kind = req.kind;
        res.canceled = stale;
        res.limit_reached = (!stale && st == SpawnPollStatus::LimitReached);
        res.succeeded = (!stale && st == SpawnPollStatus::Ready && made.valid());
        res.entity = res.succeeded ? made : EntityRef{};

        queue_.erase(queue_.begin() + static_cast<ptrdiff_t>(i));
        if (cb) cb(res);
    }
}

} // namespace convoy
