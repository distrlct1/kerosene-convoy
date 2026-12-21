#pragma once

#include "convoy_types.h"
#include "diagnostics.h"

#include <cstdint>
#include <vector>

struct KeroseneApiV1;

namespace convoy {

enum class SpawnPollStatus : int {
    Pending = 0,
    Ready = 1,
    Failed = 2,
};

// Runtime constants pending Phase 1 live tracing on GTA VI v1.0.2.1 (docs/NATIVE_FINDINGS_1021.md).
// Centralized here so live trace results can be patched in one place without touching FSM logic.
struct Phase1Constants {
    // [PENDING PHASE 1 LIVE TRACE] TASK_VEHICLE_ESCORT p3 mode values
    int escort_mode_behind = -1;
    int escort_mode_ahead  = 0;
    int escort_mode_left   = 1;
    int escort_mode_right  = 2;

    // [PENDING PHASE 1 LIVE TRACE] TASK_VEHICLE_FOLLOW p6 trailing BOOL
    bool follow_trailing_bool = false;

    // [PENDING PHASE 1 LIVE TRACE] SET_VEHICLE_LIGHTS p1 values
    int lights_auto      = 0;
    int lights_off       = 1;
    int lights_on        = 2;
    int lights_high_beam = 3;

    // [PENDING PHASE 1 LIVE TRACE] Seat indices
    int seat_driver      = -1;
    int seat_front_pass  = 0;
    int seat_rear_left   = 1;
    int seat_rear_right  = 2;

    // [VERIFIED] Kerosene 0.14.0+ autodrive.cpp (D-E-N-U #229): GPS route flag for TASK_VEHICLE_DRIVE_WANDER
    uint32_t gps_route_wander_flag = 0x4000000u;
};

struct PlayerSnapshot {
    bool valid = false;
    bool alive = false;
    EntityRef ped;
    EntityRef vehicle;
    bool in_vehicle = false;
    bool is_driver = false;
    Vec3 position;
    float heading_rad = 0.0f;
    float speed_mps = 0.0f;
    ModelKey vehicle_model = 0;
    bool has_waypoint = false;
    Vec3 waypoint_pos;
};

// Abstract adapter isolating all GTA VI / ViceHook / Kerosene native interactions from pure FSM logic.
class INativeAdapter {
public:
    virtual ~INativeAdapter() = default;

    // Player & world queries
    virtual PlayerSnapshot query_player() = 0;
    virtual bool entity_exists(const EntityRef& e) = 0;
    virtual bool entity_is_dead(const EntityRef& e) = 0;
    virtual Vec3 get_entity_coords(const EntityRef& e) = 0;
    virtual float get_entity_heading_rad(const EntityRef& e) = 0;
    virtual float get_entity_speed_mps(const EntityRef& e) = 0;
    virtual ModelKey get_entity_model(const EntityRef& e) = 0;
    virtual EntityRef get_vehicle_ped_is_in(const EntityRef& ped) = 0;
    virtual EntityRef get_ped_in_seat(const EntityRef& veh, int seat_index) = 0;
    virtual bool is_vehicle_seat_free(const EntityRef& veh, int seat_index) = 0;
    virtual bool is_vehicle_driveable(const EntityRef& veh) = 0;
    virtual bool find_safe_ground_near(const Vec3& near_pos, float max_radius_m, Vec3& out_pos, float& out_heading_rad) = 0;
    virtual bool get_aimed_entity(EntityRef& out_target) = 0;
    virtual bool is_story_lead(const EntityRef& ped) = 0;
    virtual bool is_protected_npc(const EntityRef& ped) = 0;
    virtual std::vector<EntityRef> find_hostile_threats(const Vec3& center, float radius_m) = 0;

    // Async entity spawning (Kerosene post_job worker or ViceHook script fiber)
    virtual uint64_t spawn_vehicle_begin(ModelKey key, const Vec3& pos, float heading_rad) = 0;
    virtual uint64_t spawn_ped_begin(ModelKey key, const Vec3& pos, float heading_rad) = 0;
    virtual SpawnPollStatus spawn_poll(uint64_t handle, EntityRef& out_entity) = 0;
    virtual void spawn_cancel(uint64_t handle) = 0;
    virtual void delete_entity(const EntityRef& e) = 0;
    virtual ModelKey resolve_model_key(const char* name) = 0;

