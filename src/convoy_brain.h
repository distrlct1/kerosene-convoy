#pragma once

#include "convoy_types.h"
#include "diagnostics.h"
#include "native_adapter.h"
#include "spawn_manager.h"

#include <array>
#include <cstdint>
#include <vector>

namespace convoy {

struct ConvoyUnit {
    int slot_index = 0;
    UnitState state = UnitState::Unspawned;
    UnitState prev_state = UnitState::Unspawned;

    EntityRef vehicle;
    std::array<EntityRef, kMaxCrewPerSlot> crew{};
    int crew_alive_count = 0;
    int blip_id = 0;

    bool posted = false;
    Vec3 post_pos;
    float post_heading_rad = 0.0f;
    float post_radius_m = 10.0f;

    // Stuck & fault tracking
    Vec3 last_progress_pos;
    double stuck_timer_s = 0.0;
    int stuck_attempts = 0;
    int consecutive_faults = 0;
    double next_respawn_at_s = 0.0;
    double last_task_refresh_s = -10.0;
    bool pending_vehicle_spawn = false;
    int pending_crew_spawns = 0;
    bool catchup_vehicle_requested = false;
    bool is_holding_stay = false;

    // HUD telemetry
    float distance_to_leader_m = 0.0f;
    float health_ratio = 1.0f;
};

// Core 14-state per-unit convoy FSM with round-robin task refresh scheduler (spec.md §7.1).
class ConvoyBrain {
public:
    ConvoyBrain(INativeAdapter& adapter, Diagnostics& diag, ConvoyConfig& config);

    void deploy_all(double now_s);
    void dismiss_all(double now_s);
    void reset_all(double now_s);
    void emergency_regroup(double now_s);

    // Contextual orders (§6.6)
    void cycle_formation();
    void cycle_roe();
    void order_stay_follow_toggle();
    void order_holster_toggle();
    void order_post_at_player();
    void order_takedown_aimed();

    // Deferred re-adopt safety (prevents save-load crash regression)
    void on_load_or_respawn(double now_s);

    // Main tick (called from Kerosene UI fiber; round-robin keeps per-frame cost < 2 ms)
    void tick(double dt_s, double now_s);

    const std::array<ConvoyUnit, kMaxEscortSlots>& units() const noexcept { return units_; }
    const ConvoyUnit& unit(int i) const noexcept { return units_[i]; }
    bool is_deployed() const noexcept { return deployed_; }
    int active_unit_count() const noexcept;
    int active_guard_count() const noexcept;

    uint64_t spawn_canceled_cleanups() const noexcept { return spawner_.canceled_cleanup_count(); }

private:
    void tick_unit(ConvoyUnit& u, const PlayerSnapshot& player, double dt_s, double now_s);
    void transition(ConvoyUnit& u, UnitState next, double now_s);
    void handle_spawn_result(const SpawnResult& res, double now_s);
    void refresh_vehicle_escort(ConvoyUnit& u, const PlayerSnapshot& player, double now_s);
    void refresh_follow_on_foot(ConvoyUnit& u, const PlayerSnapshot& player, double now_s);
    void refresh_combat(ConvoyUnit& u, const PlayerSnapshot& player, const EntityRef& threat, bool in_vehicle, double now_s);
    void apply_unit_hygiene(ConvoyUnit& u, bool enable);
    uint32_t resolve_driving_style() const noexcept;
    int resolve_escort_mode(int slot_index) const noexcept;
    ModelKey resolve_slot_vehicle_key(int slot_index, const PlayerSnapshot& player) const;
    ModelKey resolve_slot_ped_key(int slot_index, int crew_idx) const;
    void cleanup_unit_entities(ConvoyUnit& u);

    INativeAdapter& adapter_;
    Diagnostics& diag_;
    ConvoyConfig& config_;
    SpawnManager spawner_;
    std::array<ConvoyUnit, kMaxEscortSlots> units_{};
    bool deployed_ = false;
    int rr_cursor_ = 0;
    double stabilized_after_s_ = 0.0;
    EntityRef marked_target_;
    double last_save_or_load_s_ = -100.0;
};

} // namespace convoy
