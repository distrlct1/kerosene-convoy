#pragma once

#include "convoy_types.h"

#include <array>
#include <cstdint>
#include <string>

namespace convoy {

enum class ActiveDriveKind : int {
    None = 0,
    CompanionChase,
    Escort,
    Follow,
    WaypointDrive,
    DriveToCoord,
    Chase,
};

struct ConvoyUnit {
    int slot_index = 0;
    UnitState state = UnitState::Unspawned;
    UnitState prev_state = UnitState::Unspawned;

    EntityRef vehicle;
    ModelKey vehicle_model = 0;
    std::string vehicle_label;
    std::string custom_name;
    std::string driver_label;
    bool vehicle_adopted = false;
    bool veh_indestructible_applied = false;
    bool veh_speed_mod_applied = false;
    bool veh_racing_applied = false;
    std::array<EntityRef, kMaxCrewPerSlot> crew{};
    std::array<bool, kMaxCrewPerSlot> crew_armed{};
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
    double last_auto_repair_s = -10.0;
    // Phase 5 v2/v3 per-unit combat & telemetry timers
    EntityRef last_engaged_threat;
    double threat_acquired_s = -10.0;
    double last_combat_task_s = -10.0;
    double last_chase_refresh_s = -10.0;
    double last_follow_combat_log_s = -100.0;
    double last_shoot_check_s = -100.0;
    int last_shooting_state = -1;
    bool fired_in_window = false;
    std::array<double, kMaxCrewPerSlot> crew_last_shoot_check_s = {-100.0, -100.0, -100.0, -100.0, -100.0, -100.0, -100.0, -100.0};
    std::array<int, kMaxCrewPerSlot> crew_last_shooting_state = {-1, -1, -1, -1, -1, -1, -1, -1};
    std::array<bool, kMaxCrewPerSlot> crew_fired_in_window{};
    std::array<bool, kMaxCrewPerSlot> crew_on_foot_style{};
    bool passenger_hold_logged = false;
    ActiveDriveKind active_drive_kind = ActiveDriveKind::None;
    EntityRef active_drive_target;
    uint32_t active_drive_style = 0;
    int active_drive_mode = -999;
    Vec3 active_waypoint_dest{};
    int active_waypoint_pace = 0;
    float last_sent_speed_mps = -1.0f;
    float last_sent_pursuit_dist_m = -1.0f;
    double last_speed_update_s = -10.0;
    bool driver_profile_dirty = true;
    bool pending_vehicle_spawn = false;
    int pending_crew_spawns = 0;
    bool catchup_vehicle_requested = false;
    bool is_holding_stay = false;
    bool standstill_pullup_active = false;
    int standstill_pullup_count = 0;
    double last_standstill_pullup_s = -100.0;
    Vec3 last_pullup_leader_pos{};

    // HUD telemetry
    float distance_to_leader_m = 0.0f;
    float health_ratio = 1.0f;
};

} // namespace convoy