    // Placement & movement
    virtual void set_entity_coords_heading(const EntityRef& e, const Vec3& pos, float heading_rad) = 0;
    virtual void set_entity_velocity_zero(const EntityRef& e) = 0;
    virtual void set_vehicle_on_ground(const EntityRef& veh) = 0;
    virtual void task_enter_vehicle(const EntityRef& ped, const EntityRef& veh, int seat_index, float speed) = 0;
    virtual void task_leave_vehicle(const EntityRef& ped, const EntityRef& veh) = 0;
    virtual void task_warp_into_vehicle(const EntityRef& ped, const EntityRef& veh, int seat_index) = 0;
    virtual void task_vehicle_escort(const EntityRef& driver, const EntityRef& veh, const EntityRef& target_veh,
                                     int mode, float speed_mps, uint32_t driving_style, float min_distance_m) = 0;
    virtual void task_vehicle_follow(const EntityRef& driver, const EntityRef& veh, const EntityRef& target_ent,
                                     float speed_mps, uint32_t driving_style, int min_distance_m) = 0;
    virtual void task_vehicle_drive_to_coord(const EntityRef& driver, const EntityRef& veh, const Vec3& dest,
                                             float speed_mps, uint32_t driving_style, float stop_radius_m) = 0;
    virtual void task_vehicle_chase(const EntityRef& driver, const EntityRef& target_ent) = 0;
    virtual void task_vehicle_reverse_nudge(const EntityRef& driver, const EntityRef& veh) = 0;
    virtual void task_follow_ped_offset(const EntityRef& ped, const EntityRef& leader, const Vec3& offset,
                                        float move_speed, float stop_dist_m) = 0;
    virtual void task_guard_position(const EntityRef& ped, float radius_m, float heading_rad) = 0;
    virtual void clear_ped_tasks(const EntityRef& ped) = 0;

    // Driving parameters & vehicle state
    virtual void set_drive_cruise_speed(const EntityRef& ped, float speed_mps) = 0;
    virtual void set_driver_ability(const EntityRef& ped, float ability) = 0;
    virtual void set_driver_aggressiveness(const EntityRef& ped, float aggressiveness) = 0;
    virtual void set_vehicle_limit_speed_inactive(const EntityRef& veh, bool limit) = 0;
    virtual void set_vehicle_lights(const EntityRef& veh, LightsMode mode) = 0;
    virtual void set_vehicle_siren(const EntityRef& veh, bool on, bool muted) = 0;
    virtual void set_vehicle_tyres_can_burst(const EntityRef& veh, bool can_burst) = 0;

    // Combat, weapons, relationships
    virtual void setup_ally_relationships(const EntityRef& ped, bool friendly_fire) = 0;
    virtual void set_ped_combat_stats(const EntityRef& ped, float accuracy_0_100, float range_m) = 0;
    virtual void give_and_select_weapon(const EntityRef& ped, ModelKey weapon_key, bool holstered) = 0;
    virtual void set_ped_holstered(const EntityRef& ped, bool holstered) = 0;
    virtual void task_combat_ped(const EntityRef& ped, const EntityRef& target) = 0;
    virtual void task_driveby_target(const EntityRef& ped, const EntityRef& target) = 0;

    // Durability & state hygiene (must cleanly revert on disable/dismiss/unload!)
    virtual float get_entity_health_ratio(const EntityRef& e) = 0;
    virtual void set_ped_godmode(const EntityRef& ped, bool on) = 0;
    virtual void set_ped_health_mult(const EntityRef& ped, float mult) = 0;
    virtual void set_ped_no_knockoff(const EntityRef& ped, bool no_knockoff) = 0;
    virtual void set_vehicle_indestructible(const EntityRef& veh, bool on) = 0;
    virtual void auto_repair_if_damaged(const EntityRef& veh) = 0;
    virtual void set_vehicle_top_speed_modifier(const EntityRef& veh, float modifier) = 0;
    virtual void revert_all_hygiene() = 0;

    // Map markers & audio cues
    virtual int add_entity_blip(const EntityRef& e, uint32_t style_colour) = 0;
    virtual void remove_blip(int blip_id) = 0;
    virtual void play_radio_cue(const Vec3& pos, float volume) = 0;

    virtual Phase1Constants& constants() noexcept = 0;
};

#ifdef CONVOY_WITH_VICEHOOK
// Live adapter backed by Kerosene Addon API 1.3 + ViceHook SDK 0.28.1 (natives.h).
class ViceHookNativeAdapter final : public INativeAdapter {
public:
    ViceHookNativeAdapter(const KeroseneApiV1* api, Diagnostics& diag);
    ~ViceHookNativeAdapter() override;

    PlayerSnapshot query_player() override;
    bool entity_exists(const EntityRef& e) override;
    bool entity_is_dead(const EntityRef& e) override;
    Vec3 get_entity_coords(const EntityRef& e) override;
    float get_entity_heading_rad(const EntityRef& e) override;
    float get_entity_speed_mps(const EntityRef& e) override;
    ModelKey get_entity_model(const EntityRef& e) override;
    EntityRef get_vehicle_ped_is_in(const EntityRef& ped) override;
    EntityRef get_ped_in_seat(const EntityRef& veh, int seat_index) override;
    bool is_vehicle_seat_free(const EntityRef& veh, int seat_index) override;
    bool is_vehicle_driveable(const EntityRef& veh) override;
    bool find_safe_ground_near(const Vec3& near_pos, float max_radius_m, Vec3& out_pos, float& out_heading_rad) override;
    bool get_aimed_entity(EntityRef& out_target) override;
    bool is_story_lead(const EntityRef& ped) override;
    bool is_protected_npc(const EntityRef& ped) override;
    std::vector<EntityRef> find_hostile_threats(const Vec3& center, float radius_m) override;

