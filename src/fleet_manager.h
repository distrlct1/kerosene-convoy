#pragma once

#include "convoy_unit.h"
#include "diagnostics.h"
#include "driving_controller.h"
#include "driving_trace.h"
#include "native_adapter.h"
#include "saved_fleet_store.h"
#include "spawn_manager.h"

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace convoy {

// Owns fleet slot lifecycle: deploy, dismiss, adopt, driver removal, spawn results, and hygiene.
class FleetManager {
public:
    using NotifyFn = std::function<void(const char*)>;
    using TransitionFn = std::function<void(ConvoyUnit&, UnitState, double)>;
    struct RegroupResult {
        int moved_count = 0;
        int total_active_count = 0;
        int found_count = 0;
        int replaced_count = 0;
        int fallback_count = 0;
        int skipped_delete_count = 0;
    };

    FleetManager(
        INativeAdapter& adapter,
        Diagnostics& diag,
        ConvoyConfig& config,
        SpawnManager& spawner,
        DrivingCallRecorder& trace,
        DrivingController& driving);

    void set_notify_callback(NotifyFn fn);
    void notify_user(const char* msg) const;

    void advance_clock(double now_s) noexcept {
        if (now_s > last_now_s_) last_now_s_ = now_s;
    }
    double last_now_s() const noexcept { return last_now_s_; }
    bool is_deployed() const noexcept { return deployed_; }

    void deploy_all(
        std::vector<ConvoyUnit>& units,
        double now_s,
        const TransitionFn& transition);

    void dismiss_all(
        std::vector<ConvoyUnit>& units,
        double now_s,
        const TransitionFn& transition);

    void reset_all(
        std::vector<ConvoyUnit>& units,
        double now_s,
        const TransitionFn& transition);

    TargetVehicleView inspect_target_vehicle(
        const std::vector<ConvoyUnit>& units,
        bool include_world_pos) const;

    AdoptResult adopt_closest_vehicle(
        std::vector<ConvoyUnit>& units,
        double now_s,
        const TransitionFn& transition,
        int* out_slot_index = nullptr,
        std::string* out_vehicle_label = nullptr);

    DriverStatus get_driver_status(
        const std::vector<ConvoyUnit>& units,
        int slot_index) const;

    bool remove_driver(
        std::vector<ConvoyUnit>& units,
        int slot_index,
        double now_s,
        const TransitionFn& transition);

    void handle_spawn_result(
        std::vector<ConvoyUnit>& units,
        const SpawnResult& res,
        double now_s,
        const TransitionFn& transition);

    void sync_live_config(std::vector<ConvoyUnit>& units);
    void apply_unit_hygiene(ConvoyUnit& u, bool enable);
    void cleanup_unit_entities(ConvoyUnit& u);

    bool capture_active_fleet(
        const std::vector<ConvoyUnit>& units,
        std::vector<SavedCarRecord>& out_cars) const;

    void spawn_saved_fleet(
        std::vector<ConvoyUnit>& units,
        const SavedFleetSlot& slot,
        bool replace_existing,
        double now_s,
        const TransitionFn& transition,
        const std::function<int(int)>& expand_slots_fn);

    void tick_part_restores();

    RegroupResult regroup_surviving_units_near(
        std::vector<ConvoyUnit>& units,
        const Vec3& anchor_hint,
        float fallback_heading_rad,
        float spacing_m = 7.5f);

    int active_unit_count(const std::vector<ConvoyUnit>& units) const noexcept;
    int active_guard_count(const std::vector<ConvoyUnit>& units) const noexcept;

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

    void finalize_batch_if_done();
    ModelKey resolve_slot_vehicle_key(int slot_index, const PlayerSnapshot& player) const;
    ModelKey resolve_slot_ped_key(int slot_index, int crew_idx) const;

    INativeAdapter& adapter_;
    Diagnostics& diag_;
    ConvoyConfig& config_;
    SpawnManager& spawner_;
    DrivingCallRecorder& trace_;
    DrivingController& driving_;
    bool deployed_ = false;
    double last_now_s_ = 0.0;
    NotifyFn notify_cb_;
    SavedSpawnBatch batch_{};
    std::unordered_map<int, SavedCarRecord> batch_car_by_slot_;
    std::vector<PendingPartRestore> pending_part_restores_;
};

} // namespace convoy
