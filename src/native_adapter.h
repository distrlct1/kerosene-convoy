#pragma once

#include "convoy_types.h"
#include "diagnostics.h"

#include <cstdint>
#include <string>
#include <vector>

namespace convoy {

enum class SpawnPollStatus : int {
    Pending = 0,
    Ready = 1,
    Failed = 2,
    LimitReached = 3,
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

    // [PENDING PHASE 1 LIVE TRACE] Script task hashes for GET_SCRIPT_TASK_STATUS (0 skips check until traced).
    uint32_t task_hash_vehicle_escort = 0u;
    uint32_t task_hash_vehicle_follow = 0u;
};

struct ParkedSpotCandidate {
    EntityRef vehicle;
    Vec3 position;
    float heading_rad = 0.0f;
};

// GTA VI v1.0.2.1 population filter for ambient parked cars (7 = mission, 8 = delivery/scene).
constexpr bool is_allowed_parked_pop_type(uint32_t pop) noexcept {
    return pop >= 1u && pop <= 6u;
}

// Maximum vertical delta (m) for same-level parked-car scan and lot clustering.
constexpr float kMaxSameLevelDeltaZM = 2.5f;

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
    virtual bool is_screen_faded_or_switching() const { return false; }
    virtual bool entity_exists(const EntityRef& e) = 0;
    virtual bool entity_is_dead(const EntityRef& e) = 0;
    virtual Vec3 get_entity_coords(const EntityRef& e) = 0;
    virtual float get_entity_heading_rad(const EntityRef& e) = 0;
    virtual float get_entity_speed_mps(const EntityRef& e) = 0;
    virtual ModelKey get_entity_model(const EntityRef& e) = 0;
    virtual EntityRef get_vehicle_ped_is_in(const EntityRef& ped) = 0;
    virtual EntityRef get_ped_in_seat(const EntityRef& veh, int seat_index) = 0;
    virtual bool is_vehicle_seat_free(const EntityRef& veh, int seat_index) = 0;
    virtual int get_vehicle_max_passengers(const EntityRef& veh) { (void)veh; return -1; }
    virtual int get_vehicle_model_seats(ModelKey key) { (void)key; return -1; }
    virtual bool is_vehicle_driveable(const EntityRef& veh) = 0;
    virtual bool is_vehicle_locked(const EntityRef& veh) = 0;
    virtual std::string get_vehicle_display_name(const EntityRef& veh, ModelKey key) = 0;
    // Script thread only: reads/modifies 32-bit ViceHook vehicle part IDs.
    virtual bool get_vehicle_parts(const EntityRef& veh, std::vector<uint32_t>& out_parts, bool& out_truncated) = 0;
    virtual bool add_vehicle_part(const EntityRef& veh, uint32_t part_id) = 0;
    virtual bool remove_vehicle_part(const EntityRef& veh, uint32_t part_id) = 0;
    virtual bool find_safe_ground_near(const Vec3& near_pos, float max_radius_m, Vec3& out_pos, float& out_heading_rad) = 0;
    virtual bool get_ground_z_at(const Vec3& pos, float& out_z) = 0;
    virtual bool get_aimed_entity(EntityRef& out_target) = 0;
    virtual bool find_closest_vehicle(float max_dist_m, const std::vector<EntityRef>& exclude, EntityRef& out_vehicle) = 0;
    virtual std::vector<ParkedSpotCandidate> find_parked_ambient_vehicles(
        const Vec3& center, float min_dist_m, float max_dist_m, const std::vector<EntityRef>& exclude) = 0;
    virtual bool delete_ambient_vehicle(const EntityRef& vehicle) = 0;
    virtual bool is_story_lead(const EntityRef& ped) = 0;
    virtual bool is_protected_npc(const EntityRef& ped) = 0;
    virtual bool is_cop_ped(const EntityRef& ped) { (void)ped; return false; }
    virtual bool has_nearby_on_foot_duo_partner(
        const EntityRef& veh, const EntityRef& player_ped,
        const std::vector<EntityRef>& exclude_fleet, float radius_m) {
        (void)veh; (void)player_ped; (void)exclude_fleet; (void)radius_m;
        return false;
    }
    virtual int get_player_wanted_level() { return 0; }
    virtual std::vector<EntityRef> find_hostile_threats(const Vec3& center, float radius_m) = 0;
    virtual std::vector<EntityRef> find_hostile_threats_excluding(
        const Vec3& center, float radius_m, const std::vector<EntityRef>& exclude) {
        (void)exclude;
        return find_hostile_threats(center, radius_m);
    }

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
    virtual void task_leave_any_vehicle(const EntityRef& ped, int p1, int flags) {
        (void)ped; (void)p1; (void)flags;
    }
    virtual void task_warp_into_vehicle(const EntityRef& ped, const EntityRef& veh, int seat_index) = 0;
    virtual void task_vehicle_escort(const EntityRef& driver, const EntityRef& veh, const EntityRef& target_veh,
                                     int mode, float speed_mps, uint32_t driving_style, float min_distance_m) = 0;
    virtual void task_vehicle_follow(const EntityRef& driver, const EntityRef& veh, const EntityRef& target_ent,
                                     float speed_mps, uint32_t driving_style, int min_distance_m) = 0;
    virtual void task_vehicle_drive_to_coord(const EntityRef& driver, const EntityRef& veh, const Vec3& dest,
                                             float speed_mps, uint32_t driving_style, float stop_radius_m) = 0;
    virtual void task_vehicle_companion_follow(const EntityRef& driver, const EntityRef& veh, const EntityRef& target_ped,
                                               uint32_t chase_flags, float ideal_distance_m) = 0;
    virtual void set_chase_ideal_pursuit_distance(const EntityRef& driver, float distance_m) = 0;
    virtual void task_vehicle_drive_waypoint(const EntityRef& veh, int pace_mode, const Vec3& dest,
                                             float speed_mps, uint32_t driving_style) = 0;
    virtual void task_vehicle_chase(const EntityRef& driver, const EntityRef& target_ent) = 0;
    virtual void task_vehicle_reverse_nudge(const EntityRef& driver, const EntityRef& veh) = 0;
    virtual void task_follow_ped_offset(const EntityRef& ped, const EntityRef& leader, const Vec3& offset,
                                        float move_speed, float stop_dist_m) = 0;
    virtual void task_guard_position(const EntityRef& ped, float radius_m, float heading_rad) = 0;
    virtual void clear_ped_tasks(const EntityRef& ped) = 0;
    virtual void clear_vehicle_tasks(const EntityRef& veh) = 0;