    uint64_t spawn_vehicle_begin(ModelKey key, const Vec3& pos, float heading_rad) override;
    uint64_t spawn_ped_begin(ModelKey key, const Vec3& pos, float heading_rad) override;
    SpawnPollStatus spawn_poll(uint64_t handle, EntityRef& out_entity) override;
    void spawn_cancel(uint64_t handle) override;
    void delete_entity(const EntityRef& e) override;
    ModelKey resolve_model_key(const char* name) override;

    void set_entity_coords_heading(const EntityRef& e, const Vec3& pos, float heading_rad) override;
    void set_entity_velocity_zero(const EntityRef& e) override;
    void set_vehicle_on_ground(const EntityRef& veh) override;
    void task_enter_vehicle(const EntityRef& ped, const EntityRef& veh, int seat_index, float speed) override;
    void task_leave_vehicle(const EntityRef& ped, const EntityRef& veh) override;
    void task_warp_into_vehicle(const EntityRef& ped, const EntityRef& veh, int seat_index) override;
    void task_vehicle_escort(const EntityRef& driver, const EntityRef& veh, const EntityRef& target_veh,
                             int mode, float speed_mps, uint32_t driving_style, float min_distance_m) override;
    void task_vehicle_follow(const EntityRef& driver, const EntityRef& veh, const EntityRef& target_ent,
                             float speed_mps, uint32_t driving_style, int min_distance_m) override;
    void task_vehicle_drive_to_coord(const EntityRef& driver, const EntityRef& veh, const Vec3& dest,
                                     float speed_mps, uint32_t driving_style, float stop_radius_m) override;
    void task_vehicle_chase(const EntityRef& driver, const EntityRef& target_ent) override;
    void task_vehicle_reverse_nudge(const EntityRef& driver, const EntityRef& veh) override;
    void task_follow_ped_offset(const EntityRef& ped, const EntityRef& leader, const Vec3& offset,
                                float move_speed, float stop_dist_m) override;
    void task_guard_position(const EntityRef& ped, float radius_m, float heading_rad) override;
    void clear_ped_tasks(const EntityRef& ped) override;

    void set_drive_cruise_speed(const EntityRef& ped, float speed_mps) override;
    void set_driver_ability(const EntityRef& ped, float ability) override;
    void set_driver_aggressiveness(const EntityRef& ped, float aggressiveness) override;
    void set_vehicle_limit_speed_inactive(const EntityRef& veh, bool limit) override;
    void set_vehicle_lights(const EntityRef& veh, LightsMode mode) override;
    void set_vehicle_siren(const EntityRef& veh, bool on, bool muted) override;
    void set_vehicle_tyres_can_burst(const EntityRef& veh, bool can_burst) override;

    void setup_ally_relationships(const EntityRef& ped, bool friendly_fire) override;
    void set_ped_combat_stats(const EntityRef& ped, float accuracy_0_100, float range_m) override;
    void give_and_select_weapon(const EntityRef& ped, ModelKey weapon_key, bool holstered) override;
    void set_ped_holstered(const EntityRef& ped, bool holstered) override;
    void task_combat_ped(const EntityRef& ped, const EntityRef& target) override;
    void task_driveby_target(const EntityRef& ped, const EntityRef& target) override;

    float get_entity_health_ratio(const EntityRef& e) override;
    void set_ped_godmode(const EntityRef& ped, bool on) override;
    void set_ped_health_mult(const EntityRef& ped, float mult) override;
    void set_ped_no_knockoff(const EntityRef& ped, bool no_knockoff) override;
    void set_vehicle_indestructible(const EntityRef& veh, bool on) override;
    void auto_repair_if_damaged(const EntityRef& veh) override;
    void set_vehicle_top_speed_modifier(const EntityRef& veh, float modifier) override;
    void revert_all_hygiene() override;

    int add_entity_blip(const EntityRef& e, uint32_t style_colour) override;
    void remove_blip(int blip_id) override;
    void play_radio_cue(const Vec3& pos, float volume) override;

    Phase1Constants& constants() noexcept override { return constants_; }

private:
    const KeroseneApiV1* api_;
    Diagnostics& diag_;
    Phase1Constants constants_;
    std::vector<EntityRef> modified_vehicles_;
    std::vector<EntityRef> modified_peds_;
    std::vector<int> active_blips_;
    uint64_t next_spawn_token_ = 1;

    struct PendingJobSpawn {
        uint64_t token = 0;
        volatile long state = 0; // 0 = pending, 1 = ready, 2 = failed
        volatile long canceled = 0;
        uint64_t entity_a = 0;
        uint64_t entity_b = 0;
    };
    std::vector<PendingJobSpawn*> pending_spawns_;

    void track_vehicle(const EntityRef& v);
    void track_ped(const EntityRef& p);
};
#endif

} // namespace convoy
