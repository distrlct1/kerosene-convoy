#pragma once

#include "combat_controller.h"
#include "convoy_types.h"
#include "convoy_unit.h"
#include "diagnostics.h"
#include "driving_controller.h"
#include "driving_trace.h"
#include "fleet_manager.h"
#include "native_adapter.h"
#include "saved_fleet_store.h"
#include "spawn_manager.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace convoy {

// Core 14-state per-unit convoy FSM coordinator with round-robin tick scheduler (spec.md §7.1).
class ConvoyBrain {
public:
    ConvoyBrain(INativeAdapter& adapter, Diagnostics& diag, ConvoyConfig& config);

    void deploy_all(double now_s);
    void dismiss_all(double now_s);
    void reset_all(double now_s);
    void emergency_regroup(double now_s);
    std::string trigger_regroup_now();
    void notify_user(const char* msg) const { fleet_.notify_user(msg); }
    int fleet_capacity() const noexcept { return static_cast<int>(units_.size()); }
    int expand_fleet_slots(int add_count = kFleetExpandStep);
    TargetVehicleView inspect_target_vehicle(bool include_world_pos = false) const;
    AdoptResult adopt_closest_vehicle(double now_s, int* out_slot_index = nullptr, std::string* out_vehicle_label = nullptr);
    DriverStatus get_driver_status(int slot_index) const;
    bool remove_driver(int slot_index, double now_s);
    bool capture_active_fleet(std::vector<SavedCarRecord>& out_cars) const;
    void spawn_saved_fleet(const SavedFleetSlot& slot, bool replace_existing, double now_s);
    void set_fleet_hold(bool hold);
    void apply_follow_distance();
    bool is_fleet_holding() const noexcept { return fleet_holding_; }

    // Contextual orders (§6.6)
    FormationPreset cycle_formation();
    RoePosture cycle_roe();
    void order_stay_follow_toggle();
    void order_holster_toggle();
    void set_weapons_holstered(bool holstered);
    void rearm_active_crew();
    void order_post_at_player();
    void order_takedown_aimed();

    // Live config sync & user notifications
    using NotifyFn = std::function<void(const char*)>;
    void set_notify_callback(NotifyFn fn);
    void sync_live_config();
    void configure_trace(const std::string& path, bool enabled);
    void set_trace_enabled(bool enabled);
    bool is_trace_enabled() const noexcept { return trace_.enabled(); }
    const DrivingCallRecorder& trace_recorder() const noexcept { return trace_; }

    // Deferred re-adopt safety (prevents save-load crash regression)
    void on_load_or_respawn(double now_s);

    // Main tick (called from Kerosene UI fiber; round-robin keeps per-frame cost < 2 ms)
    void tick(double dt_s, double now_s);

    // Read-only state queries (used by ConvoyController & tests)
    const std::vector<ConvoyUnit>& units() const noexcept { return units_; }
    const ConvoyUnit& unit(int i) const noexcept { return units_[i]; }
    bool try_get_unit_marker_pos(int slot_index, Vec3& out_pos) const;
    ConvoyConfig& config() noexcept { return config_; }
    const ConvoyConfig& config() const noexcept { return config_; }
    bool is_deployed() const noexcept { return fleet_.is_deployed(); }
    int active_unit_count() const noexcept;
    int active_guard_count() const noexcept;
    const std::vector<int>& pack_order() const noexcept { return driving_.pack_order(); }
    double last_pack_swap_s() const noexcept { return driving_.last_pack_swap_s(); }
    TrafficMood traffic_mood() const noexcept { return driving_.traffic_mood(); }
    bool is_standstill_active() const noexcept { return driving_.is_standstill_active(); }

    uint64_t spawn_canceled_cleanups() const noexcept { return spawner_.canceled_cleanup_count(); }

private:
    void tick_unit(ConvoyUnit& u, const PlayerSnapshot& player, double dt_s, double now_s);
    void transition(ConvoyUnit& u, UnitState next, double now_s);
    bool execute_grouped_regroup(
        const PlayerSnapshot& player,
        double now_s,
        FleetManager::RegroupResult* out_result = nullptr);

    INativeAdapter& adapter_;
    Diagnostics& diag_;
    ConvoyConfig& config_;
    SpawnManager spawner_;
    DrivingCallRecorder trace_;
    DrivingController driving_;
    CombatController combat_;
    FleetManager fleet_;
    std::vector<ConvoyUnit> units_;
    int rr_cursor_ = 0;
    bool fleet_holding_ = false;
    bool player_down_stopped_ = false;
    bool player_down_had_active_units_ = false;
    bool respawn_parked_hold_ = false;
    bool fade_stopped_ = false;
    bool has_last_valid_player_pos_ = false;
    Vec3 last_valid_player_pos_{};
    bool has_pre_fade_pos_ = false;
    Vec3 pre_fade_pos_{};
    double post_fade_settle_after_s_ = 0.0;
    bool pending_fade_regroup_check_ = false;
    double last_now_s_ = 0.0;
    double stabilized_after_s_ = 0.0;
    double last_save_or_load_s_ = -100.0;
};

} // namespace convoy
