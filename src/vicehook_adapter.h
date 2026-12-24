#pragma once

#ifdef CONVOY_WITH_VICEHOOK

#include "native_adapter.h"
#include "vehicle_catalog.h"
#include "vicehook_hygiene.h"
#include "vicehook_spawner.h"
#include "vicehook_world.h"

struct KeroseneApiV1;

namespace convoy {

// Live adapter backed by Kerosene Addon API 1.3 + ViceHook SDK 0.28.1 (natives.h).
class ViceHookNativeAdapter final : public INativeAdapter {
public:
    ViceHookNativeAdapter(const KeroseneApiV1* api, Diagnostics& diag);
    ~ViceHookNativeAdapter() override;

    void configure_vehicle_catalog(const std::string& addon_data_dir);

    PlayerSnapshot query_player() override;
    bool is_screen_faded_or_switching() const override;
    bool entity_exists(const EntityRef& e) override;
    bool entity_is_dead(const EntityRef& e) override;
    Vec3 get_entity_coords(const EntityRef& e) override;
    float get_entity_heading_rad(const EntityRef& e) override;
    float get_entity_speed_mps(const EntityRef& e) override;
    ModelKey get_entity_model(const EntityRef& e) override;
    EntityRef get_vehicle_ped_is_in(const EntityRef& ped) override;
    EntityRef get_ped_in_seat(const EntityRef& veh, int seat_index) override;
    bool is_vehicle_seat_free(const EntityRef& veh, int seat_index) override;
    int get_vehicle_max_passengers(const EntityRef& veh) override;
    int get_vehicle_model_seats(ModelKey key) override;
    bool is_vehicle_driveable(const EntityRef& veh) override;
    bool is_vehicle_locked(const EntityRef& veh) override;
    std::string get_vehicle_display_name(const EntityRef& veh, ModelKey key) override;
    bool get_vehicle_parts(const EntityRef& veh, std::vector<uint32_t>& out_parts, bool& out_truncated) override;
    bool add_vehicle_part(const EntityRef& veh, uint32_t part_id) override;
    bool remove_vehicle_part(const EntityRef& veh, uint32_t part_id) override;
    bool find_safe_ground_near(const Vec3& near_pos, float max_radius_m, Vec3& out_pos, float& out_heading_rad) override;
    bool get_ground_z_at(const Vec3& pos, float& out_z) override;
    bool get_aimed_entity(EntityRef& out_target) override;
    bool find_closest_vehicle(float max_dist_m, const std::vector<EntityRef>& exclude, EntityRef& out_vehicle) override;
    std::vector<ParkedSpotCandidate> find_parked_ambient_vehicles(
        const Vec3& center, float min_dist_m, float max_dist_m, const std::vector<EntityRef>& exclude) override;
    bool delete_ambient_vehicle(const EntityRef& vehicle) override;
    bool is_story_lead(const EntityRef& ped) override;
    bool is_protected_npc(const EntityRef& ped) override;
    bool is_cop_ped(const EntityRef& ped) override;
    bool has_nearby_on_foot_duo_partner(
        const EntityRef& veh, const EntityRef& player_ped,
        const std::vector<EntityRef>& exclude_fleet, float radius_m) override;
    int get_player_wanted_level() override;
    std::vector<EntityRef> find_hostile_threats(const Vec3& center, float radius_m) override;
    std::vector<EntityRef> find_hostile_threats_excluding(
        const Vec3& center, float radius_m, const std::vector<EntityRef>& exclude) override;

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
    void task_leave_any_vehicle(const EntityRef& ped, int p1, int flags) override;
    void task_warp_into_vehicle(const EntityRef& ped, const EntityRef& veh, int seat_index) override;
    void task_vehicle_escort(const EntityRef& driver, const EntityRef& veh, const EntityRef& target_veh,
                             int mode, float speed_mps, uint32_t driving_style, float min_distance_m) override;
    void task_vehicle_follow(const EntityRef& driver, const EntityRef& veh, const EntityRef& target_ent,
                             float speed_mps, uint32_t driving_style, int min_distance_m) override;
    void task_vehicle_drive_to_coord(const EntityRef& driver, const EntityRef& veh, const Vec3& dest,
                                     float speed_mps, uint32_t driving_style, float stop_radius_m) override;
    void task_vehicle_companion_follow(const EntityRef& driver, const EntityRef& veh, const EntityRef& target_ped,
                                       uint32_t chase_flags, float ideal_distance_m) override;
    void set_chase_ideal_pursuit_distance(const EntityRef& driver, float distance_m) override;
    void task_vehicle_drive_waypoint(const EntityRef& veh, int pace_mode, const Vec3& dest,
                                     float speed_mps, uint32_t driving_style) override;
    void task_vehicle_chase(const EntityRef& driver, const EntityRef& target_ent) override;
    void task_vehicle_reverse_nudge(const EntityRef& driver, const EntityRef& veh) override;
    void task_follow_ped_offset(const EntityRef& ped, const EntityRef& leader, const Vec3& offset,
                                float move_speed, float stop_dist_m) override;
    void task_guard_position(const EntityRef& ped, float radius_m, float heading_rad) override;
    void clear_ped_tasks(const EntityRef& ped) override;
    void clear_vehicle_tasks(const EntityRef& veh) override;

