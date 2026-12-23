#pragma once

#include "convoy_unit.h"
#include "diagnostics.h"
#include "driving_controller.h"
#include "native_adapter.h"
#include "saved_fleet_store.h"
#include "spawn_manager.h"

#include <functional>
#include <unordered_map>
#include <vector>

namespace convoy {

// Manages saved-fleet capture, batch spawning, and deferred part restoration.
class SavedFleetSpawner {
public:
    using NotifyFn = std::function<void(const char*)>;
    using TransitionFn = std::function<void(ConvoyUnit&, UnitState, double)>;

    SavedFleetSpawner(
        INativeAdapter& adapter,
        Diagnostics& diag,
        ConvoyConfig& config,
        SpawnManager& spawner,
        DrivingController& driving);

    void clear();
    void cancel_slot(int slot_index);

    bool capture_active_fleet(
        const std::vector<ConvoyUnit>& units,
        std::vector<SavedCarRecord>& out_cars) const;

    void spawn_saved_fleet(
        std::vector<ConvoyUnit>& units,
        const SavedFleetSlot& slot,
        bool replace_existing,
        double now_s,
        bool& deployed,
        const TransitionFn& transition,
        const std::function<int(int)>& expand_slots_fn,
        const std::function<void(int)>& remove_driver_fn,
        const std::function<void(ConvoyUnit&)>& cleanup_unit_fn,
        const std::function<ModelKey(int, int)>& resolve_ped_key_fn,
        const NotifyFn& notify_fn);

    void tick_part_restores(double now_s);

    void on_vehicle_spawn_succeeded(
        ConvoyUnit& u,
        const SpawnResult& res,
        double now_s,
        const NotifyFn& notify_fn);

    bool on_vehicle_spawn_failed(
        ConvoyUnit& u,
        const SpawnResult& res,
        double now_s,
        double log_now_s,
        const TransitionFn& transition,
        const NotifyFn& notify_fn);

private:
    struct SavedSpawnBatch {
        bool active = false;
        int requested = 0;
        int resolved = 0;
        int spawned = 0;
        bool hit_entity_limit = false;
        bool hit_slot_cap = false;
    };

    struct PendingPartRestore {
        int slot_index = -1;
        EntityRef vehicle;
        std::vector<uint32_t> saved_parts;
        int wait_frames = 4;
        bool applied = false;
        int removed = 0;
        int added = 0;
        bool truncated = false;
    };

    void finalize_batch_if_done(double now_s, const NotifyFn& notify_fn);

    INativeAdapter& adapter_;
    Diagnostics& diag_;
    ConvoyConfig& config_;
    SpawnManager& spawner_;
    DrivingController& driving_;
    SavedSpawnBatch batch_{};
    std::unordered_map<int, SavedCarRecord> batch_car_by_slot_;
    std::vector<PendingPartRestore> pending_part_restores_;
};

} // namespace convoy