    // Driving parameters & vehicle state
    virtual void set_drive_cruise_speed(const EntityRef& ped, float speed_mps) = 0;
    virtual void set_drive_task_max_cruise_speed(const EntityRef& ped, float speed_mps) = 0;
    virtual int get_script_task_status(const EntityRef& ped, uint32_t task_hash) = 0;
    virtual void set_driver_ability(const EntityRef& ped, float ability) = 0;
    virtual void set_driver_aggressiveness(const EntityRef& ped, float aggressiveness) = 0;
    virtual void set_vehicle_limit_speed_inactive(const EntityRef& veh, bool limit) = 0;
    virtual void set_vehicle_lights(const EntityRef& veh, LightsMode mode) = 0;
    virtual void set_vehicle_siren(const EntityRef& veh, bool on, bool muted) = 0;
    virtual void set_vehicle_tyres_can_burst(const EntityRef& veh, bool can_burst) = 0;

    // Combat, weapons, relationships
    virtual void setup_ally_relationships(const EntityRef& ped, bool friendly_fire) = 0;
    virtual void set_ped_on_foot_combat_style(const EntityRef& ped, bool on_foot) {
        (void)ped;
        (void)on_foot;
    }
    virtual void set_ped_combat_stats(const EntityRef& ped, float accuracy_0_100, float range_m) = 0;
    virtual void give_and_select_weapon(const EntityRef& ped, ModelKey weapon_key, bool holstered,
                                        int slot_index = -1, int crew_index = -1) = 0;
    virtual void set_ped_holstered(const EntityRef& ped, bool holstered) = 0;
    virtual void register_target(const EntityRef& ped, const EntityRef& target) { (void)ped; (void)target; }
    virtual void task_combat_ped(const EntityRef& ped, const EntityRef& target) = 0;
    virtual void task_driveby_target(const EntityRef& ped, const EntityRef& target) = 0;
    virtual void task_drive_by(const EntityRef& ped, const EntityRef& target, float range_m) {
        (void)range_m;
        task_driveby_target(ped, target);
    }
    virtual bool is_ped_shooting(const EntityRef& ped) { (void)ped; return false; }
    virtual bool is_ped_doing_driveby(const EntityRef& ped) { (void)ped; return false; }
    virtual void set_ped_infinite_ammo_clip(const EntityRef& ped, bool infinite) {
        (void)ped;
        (void)infinite;
    }
    virtual void set_vehicle_influences_wanted_level(const EntityRef& veh, bool influences) {
        (void)veh;
        (void)influences;
    }

    // Durability & state hygiene (must cleanly revert on disable/dismiss/unload!)
    virtual float get_entity_health_ratio(const EntityRef& e) = 0;
    virtual void set_ped_godmode(const EntityRef& ped, bool on) = 0;
    virtual void set_ped_health_mult(const EntityRef& ped, float mult) = 0;
    virtual void set_ped_no_knockoff(const EntityRef& ped, bool no_knockoff) = 0;
    virtual void set_vehicle_indestructible(const EntityRef& veh, bool on) = 0;
    virtual void auto_repair_if_damaged(const EntityRef& veh) = 0;
    virtual void set_vehicle_top_speed_modifier(const EntityRef& veh, float modifier) = 0;
    virtual void set_vehicle_is_racing(const EntityRef& veh, bool racing) = 0;
    virtual void revert_all_hygiene() = 0;

    // Map markers & audio cues
    virtual int add_entity_blip(const EntityRef& e, uint32_t style_colour) = 0;
    virtual void remove_blip(int blip_id) = 0;
    virtual void play_radio_cue(const Vec3& pos, float volume) = 0;

    virtual Phase1Constants& constants() noexcept = 0;
};

} // namespace convoy