    void set_drive_cruise_speed(const EntityRef& ped, float speed_mps) override;
    void set_drive_task_max_cruise_speed(const EntityRef& ped, float speed_mps) override;
    int get_script_task_status(const EntityRef& ped, uint32_t task_hash) override;
    void set_driver_ability(const EntityRef& ped, float ability) override;
    void set_driver_aggressiveness(const EntityRef& ped, float aggressiveness) override;
    void set_vehicle_limit_speed_inactive(const EntityRef& veh, bool limit) override;
    void set_vehicle_lights(const EntityRef& veh, LightsMode mode) override;
    void set_vehicle_siren(const EntityRef& veh, bool on, bool muted) override;
    void set_vehicle_tyres_can_burst(const EntityRef& veh, bool can_burst) override;

    void setup_ally_relationships(const EntityRef& ped, bool friendly_fire) override;
    void set_ped_on_foot_combat_style(const EntityRef& ped, bool on_foot) override;
    void set_ped_combat_stats(const EntityRef& ped, float accuracy_0_100, float range_m) override;
    void give_and_select_weapon(const EntityRef& ped, ModelKey weapon_key, bool holstered,
                                int slot_index = -1, int crew_index = -1) override;
    void set_ped_holstered(const EntityRef& ped, bool holstered) override;
    void register_target(const EntityRef& ped, const EntityRef& target) override;
    void task_combat_ped(const EntityRef& ped, const EntityRef& target) override;
    void task_driveby_target(const EntityRef& ped, const EntityRef& target) override;
    void task_drive_by(const EntityRef& ped, const EntityRef& target, float range_m) override;
    bool is_ped_shooting(const EntityRef& ped) override;
    bool is_ped_doing_driveby(const EntityRef& ped) override;
    void set_ped_infinite_ammo_clip(const EntityRef& ped, bool infinite) override;
    void set_vehicle_influences_wanted_level(const EntityRef& veh, bool influences) override;

    float get_entity_health_ratio(const EntityRef& e) override;
    void set_ped_godmode(const EntityRef& ped, bool on) override;
    void set_ped_health_mult(const EntityRef& ped, float mult) override;
    void set_ped_no_knockoff(const EntityRef& ped, bool no_knockoff) override;
    void set_vehicle_indestructible(const EntityRef& veh, bool on) override;
    void auto_repair_if_damaged(const EntityRef& veh) override;
    void set_vehicle_top_speed_modifier(const EntityRef& veh, float modifier) override;
    void set_vehicle_is_racing(const EntityRef& veh, bool racing) override;
    void revert_all_hygiene() override;

    int add_entity_blip(const EntityRef& e, uint32_t style_colour) override;
    void remove_blip(int blip_id) override;
    void play_radio_cue(const Vec3& pos, float volume) override;

    Phase1Constants& constants() noexcept override { return constants_; }

private:
    Diagnostics& diag_;
    Phase1Constants constants_;
    VehicleCatalog catalog_;
    ViceHookSpawner spawner_;
    ViceHookHygiene hygiene_;
    ViceHookWorld world_;
};

} // namespace convoy

#endif // CONVOY_WITH_VICEHOOK
