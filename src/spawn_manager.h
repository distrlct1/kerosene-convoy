#pragma once

#include "convoy_types.h"
#include "native_adapter.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace convoy {

enum class SpawnKind : int {
    Vehicle = 0,
    Ped = 1,
};

struct SpawnRequest {
    uint64_t request_id = 0;
    uint64_t generation_id = 0;
    int slot_index = -1;
    int crew_index = -1; // -1 for vehicle
    SpawnKind kind = SpawnKind::Vehicle;
    ModelKey model_key = 0;
    Vec3 position;
    float heading_rad = 0.0f;
    bool canceled = false;
    bool dispatched = false;
    double queued_at_s = 0.0;
    uint64_t backend_handle = 0;
};

struct SpawnResult {
    uint64_t request_id = 0;
    uint64_t generation_id = 0;
    int slot_index = -1;
    int crew_index = -1;
    SpawnKind kind = SpawnKind::Vehicle;
    bool succeeded = false;
    bool canceled = false;
    bool limit_reached = false;
    EntityRef entity;
};

// Frame-sliced async entity spawn queue with monotonic generation_id cancellation (spec.md §4.1).
// Guarantees that canceled/late-arriving entities are immediately deleted instead of leaking.
class SpawnManager {
public:
    using CompletionCallback = std::function<void(const SpawnResult&)>;

    explicit SpawnManager(int max_advances_per_frame = 2, double timeout_s = 12.0);

    uint64_t current_generation() const noexcept { return generation_; }
    uint64_t bump_generation_and_cancel_all();
    void cancel_slot(int slot_index);

    uint64_t enqueue(
        int slot_index,
        int crew_index,
        SpawnKind kind,
        ModelKey model_key,
        const Vec3& pos,
        float heading_rad,
        double now_s);

    // Advances at most max_advances_per_frame_ requests per tick; invokes cb on completion.
    void tick(INativeAdapter& adapter, double now_s, const CompletionCallback& cb);

    size_t pending_count() const noexcept { return queue_.size(); }
    uint64_t canceled_cleanup_count() const noexcept { return canceled_cleanups_; }

private:
    int max_advances_per_frame_;
    double timeout_s_;
    uint64_t generation_ = 1;
    uint64_t next_request_id_ = 1;
    uint64_t canceled_cleanups_ = 0;
    std::vector<SpawnRequest> queue_;
};

} // namespace convoy
