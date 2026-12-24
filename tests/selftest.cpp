// Offline selftest verifying math, config INI parsing, catalog caps,
// async spawn generation_id cancellation, and the 14-state convoy FSM.

#include "catalog_loader.h"
#include "convoy_brain.h"
#include "convoy_controller.h"
#include "convoy_math.h"
#include "convoy_types.h"
#include "diagnostics.h"
#include "driving_trace.h"
#include "file_io.h"
#include "native_adapter.h"
#include "preset_store.h"
#include "saved_fleet_store.h"
#include "spawn_manager.h"
#include "ui_strings.h"
#include "vehicle_catalog.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace {

int g_failures = 0;
int g_tests_run = 0;
int g_tests_passed = 0;
std::vector<std::string> g_failed_tests;

#define CHECK(cond, msg)                                                                   \
    do {                                                                                   \
        if (!(cond)) {                                                                     \
            std::fprintf(stderr, "[FAIL] %s:%d: %s\n", __FILE__, __LINE__, (msg));         \
            ++g_failures;                                                                  \
        }                                                                                  \
    } while (0)

void run_test(const char* name, void (*fn)()) {
    const int before = g_failures;
    ++g_tests_run;
    fn();
    if (g_failures == before) {
        ++g_tests_passed;
    } else {
        g_failed_tests.emplace_back(name);
    }
}

bool near(float a, float b, float eps = 1e-3f) {
    return std::fabs(a - b) <= eps;
}

class MockAdapter final : public convoy::INativeAdapter {
public:
    convoy::PlayerSnapshot player;
    convoy::Phase1Constants consts;
    std::vector<convoy::EntityRef> threats;
    convoy::EntityRef aimed;
    std::vector<convoy::EntityRef> nearby_vehicles;
    convoy::EntityRef story_lead;
    std::map<uint64_t, convoy::EntityRef> entity_veh;
    std::map<uint64_t, convoy::Vec3> entity_pos;
    std::map<uint64_t, float> entity_speed;
    std::map<uint64_t, bool> exists;
    std::map<uint64_t, bool> dead;
    std::map<uint64_t, float> top_speed_mod;
    std::map<uint64_t, bool> indestructible;
    std::map<uint64_t, bool> locked;
    std::map<uint64_t, bool> driveable;
    std::map<uint64_t, std::string> veh_names;
    std::vector<uint64_t> deleted_entities;
    int veh_mod_calls = 0;
    int spawn_ped_calls = 0;

    uint64_t next_ent = 100;
    uint64_t next_spawn_h = 1;
    struct Pending {
        int ticks_left = 1;
        convoy::EntityRef ent;
        bool fail = false;
        bool limit_reached = false;
    };
    std::map<uint64_t, Pending> pending;
    int veh_spawn_limit_after = -1; // >=0 triggers LimitReached after N vehicle spawns
    int veh_spawns_started = 0;
    std::map<uint64_t, std::vector<uint32_t>> vehicle_parts_by_id;
    std::vector<uint32_t> added_parts_log;
    std::vector<uint32_t> removed_parts_log;
    bool mock_parts_truncated = false;

    int deleted_count = 0;
    int escort_calls = 0;
    int companion_follow_calls = 0;
    int waypoint_drive_calls = 0;
    int clear_tasks_calls = 0;
    int clear_vehicle_tasks_calls = 0;
    int chase_ideal_dist_calls = 0;
    int follow_veh_calls = 0;
    int drive_to_coord_calls = 0;
    convoy::Vec3 last_drive_to_coord_dest{};
    float last_drive_to_coord_speed = 0.0f;
    uint32_t last_drive_to_coord_style = 0u;
    float last_drive_to_coord_stop_radius = 0.0f;
    int cruise_speed_calls = 0;
    int max_cruise_speed_calls = 0;
    int ability_calls = 0;
    int aggressiveness_calls = 0;
    int follow_ped_calls = 0;
    int reverse_nudges = 0;
    int warp_calls = 0;
    int set_velocity_zero_calls = 0;
    int set_vehicle_on_ground_calls = 0;
    bool override_safe_ground = false;
    convoy::Vec3 mock_safe_ground_pos{};
    float mock_safe_ground_heading_rad = 0.0f;
    bool override_ground_z = false;
    float mock_ground_z = 0.0f;
    std::map<uint64_t, float> entity_heading;
    std::vector<convoy::ParkedSpotCandidate> mock_parked_spots;
    std::map<uint64_t, bool> fail_delete_ambient_ids;
    std::vector<uint64_t> deleted_ambient_ids;
    int delete_ambient_attempts = 0;
    bool keep_exists_after_ambient_delete = false;
    bool mock_fading = false;
    int combat_calls = 0;
    int driveby_calls = 0;
    int drive_by_native_calls = 0;
    int register_target_calls = 0;
    int influences_wanted_calls = 0;
    int on_foot_combat_style_on = 0;
    int on_foot_combat_style_off = 0;
    int infinite_ammo_clip_calls = 0;
    bool last_infinite_ammo_clip = false;
    std::map<uint64_t, bool> mock_ped_shooting;
    std::map<uint64_t, bool> mock_ped_doing_driveby;
    std::map<uint64_t, int> mock_max_passengers;
    std::map<convoy::ModelKey, int> mock_model_seats;
    std::map<uint64_t, bool> mock_seat_free;
    bool mock_duo_partner_nearby = false;
    int leave_any_vehicle_calls = 0;
    convoy::EntityRef last_leave_any_ped;
    int warp_into_vehicle_calls = 0;
    int setup_ally_calls = 0;
    int arm_calls = 0;
    convoy::ModelKey last_armed_weapon = 0;
    std::map<int, convoy::ModelKey> last_armed_by_crew;
    bool last_armed_holstered = false;
    int holster_calls = 0;
    bool last_holstered_state = false;
    int mock_wanted_level = 0;
    bool spawn_next_ped_as_cop = false;
    std::map<uint64_t, bool> cop_peds;
    std::map<uint64_t, bool> protected_npcs;
    int revert_calls = 0;
    int auto_repair_calls = 0;
    int add_blip_calls = 0;
    int remove_blip_calls = 0;
    float last_follow_ped_speed = 0.0f;
    bool fail_next_spawns = false;
    std::map<uint64_t, convoy::EntityRef> last_escort_target_by_driver;
    std::map<uint64_t, convoy::EntityRef> last_follow_target_ped_by_driver;
    std::map<uint64_t, uint32_t> last_chase_flags_by_driver;
    std::map<uint64_t, float> last_chase_ideal_dist_by_driver;
    std::map<uint64_t, bool> vehicle_racing;
    uint32_t last_waypoint_style = 0;
    int last_waypoint_pace = 0;
    std::map<uint64_t, int> script_task_status_map;
    std::vector<std::string> call_log;

    convoy::PlayerSnapshot query_player() override { return player; }
    bool is_screen_faded_or_switching() const override { return mock_fading; }
    bool entity_exists(const convoy::EntityRef& e) override { return e.valid() && exists[e.a]; }
    bool entity_is_dead(const convoy::EntityRef& e) override { return !e.valid() || dead[e.a]; }
    convoy::Vec3 get_entity_coords(const convoy::EntityRef& e) override { return entity_pos[e.a]; }
    float get_entity_heading_rad(const convoy::EntityRef&) override { return 0.0f; }
    float get_entity_speed_mps(const convoy::EntityRef& e) override {
        auto it = entity_speed.find(e.a);
        return (it != entity_speed.end()) ? it->second : 10.0f;
    }
    convoy::ModelKey get_entity_model(const convoy::EntityRef&) override { return 0x1122334455667788ull; }
    convoy::EntityRef get_vehicle_ped_is_in(const convoy::EntityRef& ped) override { return entity_veh[ped.a]; }
    convoy::EntityRef get_ped_in_seat(const convoy::EntityRef&, int) override { return {}; }
    bool is_vehicle_seat_free(const convoy::EntityRef& veh, int) override {
        auto it = mock_seat_free.find(veh.a);
        return (it == mock_seat_free.end()) ? true : it->second;
    }
    int get_vehicle_max_passengers(const convoy::EntityRef& veh) override {
        auto it = mock_max_passengers.find(veh.a);
        return (it == mock_max_passengers.end()) ? -1 : it->second;
    }
    int get_vehicle_model_seats(convoy::ModelKey key) override {
        auto it = mock_model_seats.find(key);
        return (it == mock_model_seats.end()) ? -1 : it->second;
    }
    bool is_vehicle_driveable(const convoy::EntityRef& veh) override {
        auto it = driveable.find(veh.a);
        return (it == driveable.end()) ? true : it->second;
    }
    bool is_vehicle_locked(const convoy::EntityRef& veh) override { return locked[veh.a]; }
    bool get_vehicle_parts(const convoy::EntityRef& veh, std::vector<uint32_t>& out_parts, bool& out_truncated) override {
        out_truncated = mock_parts_truncated;
        auto it = vehicle_parts_by_id.find(veh.a);
        out_parts = (it == vehicle_parts_by_id.end()) ? std::vector<uint32_t>{} : it->second;
        return true;
    }
    bool add_vehicle_part(const convoy::EntityRef& veh, uint32_t part_id) override {
        added_parts_log.push_back(part_id);
        auto& list = vehicle_parts_by_id[veh.a];
        if (std::find(list.begin(), list.end(), part_id) == list.end()) {
            list.push_back(part_id);
        }
        return true;
    }
    bool remove_vehicle_part(const convoy::EntityRef& veh, uint32_t part_id) override {
        removed_parts_log.push_back(part_id);
        auto& list = vehicle_parts_by_id[veh.a];
        list.erase(std::remove(list.begin(), list.end(), part_id), list.end());
        return true;
    }
    std::string get_vehicle_display_name(const convoy::EntityRef& veh, convoy::ModelKey key) override {
        auto it = veh_names.find(veh.a);
        if (it != veh_names.end()) return it->second;
        char buf[32];
        std::snprintf(buf, sizeof(buf), "Veh 0x%08X", static_cast<unsigned int>(key & 0xFFFFFFFFull));
        return std::string(buf);
    }
    bool find_safe_ground_near(const convoy::Vec3& p, float, convoy::Vec3& out, float& h) override {
        if (override_safe_ground) {
            out = mock_safe_ground_pos;
            h = mock_safe_ground_heading_rad;
            return true;
        }
        out = p;
        h = 0.0f;
        return true;
    }
    bool get_ground_z_at(const convoy::Vec3& p, float& out_z) override {
        if (override_ground_z) {
            out_z = mock_ground_z;
            return true;
        }
        out_z = p.z;
        return true;
    }
    bool get_aimed_entity(convoy::EntityRef& out) override { if (!aimed.valid()) return false; out = aimed; return true; }
    bool find_closest_vehicle(float max_dist_m, const std::vector<convoy::EntityRef>& exclude, convoy::EntityRef& out) override {
        float best_d = max_dist_m;
        convoy::EntityRef best{};
        for (const auto& v : nearby_vehicles) {
            if (!v.valid() || !exists[v.a] || dead[v.a]) continue;
            bool skip = false;
            for (const auto& ex : exclude) {
                if (ex == v) { skip = true; break; }
            }
            if (skip) continue;
            const float d = convoy::distance_3d(entity_pos[v.a], player.position);
            if (d <= best_d) {
                best_d = d;
                best = v;
            }
        }
        if (!best.valid()) return false;
        out = best;
        return true;
    }
    std::vector<convoy::ParkedSpotCandidate> find_parked_ambient_vehicles(
        const convoy::Vec3& center, float min_dist_m, float max_dist_m, const std::vector<convoy::EntityRef>& exclude) override {
        std::vector<convoy::ParkedSpotCandidate> out;
        for (const auto& s : mock_parked_spots) {
            if (!s.vehicle.valid()) continue;
            if (std::find(exclude.begin(), exclude.end(), s.vehicle) != exclude.end()) continue;
            const float d = convoy::distance_2d(s.position, center);
            if (d >= min_dist_m && d <= max_dist_m &&
                std::fabs(s.position.z - center.z) <= convoy::kMaxSameLevelDeltaZM) {
                out.push_back(s);
            }
        }
        return out;
    }
    bool delete_ambient_vehicle(const convoy::EntityRef& vehicle) override {
        if (!vehicle.valid()) return false;
        ++delete_ambient_attempts;
        if (fail_delete_ambient_ids[vehicle.a]) return false;
        deleted_ambient_ids.push_back(vehicle.a);
        if (!keep_exists_after_ambient_delete) {
            exists[vehicle.a] = false;
        }
        return true;
    }
    bool is_story_lead(const convoy::EntityRef& ped) override { return ped == story_lead || ped == player.ped; }
    bool is_protected_npc(const convoy::EntityRef& ped) override { return protected_npcs[ped.a]; }
    bool is_cop_ped(const convoy::EntityRef& ped) override { return cop_peds[ped.a]; }
    bool has_nearby_on_foot_duo_partner(
        const convoy::EntityRef&, const convoy::EntityRef&,
        const std::vector<convoy::EntityRef>&, float) override {
        return mock_duo_partner_nearby;
    }
    int get_player_wanted_level() override { return mock_wanted_level; }
    std::vector<convoy::EntityRef> find_hostile_threats(const convoy::Vec3&, float) override { return threats; }
    std::vector<convoy::EntityRef> find_hostile_threats_excluding(
        const convoy::Vec3&, float, const std::vector<convoy::EntityRef>& exclude) override {
        std::vector<convoy::EntityRef> out;
        for (const auto& t : threats) {
            if (!t.valid() || !exists[t.a] || dead[t.a]) continue;
            if (std::find(exclude.begin(), exclude.end(), t) != exclude.end()) continue;
            if (cop_peds[t.a] && mock_wanted_level <= 0) continue;
            out.push_back(t);
        }
        return out;
    }

    uint64_t spawn_vehicle_begin(convoy::ModelKey, const convoy::Vec3& pos, float) override {
        const uint64_t h = next_spawn_h++;
        convoy::EntityRef e{next_ent++, 0xABCD};
        const bool hit_limit = (veh_spawn_limit_after >= 0 && veh_spawns_started >= veh_spawn_limit_after);
        ++veh_spawns_started;
        pending[h] = Pending{2, e, fail_next_spawns, hit_limit};
        entity_pos[e.a] = pos;
        return h;
    }
    uint64_t spawn_ped_begin(convoy::ModelKey, const convoy::Vec3& pos, float) override {
        ++spawn_ped_calls;
        const uint64_t h = next_spawn_h++;
        convoy::EntityRef e{next_ent++, 0xBEEF};
        if (spawn_next_ped_as_cop) {
            cop_peds[e.a] = true;
            spawn_next_ped_as_cop = false;
        }
        pending[h] = Pending{2, e, fail_next_spawns, false};
        entity_pos[e.a] = pos;
        return h;
    }
    convoy::SpawnPollStatus spawn_poll(uint64_t handle, convoy::EntityRef& out) override {
        auto it = pending.find(handle);
        if (it == pending.end()) return convoy::SpawnPollStatus::Failed;
        if (it->second.limit_reached) {
            pending.erase(it);
            return convoy::SpawnPollStatus::LimitReached;
        }
        if (it->second.fail) {
            pending.erase(it);
            return convoy::SpawnPollStatus::Failed;
        }
        if (it->second.ticks_left-- > 0) return convoy::SpawnPollStatus::Pending;
        out = it->second.ent;
        exists[out.a] = true;
        pending.erase(it);
        return convoy::SpawnPollStatus::Ready;
    }
    void spawn_cancel(uint64_t handle) override { pending.erase(handle); }
    void delete_entity(const convoy::EntityRef& e) override {
        ++deleted_count;
        deleted_entities.push_back(e.a);
        exists[e.a] = false;
        call_log.emplace_back("delete_entity");
    }
    convoy::ModelKey resolve_model_key(const char*) override { return 0x6B13B6B43F959856ull; }

    void set_entity_coords_heading(const convoy::EntityRef& e, const convoy::Vec3& pos, float heading) override {
        ++warp_calls;
        entity_pos[e.a] = pos;
        entity_heading[e.a] = heading;
    }
    void set_entity_velocity_zero(const convoy::EntityRef&) override { ++set_velocity_zero_calls; }
    void set_vehicle_on_ground(const convoy::EntityRef&) override { ++set_vehicle_on_ground_calls; }
    void task_enter_vehicle(const convoy::EntityRef& ped, const convoy::EntityRef& veh, int, float) override {
        entity_veh[ped.a] = veh;
    }
    void task_leave_vehicle(const convoy::EntityRef& ped, const convoy::EntityRef&) override {
        entity_veh[ped.a] = {};
    }
    void task_leave_any_vehicle(const convoy::EntityRef& ped, int, int) override {
        ++leave_any_vehicle_calls;
        last_leave_any_ped = ped;
        entity_veh[ped.a] = {};
    }
    void task_warp_into_vehicle(const convoy::EntityRef& ped, const convoy::EntityRef& veh, int) override {
        ++warp_into_vehicle_calls;
        entity_veh[ped.a] = veh;
    }
    void task_vehicle_escort(const convoy::EntityRef& driver, const convoy::EntityRef&, const convoy::EntityRef& target_veh,
                             int, float, uint32_t, float) override {
        ++escort_calls;
        last_escort_target_by_driver[driver.a] = target_veh;
        call_log.emplace_back("task_vehicle_escort");
    }
    void task_vehicle_follow(const convoy::EntityRef&, const convoy::EntityRef&, const convoy::EntityRef&,
                             float, uint32_t, int) override { ++follow_veh_calls; }
    void task_vehicle_drive_to_coord(const convoy::EntityRef&, const convoy::EntityRef&, const convoy::Vec3& dest,
                                     float speed_mps, uint32_t driving_style, float stop_radius_m) override {
        ++drive_to_coord_calls;
        last_drive_to_coord_dest = dest;
        last_drive_to_coord_speed = speed_mps;
        last_drive_to_coord_style = driving_style;
        last_drive_to_coord_stop_radius = stop_radius_m;
        call_log.emplace_back("task_vehicle_drive_to_coord");
    }
    void task_vehicle_companion_follow(const convoy::EntityRef& driver, const convoy::EntityRef& veh, const convoy::EntityRef& target_ped,
                                       uint32_t chase_flags, float ideal_distance_m) override {
        ++companion_follow_calls;
        last_follow_target_ped_by_driver[driver.a] = target_ped;
        last_chase_flags_by_driver[driver.a] = chase_flags;
        if (ideal_distance_m > 0.0f) {
            last_chase_ideal_dist_by_driver[driver.a] = ideal_distance_m;
        }
        vehicle_racing[veh.a] = true;
        call_log.emplace_back("task_vehicle_companion_follow");
    }
    void set_chase_ideal_pursuit_distance(const convoy::EntityRef& driver, float distance_m) override {
        ++chase_ideal_dist_calls;
        last_chase_ideal_dist_by_driver[driver.a] = distance_m;
        call_log.emplace_back("set_chase_ideal_pursuit_distance");
    }
    void task_vehicle_drive_waypoint(const convoy::EntityRef&, int pace_mode, const convoy::Vec3&,
                                     float, uint32_t driving_style) override {
        ++waypoint_drive_calls;
        last_waypoint_pace = pace_mode;
        last_waypoint_style = driving_style;
        call_log.emplace_back("task_vehicle_drive_waypoint");
    }
    void task_vehicle_chase(const convoy::EntityRef&, const convoy::EntityRef&) override {}
    void task_vehicle_reverse_nudge(const convoy::EntityRef&, const convoy::EntityRef&) override { ++reverse_nudges; }
    void task_follow_ped_offset(const convoy::EntityRef&, const convoy::EntityRef&, const convoy::Vec3&,
                                float move_speed, float) override {
        ++follow_ped_calls;
        last_follow_ped_speed = move_speed;
    }
    void task_guard_position(const convoy::EntityRef&, float, float) override {}
    void clear_ped_tasks(const convoy::EntityRef&) override {
        ++clear_tasks_calls;
        call_log.emplace_back("clear_ped_tasks");
    }
    void clear_vehicle_tasks(const convoy::EntityRef&) override {
        ++clear_vehicle_tasks_calls;
        call_log.emplace_back("clear_vehicle_tasks");
    }

    void set_drive_cruise_speed(const convoy::EntityRef&, float) override {
        ++cruise_speed_calls;
        call_log.emplace_back("set_drive_cruise_speed");
    }
    void set_drive_task_max_cruise_speed(const convoy::EntityRef&, float) override {
        ++max_cruise_speed_calls;
        call_log.emplace_back("set_drive_task_max_cruise_speed");
    }
    int get_script_task_status(const convoy::EntityRef& ped, uint32_t) override {
        auto it = script_task_status_map.find(ped.a);
        return (it != script_task_status_map.end()) ? it->second : 1;
    }
    void set_driver_ability(const convoy::EntityRef&, float) override { ++ability_calls; }
    void set_driver_aggressiveness(const convoy::EntityRef&, float) override { ++aggressiveness_calls; }
    void set_vehicle_limit_speed_inactive(const convoy::EntityRef&, bool) override {}
    void set_vehicle_lights(const convoy::EntityRef&, convoy::LightsMode) override {}
    void set_vehicle_siren(const convoy::EntityRef&, bool, bool) override {}
    void set_vehicle_tyres_can_burst(const convoy::EntityRef&, bool) override {}

    void setup_ally_relationships(const convoy::EntityRef&, bool) override { ++setup_ally_calls; }
    void set_ped_on_foot_combat_style(const convoy::EntityRef&, bool on_foot) override {
        if (on_foot) ++on_foot_combat_style_on;
        else ++on_foot_combat_style_off;
    }
    void set_ped_combat_stats(const convoy::EntityRef&, float, float) override {}
    void give_and_select_weapon(const convoy::EntityRef&, convoy::ModelKey wk, bool holstered,
                                int = -1, int crew_index = -1) override {
        ++arm_calls;
        last_armed_weapon = wk;
        last_armed_holstered = holstered;
        if (crew_index >= 0) last_armed_by_crew[crew_index] = wk;
    }
    void set_ped_holstered(const convoy::EntityRef&, bool holstered) override {
        ++holster_calls;
        last_holstered_state = holstered;
    }
    void register_target(const convoy::EntityRef&, const convoy::EntityRef&) override { ++register_target_calls; }
    void task_combat_ped(const convoy::EntityRef&, const convoy::EntityRef&) override { ++combat_calls; }
    void task_driveby_target(const convoy::EntityRef&, const convoy::EntityRef&) override { ++driveby_calls; }
    void task_drive_by(const convoy::EntityRef&, const convoy::EntityRef&, float) override { ++drive_by_native_calls; }
    bool is_ped_shooting(const convoy::EntityRef& ped) override {
        auto it = mock_ped_shooting.find(ped.a);
        return it != mock_ped_shooting.end() && it->second;
    }
    bool is_ped_doing_driveby(const convoy::EntityRef& ped) override {
        auto it = mock_ped_doing_driveby.find(ped.a);
        return it != mock_ped_doing_driveby.end() && it->second;
    }
    void set_ped_infinite_ammo_clip(const convoy::EntityRef&, bool infinite) override {
        ++infinite_ammo_clip_calls;
        last_infinite_ammo_clip = infinite;
    }
    void set_vehicle_influences_wanted_level(const convoy::EntityRef&, bool on) override {
        if (on) ++influences_wanted_calls;
    }

    float get_entity_health_ratio(const convoy::EntityRef&) override { return 1.0f; }
    void set_ped_godmode(const convoy::EntityRef&, bool) override {}
    void set_ped_health_mult(const convoy::EntityRef&, float) override {}
    void set_ped_no_knockoff(const convoy::EntityRef&, bool) override {}
    void set_vehicle_indestructible(const convoy::EntityRef& veh, bool on) override { ++veh_mod_calls; indestructible[veh.a] = on; }
    void auto_repair_if_damaged(const convoy::EntityRef&) override { ++auto_repair_calls; }
    void set_vehicle_top_speed_modifier(const convoy::EntityRef& veh, float m) override { ++veh_mod_calls; top_speed_mod[veh.a] = m; }
    void set_vehicle_is_racing(const convoy::EntityRef& veh, bool racing) override {
        vehicle_racing[veh.a] = racing;
        call_log.emplace_back(racing ? "set_vehicle_is_racing_true" : "set_vehicle_is_racing_false");
    }
    void revert_all_hygiene() override {
        ++revert_calls;
        for (auto& kv : top_speed_mod) kv.second = 1.0f;
        for (auto& kv : indestructible) kv.second = false;
        for (auto& kv : vehicle_racing) kv.second = false;
    }

    int add_entity_blip(const convoy::EntityRef&, uint32_t) override { ++add_blip_calls; return add_blip_calls; }
    void remove_blip(int) override { ++remove_blip_calls; }
    void play_radio_cue(const convoy::Vec3&, float) override {}
    convoy::Phase1Constants& constants() noexcept override { return consts; }
};

void test_math() {
    using namespace convoy;
    CHECK(sizeof(EntityRef) == 16, "EntityRef must be 16 bytes");
    CHECK(near(normalize_rad(kTwoPi + 0.5f), 0.5f), "normalize_rad wraps > pi");
    CHECK(near(normalize_rad(-kTwoPi - 0.5f), -0.5f), "normalize_rad wraps < -pi");

    // Facing 0 rad -> ahead is (0, +1), right is (+1, 0)
    const Vec3 fwd0 = rotate_local_to_world_rad(Vec3{0.0f, 10.0f, 0.0f}, 0.0f);
    CHECK(near(fwd0.x, 0.0f) && near(fwd0.y, 10.0f), "heading 0 forward");

    // Facing +pi/2 rad -> ahead is (-1, 0)
    const Vec3 fwd90 = rotate_local_to_world_rad(Vec3{0.0f, 10.0f, 0.0f}, kPi * 0.5f);
    CHECK(near(fwd90.x, -10.0f) && near(fwd90.y, 0.0f), "heading +pi/2 forward");

    // Narrow collapse at low speed collapses DiamondBox flank to column (x == 0)
    const Vec3 collapsed = compute_formation_offset_rad(
        FormationPreset::DiamondBox, 2, 4, 10.0f, 0.0f, true, 1.0f, false);
    CHECK(near(collapsed.x, 0.0f), "narrow collapse centers lateral offset");

    // Speed match ramps up when lagging behind
    const float s_band = compute_speed_match_mps(20.0f, 4.0f, 25.0f, 55.0f, true);
    const float s_lag  = compute_speed_match_mps(20.0f, 40.0f, 25.0f, 55.0f, true);
    CHECK(near(s_band, 20.0f), "speed match holds leader speed in band");
    CHECK(s_lag > s_band && s_lag <= 55.0f, "speed match boosts when lagging");
}

void test_config_store() {
    using namespace convoy;
    NamedPreset p;
    p.id = "executive_escort";
    p.config.formation_preset = FormationPreset::DiamondBox;
    p.config.drive_style_raw_int = 12345;
    p.config.escort_vehicle_count = 2;
    p.config.slots[0].vehicle_key = 0xDEADBEEFCAFEBABEull;
    p.config.slots[0].plate_text = "CONVOY1";

    const std::string ini = serialize_presets_ini({p});
    std::vector<NamedPreset> parsed;
    CHECK(parse_presets_ini(ini, parsed), "parse_presets_ini succeeds");
    CHECK(parsed.size() == 1, "one preset parsed");
    if (!parsed.empty()) {
        CHECK(parsed[0].id == "executive_escort", "preset id matches");
        CHECK(parsed[0].config.formation_preset == FormationPreset::DiamondBox, "formation round-trips");
        CHECK(parsed[0].config.drive_style_raw_int == 12345, "raw style round-trips");
        CHECK(parsed[0].config.slots[0].vehicle_key == 0xDEADBEEFCAFEBABEull, "64-bit hex key round-trips");
        CHECK(parsed[0].config.slots[0].plate_text == "CONVOY1", "plate text round-trips");
    }

    // Guard posts round-trip in radians
    GuardPostConfig gp;
    gp.name = "safehouse_gate";
    gp.model_key = 0x6B13B6B43F959856ull;
    gp.position = Vec3{10.5f, -20.25f, 30.0f};
    gp.heading_rad = 1.57f;
    gp.radius_m = 12.0f;
    std::vector<GuardPostConfig> parsed_posts;
    CHECK(parse_posts_ini(serialize_posts_ini({gp}), parsed_posts), "parse_posts_ini succeeds");
    CHECK(parsed_posts.size() == 1 && near(parsed_posts[0].heading_rad, 1.57f), "post heading_rad round-trips");

    // Custom catalog enforces 2,000-entry cap per category
    std::string big_cat;
    for (int i = 0; i < 2050; ++i) {
        big_cat += "Escorts|veh_" + std::to_string(i) + "|0x1234\n";
    }
    std::vector<CustomCatalogEntry> entries;
    parse_custom_catalog_txt(big_cat, entries);
    CHECK(entries.size() == kMaxCustomEntries, "custom catalog capped at 2000 per category");

    // Atomic file write + read back
    const std::string tmp_path = "selftest_atomic.tmpcheck";
    CHECK(write_file_atomic(tmp_path, ini), "atomic write succeeds");
    std::string read_back;
    CHECK(read_file_text(tmp_path, read_back) && read_back == ini, "atomic write content matches");
    std::remove(tmp_path.c_str());
}

void test_spawn_cancellation() {
    MockAdapter adapter;
    convoy::SpawnManager sm(2, 12.0);
    sm.enqueue(0, -1, convoy::SpawnKind::Vehicle, 0x111, {0, 0, 0}, 0.0f, 0.0);

    // Dispatch on tick 1
    int callbacks = 0;
    sm.tick(adapter, 0.1, [&](const convoy::SpawnResult&) { ++callbacks; });
    CHECK(sm.pending_count() == 1, "spawn still pending after dispatch");

    // Cancel before status Ready arrives
    sm.bump_generation_and_cancel_all();

    // Advance until backend completes: canceled late-arriving entity must be deleted!
    for (int t = 0; t < 4; ++t) {
        sm.tick(adapter, 0.2 + t * 0.1, [&](const convoy::SpawnResult& r) {
            CHECK(r.canceled && !r.succeeded, "canceled spawn reports canceled");
            ++callbacks;
        });
    }
    CHECK(callbacks == 1, "completion callback fired once");
    CHECK(adapter.deleted_count == 1, "late-arriving entity immediately deleted");
    CHECK(sm.canceled_cleanup_count() == 1, "cleanup counter incremented");
}

void test_fsm_lifecycle_and_hygiene() {
    MockAdapter adapter;
    adapter.player.valid = true;
    adapter.player.alive = true;
    adapter.player.ped = {1, 0};
    adapter.player.vehicle = {2, 0};
    adapter.player.in_vehicle = true;
    adapter.player.is_driver = true;
    adapter.player.position = {0, 0, 0};
    adapter.player.speed_mps = 22.0f;
    adapter.story_lead = {999, 0};

    convoy::Diagnostics diag(32, 0.0);
    convoy::ConvoyConfig cfg;
    cfg.escort_vehicle_count = 1;
    cfg.slots[0].enabled = true;
    cfg.slots[0].crew_count = 2;
    cfg.veh_indestructible = true;
    cfg.veh_top_speed_mod = 1.6f;
    cfg.ped_sprint_dist_m = 8.0f;
    cfg.stuck_timeout_s = 2.0f;
    cfg.warp_enabled = true;
    cfg.warp_distance_m = 200.0f;
    cfg.roe_posture = convoy::RoePosture::Defensive;
    cfg.slots[0].crew_count = 2;

    convoy::ConvoyBrain brain(adapter, diag, cfg);
    double now = 0.0;
    brain.deploy_all(now);
    CHECK(brain.unit(0).state == convoy::UnitState::Spawning, "deploy enters Spawning");

    // Advance until spawned & boarded & escorting
    for (int i = 0; i < 20; ++i) {
        now += 0.25;
        brain.tick(0.25, now);
    }
    CHECK(brain.unit(0).state == convoy::UnitState::Escorting, "reaches Escorting");
    CHECK(adapter.companion_follow_calls > 0, "issued Clip A companion follow");
    const uint64_t veh_id = brain.unit(0).vehicle.a;
    CHECK(adapter.vehicle_racing[veh_id], "SET_VEHICLE_IS_RACING enabled in Clip A follow");
    CHECK(adapter.indestructible[veh_id], "indestructible applied");
    CHECK(near(adapter.top_speed_mod[veh_id], 1.6f), "top_speed_modifier applied");

    // Player exits vehicle -> FollowingOnFoot & >8 m sprint (and racing flag reverted)
    adapter.player.in_vehicle = false;
    adapter.player.position = {20.0f, 0.0f, 0.0f};
    for (int i = 0; i < 5; ++i) {
        now += 0.25;
        brain.tick(0.25, now);
    }
    CHECK(brain.unit(0).state == convoy::UnitState::FollowingOnFoot, "exits to FollowingOnFoot");
    CHECK(!adapter.vehicle_racing[veh_id], "SET_VEHICLE_IS_RACING reverted on player exit");
    CHECK(adapter.follow_ped_calls > 0 && adapter.last_follow_ped_speed >= 3.0f, "sprints when > 8 m away");

    // Story lead protection: aiming at Jason/Lucia must NOT trigger combat
    adapter.aimed = adapter.story_lead;
    brain.order_takedown_aimed();
    CHECK(adapter.combat_calls == 0, "story lead protected from takedown order");

    // Hostile threat triggers combat
    convoy::EntityRef hostile{555, 0};
    adapter.exists[555] = true;
    adapter.threats = {hostile};
    for (int i = 0; i < 4; ++i) {
        now += 0.25;
        brain.tick(0.25, now);
    }
    CHECK(brain.unit(0).state == convoy::UnitState::CombatOnFoot, "enters CombatOnFoot on threat");
    CHECK(adapter.combat_calls >= 2, "all guards engage threat");
    adapter.threats.clear();

    // Stuck recovery & warp back in vehicle
    adapter.player.in_vehicle = true;
    adapter.player.speed_mps = 15.0f;
    for (int i = 0; i < 14; ++i) {
        now += 0.5;
        brain.tick(0.5, now);
    }
    CHECK(adapter.reverse_nudges > 0, "stuck recovery triggered reverse nudge");

    // Emergency regroup -> CatchupWarp -> Escorting
    brain.emergency_regroup(now);
    now += 0.25;
    brain.tick(0.25, now);
    CHECK(adapter.warp_calls > 0, "emergency regroup warped unit");

    // Dismiss cleanly reverts all hygiene flags
    brain.dismiss_all(now);
    CHECK(brain.unit(0).state == convoy::UnitState::Unspawned, "dismiss returns to Unspawned");
    CHECK(adapter.revert_calls > 0, "dismiss reverted all hygiene");
    CHECK(!adapter.indestructible[veh_id], "indestructible reverted");
    CHECK(near(adapter.top_speed_mod[veh_id], 1.0f), "top_speed_modifier reverted to 1.0");
}

void test_fault_isolation() {
    MockAdapter adapter;
    adapter.player.valid = true;
    adapter.player.alive = true;
    adapter.player.ped = {1, 0};
    adapter.fail_next_spawns = true;

    convoy::Diagnostics diag(16, 0.0);
    convoy::ConvoyConfig cfg;
    cfg.escort_vehicle_count = 1;
    cfg.slots[0].enabled = true;
    cfg.slots[0].crew_count = 6; // Enough failures to hit fault threshold

    convoy::ConvoyBrain brain(adapter, diag, cfg);
    brain.deploy_all(0.0);
    for (int i = 0; i < 15; ++i) {
        brain.tick(0.1, i * 0.1);
    }
    CHECK(brain.unit(0).state == convoy::UnitState::Faulted, "repeated spawn failures isolate slot into Faulted");
}

void test_adopt_closest_vehicle() {
    MockAdapter adapter;
    adapter.player.valid = true;
    adapter.player.alive = true;
    adapter.player.ped = {1, 0};
    adapter.player.vehicle = {2, 0};
    adapter.player.in_vehicle = true;
    adapter.player.is_driver = true;
    adapter.player.position = {0.0f, 0.0f, 0.0f};

    convoy::Diagnostics diag(16, 0.0);
    convoy::ConvoyConfig cfg;
    cfg.escort_vehicle_count = 0;
    cfg.slots[0].crew_count = 2;
    cfg.slots[1].crew_count = 2;
    cfg.veh_indestructible = true;
    cfg.veh_top_speed_mod = 1.4f;

    convoy::ConvoyBrain brain(adapter, diag, cfg);
    int slot = -1;

    // No nearby vehicles
    CHECK(brain.adopt_closest_vehicle(0.0, &slot) == convoy::AdoptResult::NoVehicleInView,
          "adopt reports NoVehicleInView when empty");

    // Two nearby vehicles: 18 m and 8 m
    convoy::EntityRef far_veh{888, 0x5678};
    convoy::EntityRef close_veh{777, 0x1234};
    adapter.exists[777] = true;
    adapter.dead[777] = false;
    adapter.entity_pos[777] = {8.0f, 0.0f, 0.0f};
    adapter.exists[888] = true;
    adapter.dead[888] = false;
    adapter.entity_pos[888] = {18.0f, 0.0f, 0.0f};
    adapter.nearby_vehicles = {far_veh, close_veh};

    // 1st call adopts closest (8 m) into slot 0
    CHECK(brain.adopt_closest_vehicle(0.0, &slot) == convoy::AdoptResult::Adopted && slot == 0,
          "adopts closest vehicle (8 m) into slot 0");
    CHECK(brain.unit(0).vehicle == close_veh, "slot 0 owns closest vehicle");
    CHECK(brain.unit(0).state == convoy::UnitState::Spawning, "spawns crew for slot 0");

    // 2nd call excludes slot 0 and adopts next closest (18 m) into slot 1
    CHECK(brain.adopt_closest_vehicle(0.1, &slot) == convoy::AdoptResult::Adopted && slot == 1,
          "second call skips slot 0 and adopts 18 m vehicle into slot 1");
    CHECK(brain.unit(1).vehicle == far_veh, "slot 1 owns second closest vehicle");

    // Advance until crew boards -> Escorting
    double now = 0.0;
    for (int i = 0; i < 24; ++i) {
        now += 0.25;
        brain.tick(0.25, now);
    }
    CHECK(brain.unit(0).state == convoy::UnitState::Escorting, "slot 0 reaches Escorting");
    CHECK(brain.unit(1).state == convoy::UnitState::Escorting, "slot 1 reaches Escorting");
    CHECK(adapter.indestructible[777] && near(adapter.top_speed_mod[777], 1.4f), "hygiene applied to adopted vehicle");

    // Dismiss cleanly reverts hygiene
    brain.dismiss_all(now);
    CHECK(!adapter.indestructible[777] && near(adapter.top_speed_mod[777], 1.0f), "dismiss reverts adopted vehicle hygiene");
}

void test_fleet_stress() {
    using namespace convoy;
    MockAdapter adapter;
    adapter.player.valid = true;
    adapter.player.alive = true;
    adapter.player.ped = {1, 0};
    adapter.player.vehicle = {2, 0};
    adapter.player.in_vehicle = true;
    adapter.player.is_driver = true;
    adapter.player.position = {0.0f, 0.0f, 0.0f};

    Diagnostics diag(32, 0.0);
    ConvoyConfig cfg;
    cfg.escort_vehicle_count = 0;
    for (int i = 0; i < kDefaultFleetSlots; ++i) cfg.slots[i].crew_count = 1;
    ConvoyBrain brain(adapter, diag, cfg);

    char row[96] = {};

    // Scenario 1: Empty fleet render and navigation
    for (int i = 0; i < kDefaultFleetSlots; ++i) {
        CHECK(brain.get_driver_status(i) == DriverStatus::None, "empty slot driver status is None");
        format_fleet_slot_row(brain.unit(i).vehicle.valid(), brain.unit(i).vehicle_label,
                              brain.unit(i).driver_label, brain.get_driver_status(i), row, sizeof(row));
        CHECK(std::strcmp(row, "Empty") == 0, "empty slot renders as Empty");
    }

    // Scenario 2: Failed adopted driver auto-clears slot (car intact) and notifies user; subsequent adopts fill distinct slots
    double now = 0.0;
    std::vector<std::string> toasts;
    brain.set_notify_callback([&](const char* m) { toasts.emplace_back(m); });

    auto add_car = [&](uint64_t id, float dist, bool is_locked, const std::string& name = "") {
        EntityRef e{id, 0xAAAA};
        adapter.exists[id] = true;
        adapter.dead[id] = false;
        adapter.entity_pos[id] = {dist, 0.0f, 0.0f};
        adapter.locked[id] = is_locked;
        if (!name.empty()) adapter.veh_names[id] = name;
        adapter.nearby_vehicles.push_back(e);
        return e;
    };

    const EntityRef car0 = add_car(1001, 5.0f, false, "Sultan");
    const EntityRef car1 = add_car(1002, 10.0f, false, "Buffalo");
    const EntityRef car2 = add_car(1003, 15.0f, false, "Comet");

    int slot = -1;
    adapter.fail_next_spawns = true;
    adapter.deleted_entities.clear();
    CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted && slot == 0, "car0 -> slot 0");
    for (int i = 0; i < 6; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(brain.unit(0).state == UnitState::Unspawned, "failed adopted slot auto-clears to Unspawned");
    CHECK(!brain.unit(0).vehicle.valid(), "failed adopted slot releases vehicle handle");
    CHECK(adapter.exists[car0.a], "failed adopted vehicle NOT deleted");
    bool saw_clear_toast = false;
    for (const auto& t : toasts) {
        if (t == "Driver failed to spawn for Slot 1. Slot cleared.") saw_clear_toast = true;
    }
    CHECK(saw_clear_toast, "failed adopted slot notifies user");

    adapter.fail_next_spawns = false;
    const int spawns_before_car1 = adapter.spawn_ped_calls;
    CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted && slot == 0, "car0 retries cleanly in slot 0");
    CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted && slot == 1, "car1 -> slot 1 (distinct slot)");
    CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted && slot == 2, "car2 -> slot 2 (distinct slot)");
    for (int i = 0; i < 16; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(adapter.spawn_ped_calls == spawns_before_car1 + 3, "unlocked adopts invoke driver spawn path");
    CHECK(brain.unit(0).vehicle == car0 && brain.unit(1).vehicle == car1 && brain.unit(2).vehicle == car2, "slots 0, 1, 2 distinct");
    CHECK(brain.get_driver_status(1) == DriverStatus::Active, "slot 1 driver Active");

    // Scenario 3: Locked vehicle refusal (closest unlocked excluded; closest remaining is locked)
    const EntityRef locked_car = add_car(2001, 3.0f, true, "LockedCar");
    (void)locked_car;
    const int deletes_before = adapter.deleted_count;
    const int mods_before_lock = adapter.veh_mod_calls;
    const int spawns_before_lock = adapter.spawn_ped_calls;
    CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::VehicleLocked, "locked car refused");
    CHECK(slot == -1, "locked car assigns no slot");
    for (int i = 0; i < 4; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(adapter.spawn_ped_calls == spawns_before_lock, "locked car does NOT invoke driver spawn path");
    CHECK(adapter.deleted_count == deletes_before && adapter.veh_mod_calls == mods_before_lock, "locked car untouched");
    adapter.locked[2001] = false; // unlock for capacity test later

    // Scenario 4: Remove Driver deletes driver ped ONLY, leaves vehicle untouched
    const uint64_t drv1 = brain.unit(1).crew[0].a;
    adapter.deleted_entities.clear();
    const int mods_before_rm = adapter.veh_mod_calls;
    CHECK(brain.remove_driver(1, now), "remove_driver succeeds on slot 1");
    CHECK(adapter.veh_mod_calls == mods_before_rm, "remove_driver never modifies vehicle");
    bool drv_deleted = false, veh_deleted = false;
    for (uint64_t id : adapter.deleted_entities) {
        if (id == drv1) drv_deleted = true;
        if (id == car1.a) veh_deleted = true;
    }
    CHECK(drv_deleted, "driver ped deleted on remove_driver");
    CHECK(!veh_deleted, "vehicle entity NOT deleted on remove_driver");
    CHECK(!brain.unit(1).vehicle.valid() && brain.get_driver_status(1) == DriverStatus::None, "slot 1 cleared");

    // Scenario 5: Remove Driver idempotency (double remove, no crash)
    const int deletes_after_rm = adapter.deleted_count;
    CHECK(!brain.remove_driver(1, now), "second remove_driver returns false");
    CHECK(adapter.deleted_count == deletes_after_rm, "second remove_driver triggers zero deletes");

    // Scenario 6: Stale/dead driver handle & missing vehicle handle
    const uint64_t drv2 = brain.unit(2).crew[0].a;
    adapter.dead[drv2] = true;
    CHECK(brain.get_driver_status(2) == DriverStatus::Dead, "dead driver reports Dead");
    adapter.exists[drv2] = false;
    CHECK(brain.get_driver_status(2) == DriverStatus::Missing, "despawned driver reports Missing");
    adapter.exists[car2.a] = false;
    CHECK(brain.remove_driver(2, now), "remove_driver safely cleans stale/missing slot");
    CHECK(!brain.unit(2).vehicle.valid(), "stale slot cleared cleanly");

    // Scenario 7: Long vehicle/driver display names truncate safely
    const std::string long_v(80, 'V');
    const std::string long_d(80, 'D');
    ConvoyUnit long_u;
    long_u.vehicle = {9001, 0};
    long_u.vehicle_label = long_v;
    long_u.driver_label = long_d;
    format_fleet_slot_row(true, long_v, long_d, DriverStatus::Active, row, sizeof(row));
    CHECK(std::strlen(row) <= 45, "long fleet row truncated within safe width");
    CHECK(std::string(row).find("...") != std::string::npos, "truncation uses ellipsis");

    // Scenario 8: Full fleet capacity (default 5) refuses 6th assignment cleanly
    adapter.nearby_vehicles.clear();
    adapter.locked.clear();
    for (int i = 0; i < 6; ++i) {
        add_car(3000 + i, 5.0f + float(i) * 2.0f, false, "Car" + std::to_string(i));
    }
    int filled = 0;
    for (int i = 0; i < 5; ++i) {
        if (brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted) ++filled;
    }
    CHECK(filled == 4, "remaining 4 free slots filled (slot 0 kept car0)");
    CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::ConvoyFull, "6th car returns ConvoyFull");
}

void test_ui_cleanup_fixes() {
    using namespace convoy;
    MockAdapter adapter;
    adapter.player.valid = true;
    adapter.player.alive = true;
    adapter.player.ped = {1, 0};
    adapter.player.vehicle = {2, 0};
    adapter.player.in_vehicle = true;
    adapter.player.is_driver = true;
    adapter.player.position = {0.0f, 0.0f, 0.0f};

    Diagnostics diag(16, 0.0);
    ConvoyConfig cfg;
    cfg.escort_vehicle_count = 4;
    for (int i = 0; i < kDefaultFleetSlots; ++i) {
        cfg.slots[i].enabled = (i < 2); // Verify deploy_all ignores stale disabled flags for slots 2..3
        cfg.slots[i].crew_count = 1;
    }
    cfg.veh_indestructible = false;
    cfg.veh_top_speed_mod = 1.0f;
    cfg.hud_map_blips_enabled = true;

    ConvoyBrain brain(adapter, diag, cfg);
    double now = 0.0;

    // 1. deploy_all respects escort_vehicle_count = 4 even when slots[2..3].enabled were false
    brain.deploy_all(now);
    for (int i = 0; i < 30; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(brain.active_unit_count() == 4, "deploy_all spawns all 4 escort_vehicle_count slots");

    const uint64_t deployed_veh0 = brain.unit(0).vehicle.a;
    CHECK(adapter.exists[deployed_veh0], "deployed vehicle exists before dismiss");

    // 2. sync_live_config applies indestructible and toggles blips off/on
    const int removes_before = adapter.remove_blip_calls;
    const int adds_before = adapter.add_blip_calls;
    cfg.veh_indestructible = true;
    cfg.veh_top_speed_mod = 1.5f;
    cfg.hud_map_blips_enabled = false;
    brain.sync_live_config();
    CHECK(adapter.indestructible[deployed_veh0], "sync_live_config applies indestructible live");
    CHECK(near(adapter.top_speed_mod[deployed_veh0], 1.5f), "sync_live_config applies top speed live");
    CHECK(adapter.remove_blip_calls == removes_before + 4, "sync_live_config removes all active blips");
    cfg.hud_map_blips_enabled = true;
    brain.sync_live_config();
    CHECK(adapter.add_blip_calls == adds_before + 4, "sync_live_config re-adds blips when enabled");

    // 3. remove_driver reverts applied vehicle hygiene while keeping vehicle intact
    CHECK(brain.remove_driver(0, now), "remove_driver succeeds on modified slot 0");
    CHECK(!adapter.indestructible[deployed_veh0], "remove_driver reverts indestructible");
    CHECK(near(adapter.top_speed_mod[deployed_veh0], 1.0f), "remove_driver reverts top_speed_mod");
    CHECK(adapter.exists[deployed_veh0], "remove_driver leaves vehicle intact");

    // 4. dismiss_all deletes deployed vehicles but keeps adopted vehicles intact
    EntityRef adopted_car{5001, 0x1111};
    adapter.exists[5001] = true;
    adapter.dead[5001] = false;
    adapter.entity_pos[5001] = {4.0f, 0.0f, 0.0f};
    adapter.locked[5001] = false;
    adapter.nearby_vehicles = {adopted_car};
    int slot = -1;
    CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted, "adopted car assigned");
    for (int i = 0; i < 12; ++i) { now += 0.2; brain.tick(0.2, now); }

    const uint64_t deployed_veh1 = brain.unit(1).vehicle.a;
    brain.dismiss_all(now);
    CHECK(!adapter.exists[deployed_veh1], "dismiss_all deletes deployed vehicle");
    CHECK(adapter.exists[adopted_car.a], "dismiss_all leaves adopted vehicle intact");

    // 5. active_unit_count excludes Faulted slots
    adapter.fail_next_spawns = true;
    cfg.escort_vehicle_count = 1;
    cfg.slots[0].crew_count = 6;
    brain.deploy_all(now);
    for (int i = 0; i < 20; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(brain.unit(0).state == UnitState::Faulted, "deployed slot enters Faulted");
    CHECK(brain.active_unit_count() == 0, "active_unit_count excludes Faulted slot");
}

void test_clock_skew_spawn_regression() {
    using namespace convoy;
    MockAdapter adapter;
    adapter.player.valid = true;
    adapter.player.alive = true;
    adapter.player.ped = {1, 0};
    adapter.player.vehicle = {2, 0};
    adapter.player.in_vehicle = true;
    adapter.player.is_driver = true;
    adapter.player.position = {0.0f, 0.0f, 0.0f};

    EntityRef car{4001, 0xCAFE};
    adapter.exists[4001] = true;
    adapter.dead[4001] = false;
    adapter.entity_pos[4001] = {6.0f, 0.0f, 0.0f};
    adapter.locked[4001] = false;
    adapter.nearby_vehicles = {car};

    Diagnostics diag(16, 0.0);
    ConvoyConfig cfg;
    cfg.escort_vehicle_count = 0;
    cfg.slots[0].crew_count = 1;
    ConvoyBrain brain(adapter, diag, cfg);

    // Simulate 30 s elapsed since game load before user triggers Adopt Closest Vehicle.
    brain.tick(0.016, 30.0);
    int slot = -1;
    CHECK(brain.adopt_closest_vehicle(0.016, &slot) == AdoptResult::Adopted && slot == 0,
          "clock-skew adopt succeeds");

    double now = 30.0;
    for (int i = 0; i < 16; ++i) {
        now += 0.2;
        brain.tick(0.2, now);
    }
    CHECK(brain.spawn_canceled_cleanups() == 0, "driver spawn not timed out by clock skew");
    CHECK(brain.get_driver_status(0) == DriverStatus::Active, "driver active after clock-skew adopt");
    CHECK(brain.unit(0).state == UnitState::Escorting, "slot reaches Escorting after clock-skew adopt");
}

void test_driving_call_recorder() {
    using namespace convoy;
    const std::string trace_path = "build\\test_convoy_trace.log";
    std::remove(trace_path.c_str());

    MockAdapter adapter;
    adapter.player.valid = true;
    adapter.player.alive = true;
    adapter.player.ped = {1, 0};
    adapter.player.vehicle = {2, 0};
    adapter.player.in_vehicle = true;
    adapter.player.is_driver = true;
    adapter.player.position = {0.0f, 0.0f, 0.0f};
    adapter.player.speed_mps = 22.0f;

    Diagnostics diag(16, 0.0);
    ConvoyConfig cfg;
    cfg.escort_vehicle_count = 1;
    cfg.slots[0].crew_count = 1;
    cfg.trace_driving_calls = false;

    ConvoyBrain brain(adapter, diag, cfg);
    brain.configure_trace(trace_path, false);

    double now = 0.0;
    brain.deploy_all(now);
    for (int i = 0; i < 20; ++i) {
        now += 0.2;
        brain.tick(0.2, now);
    }
    CHECK(brain.unit(0).state == UnitState::Escorting, "recorder test unit reaches Escorting");
    CHECK(brain.trace_recorder().lines_written() == 0, "toggle OFF writes zero trace lines");
    {
        std::ifstream check_off(trace_path, std::ios::binary);
        CHECK(!check_off.good(), "toggle OFF does not create trace file");
    }

    // Enable trace: chase_follow_flags change triggers 1 dispatch + 1 heartbeat; repeated ticks stay throttled.
    brain.set_trace_enabled(true);
    cfg.chase_follow_flags = 0x00051B7Au;
    for (int i = 0; i < 5; ++i) {
        now += 0.1;
        brain.tick(0.1, now);
    }
    CHECK(brain.trace_recorder().lines_written() == 2, "identical ticks throttle to 1 dispatch + 1 heartbeat");

    // Parameter change writes immediately.
    cfg.chase_follow_flags = 0x00051B7Bu;
    now += 0.25;
    brain.tick(0.25, now);
    const uint64_t after_param_change = brain.trace_recorder().lines_written();
    CHECK(after_param_change == 3, "chase_follow_flags change writes immediately");

    // Advance past 1.0 s heartbeat interval to confirm 1 Hz heartbeat fires.
    now += 1.1;
    brain.tick(0.1, now);
    CHECK(brain.trace_recorder().lines_written() > after_param_change, "1 Hz heartbeat fires after 1 s");

    {
        std::ifstream in(trace_path, std::ios::binary);
        CHECK(in.good(), "trace file exists when enabled");
        std::ostringstream ss;
        ss << in.rdbuf();
        const std::string content = ss.str();
        CHECK(content.find("timestamp_ms | slot | func_or_native") != std::string::npos, "trace file includes header");
        CHECK(content.find("TASK_VEHICLE_CHASE") != std::string::npos, "trace file records TASK_VEHICLE_CHASE");
        CHECK(content.find("HEARTBEAT") != std::string::npos, "trace file records HEARTBEAT");
    }

    // Verify max_bytes rotation caps file size.
    DrivingCallRecorder capped(256, 1.0);
    capped.set_path(trace_path);
    capped.set_enabled(true);
    for (int i = 0; i < 10; ++i) {
        capped.record_call(double(i), 0, "TASK_VEHICLE_ESCORT", 2, 10.0f + float(i), 0xC0024u, 8.0f, 12.0f, "cap_test");
    }
    CHECK(capped.bytes_written() <= 256, "recorder rotation enforces max_bytes cap");

    // Verify INI round-trip preserves trace_driving_calls.
    NamedPreset p;
    p.id = "trace_test";
    p.config.trace_driving_calls = true;
    const std::string ini = serialize_presets_ini({p});
    std::vector<NamedPreset> parsed;
    CHECK(parse_presets_ini(ini, parsed) && parsed.size() == 1 && parsed[0].config.trace_driving_calls,
          "trace_driving_calls persists through INI round-trip");

    std::remove(trace_path.c_str());
}

void test_single_file_driving_ai() {
    using namespace convoy;
    MockAdapter adapter;
    adapter.player.valid = true;
    adapter.player.alive = true;
    adapter.player.ped = {1, 0};
    adapter.player.vehicle = {2, 0};
    adapter.player.in_vehicle = true;
    adapter.player.is_driver = true;
    adapter.player.position = {0.0f, 0.0f, 0.0f};
    adapter.player.speed_mps = 22.0f;

    Diagnostics diag(16, 0.0);
    ConvoyConfig cfg;
    cfg.escort_vehicle_count = 3;
    cfg.formation_preset = FormationPreset::ColumnTrail;
    cfg.acquire_car_dist_m = 55.0f;
    cfg.warp_enabled = false;
    for (int i = 0; i < 3; ++i) cfg.slots[i].crew_count = 1;

    ConvoyBrain brain(adapter, diag, cfg);
    double now = 0.0;
    brain.deploy_all(now);
    for (int i = 0; i < 40; ++i) {
        now += 0.2;
        brain.tick(0.2, now);
    }
    CHECK(brain.unit(0).state == UnitState::Escorting, "slot 0 Escorting");
    CHECK(brain.unit(1).state == UnitState::Escorting, "slot 1 Escorting");
    CHECK(brain.unit(2).state == UnitState::Escorting, "slot 2 Escorting");

    const EntityRef veh0 = brain.unit(0).vehicle;
    const EntityRef veh1 = brain.unit(1).vehicle;
    const EntityRef veh2 = brain.unit(2).vehicle;
    const EntityRef drv0 = brain.unit(0).crew[0];
    const EntityRef drv1 = brain.unit(1).crew[0];
    const EntityRef drv2 = brain.unit(2).crew[0];

    // 1. Clip A single-file driver-ped chain: slot 0 -> player.ped, slot 1 -> drv0, slot 2 -> drv1.
    CHECK(adapter.last_follow_target_ped_by_driver[drv0.a] == adapter.player.ped, "slot 0 targets player ped");
    CHECK(adapter.last_follow_target_ped_by_driver[drv1.a] == drv0, "slot 1 targets slot 0 driver ped");
    CHECK(adapter.last_follow_target_ped_by_driver[drv2.a] == drv1, "slot 2 targets slot 1 driver ped");
    CHECK(adapter.last_chase_flags_by_driver[drv0.a] == 0x00051B7Bu, "slot 0 uses captured 0x00051B7B chase flags");
    CHECK(adapter.vehicle_racing[veh0.a] && adapter.vehicle_racing[veh1.a] && adapter.vehicle_racing[veh2.a],
          "SET_VEHICLE_IS_RACING enabled on all 3 convoy vehicles");

    // 2. No per-tick re-dispatch or cruise-speed polling when state/target/flags are unchanged.
    const int chase_before_idle = adapter.companion_follow_calls;
    const int cruise_before_idle = adapter.cruise_speed_calls;
    for (int i = 0; i < 20; ++i) {
        now += 0.1;
        brain.tick(0.1, now);
    }
    CHECK(adapter.companion_follow_calls == chase_before_idle, "no repeated Clip A dispatch when unchanged");
    CHECK(adapter.cruise_speed_calls == cruise_before_idle, "no cruise-speed polling during Clip A chase");

    // 3. Removing middle slot 1 reverts racing flag (car intact) and re-links slot 2 -> drv0;
    //    removing slot 0 reverts racing flag and re-links slot 2 -> player.ped.
    CHECK(brain.remove_driver(1, now), "remove slot 1 succeeds");
    CHECK(!adapter.vehicle_racing[veh1.a] && adapter.exists[veh1.a], "remove_driver reverts racing flag without deleting vehicle");
    CHECK(adapter.last_follow_target_ped_by_driver[drv2.a] == drv0, "slot 2 re-links to slot 0 driver ped");
    CHECK(brain.remove_driver(0, now), "remove slot 0 succeeds");
    CHECK(!adapter.vehicle_racing[veh0.a] && adapter.exists[veh0.a], "remove_driver reverts slot 0 racing flag");
    CHECK(adapter.last_follow_target_ped_by_driver[drv2.a] == adapter.player.ped, "slot 2 falls back to player ped");

    // 4. On-foot safety guard: player exits vehicle -> stops chase and reverts racing flag.
    const int clears_before_exit = adapter.clear_tasks_calls;
    adapter.player.in_vehicle = false;
    for (int i = 0; i < 3; ++i) {
        now += 0.1;
        brain.tick(0.1, now);
    }
    CHECK(brain.unit(2).state == UnitState::FollowingOnFoot, "slot 2 exits to FollowingOnFoot when player exits");
    CHECK(!adapter.vehicle_racing[veh2.a], "slot 2 reverts racing flag on player exit");
    CHECK(adapter.clear_tasks_calls > clears_before_exit, "slot 2 clears chase task on player exit");

    // 5. Clip B Chauffeur waypoint drive: single-dispatch, 0x00110003 style, pace 2->3 on RushedChase.
    brain.dismiss_all(now);
    cfg.escort_vehicle_count = 1;
    cfg.chauffeur_enabled = true;
    cfg.drive_style_preset = DriveStylePreset::EscortTactical;
    adapter.player.in_vehicle = true;
    adapter.player.is_driver = false;
    adapter.player.has_waypoint = true;
    adapter.player.waypoint_pos = {200.0f, 300.0f, 10.0f};
    adapter.waypoint_drive_calls = 0;
    brain.deploy_all(now);
    for (int i = 0; i < 12; ++i) {
        now += 0.2;
        brain.tick(0.2, now);
    }
    CHECK(brain.unit(0).state == UnitState::Chauffeur, "redeployed slot 0 enters Chauffeur");
    const int wp_after_first = adapter.waypoint_drive_calls;
    CHECK(wp_after_first == 1, "Chauffeur dispatches Clip B waypoint once");
    CHECK(adapter.last_waypoint_style == 0x00110003u && adapter.last_waypoint_pace == 2,
          "Chauffeur uses 0x00110003 style and pace_mode=2");
    cfg.drive_style_preset = DriveStylePreset::RushedChase;
    for (int i = 0; i < 10; ++i) {
        now += 0.2;
        brain.tick(0.2, now);
    }
    CHECK(adapter.waypoint_drive_calls == wp_after_first + 1 && adapter.last_waypoint_pace == 3,
          "RushedChase switches Chauffeur once to pace_mode=3");

    // 6. INI round-trip for driving_style (0x00110003), chase_follow_flags, min_distance_m, and aggressiveness.
    NamedPreset p;
    p.id = "drive_ai";
    p.config.driving_style = 0x00110003u;
    p.config.chase_follow_flags = 0x00051B7Bu;
    p.config.min_distance_m = 12.5f;
    p.config.driver_aggressiveness = 0.85f;
    std::vector<NamedPreset> parsed;
    CHECK(parse_presets_ini(serialize_presets_ini({p}), parsed) && parsed.size() == 1, "INI round-trip parses");
    CHECK(parsed[0].config.driving_style == 0x00110003u, "driving_style 0x00110003 round-trips");
    CHECK(parsed[0].config.chase_follow_flags == 0x00051B7Bu, "chase_follow_flags round-trips");
    CHECK(near(parsed[0].config.min_distance_m, 12.5f), "min_distance_m round-trips");
    CHECK(near(parsed[0].config.driver_aggressiveness, 0.85f), "driver_aggressiveness round-trips");

    const std::string clamp_ini =
        "[preset.dec]\n"
        "driving_style=256\n"
        "driver_aggressiveness=1.5\n"
        "[preset.low]\n"
        "driver_aggressiveness=-0.2\n";
    CHECK(parse_presets_ini(clamp_ini, parsed) && parsed.size() == 2, "decimal & clamp INI parses");
    CHECK(parsed[0].config.driving_style == 256u, "driving_style decimal parses");
    CHECK(near(parsed[0].config.driver_aggressiveness, 1.0f), "driver_aggressiveness clamps high to 1.0");
    CHECK(near(parsed[1].config.driver_aggressiveness, 0.0f), "driver_aggressiveness clamps low to 0.0");
}

void test_ui_controller_isolation() {
    using namespace convoy;
    MockAdapter adapter;
    adapter.player.valid = true;
    adapter.player.alive = true;
    adapter.player.in_vehicle = true;
    adapter.player.is_driver = true;
    adapter.player.ped = {1, 0};
    adapter.player.vehicle = {2, 0};
    adapter.player.position = {10.0f, 20.0f, 30.0f};
    adapter.exists[1] = true;
    adapter.exists[2] = true;

    Diagnostics diag;
    ConvoyConfig cfg;
    cfg.escort_vehicle_count = 1;
    cfg.slots[0].crew_count = 1;
    ConvoyBrain brain(adapter, diag, cfg);
    ConvoyController controller(brain, cfg);

    int hud_sync_calls = 0;
    controller.set_hud_visibility_callback([&]() { ++hud_sync_calls; });
    controller.set_hud_status_strip_enabled(false);
    controller.set_hud_world_markers_enabled(true);
    CHECK(hud_sync_calls == 2, "hud visibility callback triggered by setters");
    CHECK(!controller.config().hud_status_strip_enabled, "hud status strip setter updates config");

    // Deploy and advance spawn so FleetSlotView and HudStateView reflect live unit state
    controller.deploy();
    for (int i = 0; i < 6; ++i) brain.tick(0.016, double(i + 1) * 0.05);

    const FleetSlotView fv = controller.fleet_slot_view(0);
    CHECK(fv.has_vehicle, "fleet slot view reports assigned vehicle");
    CHECK(fv.driver_status == DriverStatus::Active, "fleet slot view reports active driver");

    const HudStateView hv = controller.hud_state_view(true);
    CHECK(hv.deployed, "hud state view reports deployed");
    CHECK(!hv.status_strip_enabled, "hud state view mirrors strip flag");
    CHECK(hv.units[0].has_world_pos, "hud state view provides world position without EntityRef");

    char msg[112] = {};
    format_adopt_feedback(AdoptResult::VehicleLocked, -1, controller.fleet_capacity(), "Buffalo", msg, sizeof(msg));
    CHECK(std::strcmp(msg, "Can't assign Buffalo - car is locked.") == 0, "locked adopt feedback formatted");
    format_adopt_feedback(AdoptResult::Adopted, 2, controller.fleet_capacity(), "Buffalo STX", msg, sizeof(msg));
    CHECK(std::string(msg).find("Slot 3") != std::string::npos, "adopted feedback includes 1-based slot");
    format_adopt_feedback(AdoptResult::ConvoyFull, -1, 5, "", msg, sizeof(msg));
    CHECK(std::strcmp(msg, "Fleet is full (5/5). Add 5 Slots in Manage Fleet.") == 0, "full feedback mentions Add 5 Slots");

    controller.set_accuracy(55.0f);
    CHECK(near(controller.config().accuracy, 55.0f), "accuracy setter updates config");
    CHECK(controller.dismiss_and_reset(), "dismiss_and_reset returns true when active");
    CHECK(!controller.is_deployed(), "controller reports not deployed after dismiss");
}

void test_expandable_fleet_and_target_preview() {
    using namespace convoy;
    MockAdapter adapter;
    adapter.player.valid = true;
    adapter.player.alive = true;
    adapter.player.ped = {1, 0};
    adapter.player.position = {0.0f, 0.0f, 0.0f};
    adapter.exists[1] = true;

    Diagnostics diag(16, 0.0);
    ConvoyConfig cfg;
    ConvoyBrain brain(adapter, diag, cfg);
    ConvoyController controller(brain, cfg);

    CHECK(controller.fleet_capacity() == 5, "default fleet capacity is 5");
    CHECK(cfg.roe_posture == RoePosture::Passive, "drivers-only default ROE is Passive");
    CHECK(cfg.slots[0].crew_count == 2, "Phase 5 v5 default crew_count is 2");

    // Target preview: None when no vehicles exist
    char preview[96] = {};
    format_target_preview(controller.target_vehicle_view(false), preview, sizeof(preview));
    CHECK(std::strcmp(preview, "None nearby") == 0, "no vehicle previews as None nearby");

    auto add_car = [&](uint64_t id, float dist, bool is_locked, const std::string& name) {
        EntityRef e{id, 0xBBBB};
        adapter.exists[id] = true;
        adapter.dead[id] = false;
        adapter.entity_pos[id] = {dist, 0.0f, 0.0f};
        adapter.locked[id] = is_locked;
        adapter.veh_names[id] = name;
        adapter.nearby_vehicles.push_back(e);
        return e;
    };

    // Target preview: Locked
    add_car(5001, 4.0f, true, "Banshee");
    TargetVehicleView tv = controller.target_vehicle_view(true);
    CHECK(tv.status == TargetVehicleStatus::Locked && tv.has_world_pos, "locked car previews as Locked with pos");
    format_target_preview(tv, preview, sizeof(preview));
    CHECK(std::strcmp(preview, "Banshee (Locked)") == 0, "locked preview text matches");

    // Target preview: Damaged
    adapter.driveable[5001] = false;
    tv = controller.target_vehicle_view(false);
    CHECK(tv.status == TargetVehicleStatus::NotDriveable, "undriveable car previews as NotDriveable");
    format_target_preview(tv, preview, sizeof(preview));
    CHECK(std::strcmp(preview, "Banshee (Damaged)") == 0, "damaged preview text matches");

    // Target preview: Ready -> adopt -> AlreadyInFleet
    adapter.driveable[5001] = true;
    adapter.locked[5001] = false;
    tv = controller.target_vehicle_view(false);
    CHECK(tv.status == TargetVehicleStatus::Ready, "unlocked live car previews as Ready");
    format_target_preview(tv, preview, sizeof(preview));
    CHECK(std::strcmp(preview, "Banshee (Ready)") == 0, "ready preview text matches");

    const AdoptActionResult ar = controller.adopt_closest_vehicle();
    CHECK(ar.result == AdoptResult::Adopted && ar.slot_index == 0 && ar.vehicle_label == "Banshee", "adopt captures label");

    tv = controller.target_vehicle_view(true);
    CHECK(tv.status == TargetVehicleStatus::AlreadyInFleet && tv.existing_slot_index == 0, "assigned car previews as AlreadyInFleet");
    format_target_preview(tv, preview, sizeof(preview));
    CHECK(std::strcmp(preview, "Banshee (Slot 1)") == 0, "assigned preview text includes slot number");

    const AdoptActionResult dup = controller.adopt_closest_vehicle();
    CHECK(dup.result == AdoptResult::AlreadyInConvoy && dup.slot_index == 0 && dup.vehicle_label == "Banshee",
          "re-adopting only nearby assigned car reports AlreadyInConvoy");

    // Expand fleet by 5 (5 -> 10) and adopt into slots 6..10
    for (int i = 0; i < 9; ++i) {
        add_car(6000 + i, 6.0f + float(i), false, "FleetCar" + std::to_string(i));
    }
    for (int i = 0; i < 4; ++i) {
        CHECK(controller.adopt_closest_vehicle().result == AdoptResult::Adopted, "fills slots 2..5");
    }
    CHECK(controller.adopt_closest_vehicle().result == AdoptResult::ConvoyFull, "slot 6 blocked before expand");
    CHECK(controller.expand_fleet_slots(5) == 10, "expand_fleet_slots adds 5 slots");
    CHECK(controller.fleet_capacity() == 10, "controller reports 10 slots after expand");
    for (int i = 0; i < 5; ++i) {
        CHECK(controller.adopt_closest_vehicle().result == AdoptResult::Adopted, "fills expanded slots 6..10");
    }
    CHECK(controller.active_unit_count() == 10, "all 10 slots active");

    // Hold Position / Follow Me toggle
    controller.set_fleet_hold(true);
    CHECK(controller.is_fleet_holding() && brain.unit(0).is_holding_stay, "set_fleet_hold(true) holds units");
    controller.set_fleet_hold(false);
    CHECK(!controller.is_fleet_holding() && !brain.unit(0).is_holding_stay, "set_fleet_hold(false) resumes follow");

    // Grouped setters
    controller.set_protect_escort_cars(true);
    CHECK(controller.protect_escort_cars() && cfg.veh_bulletproof_tires && cfg.veh_auto_repair, "protect_escort_cars sets flags");
    controller.set_hud_enabled(false);
    CHECK(!controller.hud_enabled() && !cfg.hud_status_strip_enabled && !cfg.hud_world_markers_enabled && !cfg.hud_map_blips_enabled,
          "hud_enabled(false) disables all HUD flags");
}

void test_dismiss_hold_and_follow_distance() {
    using namespace convoy;
    auto find_call_index = [](const std::vector<std::string>& log, const char* name) -> int {
        for (size_t i = 0; i < log.size(); ++i) {
            if (log[i] == name) return static_cast<int>(i);
        }
        return -1;
    };

    MockAdapter adapter;
    adapter.player.valid = true;
    adapter.player.alive = true;
    adapter.player.ped = {1, 0};
    adapter.player.vehicle = {2, 0};
    adapter.player.in_vehicle = true;
    adapter.player.is_driver = true;
    adapter.player.position = {0.0f, 0.0f, 0.0f};
    adapter.player.speed_mps = 22.0f;

    Diagnostics diag(32, 0.0);
    ConvoyConfig cfg;
    cfg.escort_vehicle_count = 1;
    cfg.slots[0].crew_count = 1;
    cfg.formation_preset = FormationPreset::ColumnTrail;
    cfg.min_distance_m = 1.0f; // Close preset

    ConvoyBrain brain(adapter, diag, cfg);
    ConvoyController controller(brain, cfg);
    double now = 0.0;

    // Spawn & adopt a car, tick into Clip A Escorting
    EntityRef adopted{7001, 0x1};
    adapter.exists[7001] = true;
    adapter.dead[7001] = false;
    adapter.entity_pos[7001] = {4.0f, 0.0f, 0.0f};
    adapter.locked[7001] = false;
    adapter.nearby_vehicles = {adopted};

    int slot = -1;
    CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted && slot == 0, "adopt car for Bug 1-3 test");
    for (int i = 0; i < 12; ++i) { now += 0.2; brain.tick(0.2, now); }
    const uint64_t drv0 = brain.unit(0).crew[0].a;
    CHECK(brain.unit(0).state == UnitState::Escorting, "unit enters Escorting");
    CHECK(brain.unit(0).active_drive_kind == ActiveDriveKind::CompanionChase, "unit uses Clip A CompanionChase");

    // Bug 3a: Initial Clip A dispatch passes config_.min_distance_m (Close = 1.0f)
    CHECK(near(adapter.last_chase_ideal_dist_by_driver[drv0], 1.0f), "initial Clip A dispatch passes Close=1.0f");

    // Bug 3b: Live Follow Distance change updates ideal pursuit distance without restarting TASK_VEHICLE_CHASE
    const int chase_before = adapter.companion_follow_calls;
    const int dist_calls_before = adapter.chase_ideal_dist_calls;
    controller.set_min_distance_m(22.0f);
    CHECK(adapter.chase_ideal_dist_calls == dist_calls_before + 1, "live Follow Distance updates active driver");
    CHECK(near(adapter.last_chase_ideal_dist_by_driver[drv0], 20.0f), "live Follow Distance tightens 22.0f -> 20.0f in Cut-Up");
    CHECK(adapter.companion_follow_calls == chase_before, "live Follow Distance does not restart TASK_VEHICLE_CHASE");

    // Bug 2a: Hold stops Clip A cleanly (ped + veh tasks cleared, racing reverted, drive kind reset to None)
    adapter.call_log.clear();
    controller.set_fleet_hold(true);
    CHECK(brain.is_fleet_holding(), "fleet_holding_ true after Hold");
    CHECK(find_call_index(adapter.call_log, "clear_ped_tasks") >= 0, "Hold calls clear_ped_tasks");
    CHECK(find_call_index(adapter.call_log, "clear_vehicle_tasks") >= 0, "Hold calls clear_vehicle_tasks");
    CHECK(find_call_index(adapter.call_log, "set_vehicle_is_racing_false") >= 0, "Hold reverts SET_VEHICLE_IS_RACING(false)");
    CHECK(!adapter.vehicle_racing[adopted.a], "vehicle_racing is false on Hold");
    CHECK(brain.unit(0).active_drive_kind == ActiveDriveKind::None, "Hold resets active_drive_kind to None");

    // Bug 2b: Hold -> Follow re-dispatches Clip A cleanly
    const int chase_before_resume = adapter.companion_follow_calls;
    controller.set_fleet_hold(false);
    now += 0.2;
    brain.tick(0.2, now);
    CHECK(adapter.companion_follow_calls == chase_before_resume + 1, "Hold->Follow re-dispatches Clip A");
    CHECK(brain.unit(0).active_drive_kind == ActiveDriveKind::CompanionChase, "resumed unit is CompanionChase");

    // Bug 1a: Remove Driver calls clear_ped_tasks, clear_vehicle_tasks, racing(false) BEFORE delete_entity, keeps vehicle intact, logs line
    diag.clear();
    adapter.call_log.clear();
    adapter.deleted_entities.clear();
    CHECK(brain.remove_driver(0, now), "remove_driver succeeds");
    const int rm_ped_clr = find_call_index(adapter.call_log, "clear_ped_tasks");
    const int rm_veh_clr = find_call_index(adapter.call_log, "clear_vehicle_tasks");
    const int rm_race_off = find_call_index(adapter.call_log, "set_vehicle_is_racing_false");
    const int rm_del = find_call_index(adapter.call_log, "delete_entity");
    CHECK(rm_ped_clr >= 0 && rm_del >= 0 && rm_ped_clr < rm_del, "remove_driver clears ped tasks before delete");
    CHECK(rm_veh_clr >= 0 && rm_del >= 0 && rm_veh_clr < rm_del, "remove_driver clears vehicle tasks before delete");
    CHECK(rm_race_off >= 0 && rm_del >= 0 && rm_race_off < rm_del, "remove_driver reverts racing before delete");
    CHECK(adapter.exists[adopted.a], "remove_driver keeps vehicle entity intact");
    bool saw_post_dismiss_rm = false;
    for (const auto& entry : diag.recent(16)) {
        if (entry.message.find("Post-dismiss slot 1: driver_ped_exists=0") != std::string::npos) saw_post_dismiss_rm = true;
    }
    CHECK(saw_post_dismiss_rm, "remove_driver logs post-dismiss diagnostic line");

    // Bug 1b: Re-adopt, set Hold, then reset_all() clears fleet_holding_ and calls ped/veh cleanup before delete
    CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted && slot == 0, "re-adopt car for reset_all test");
    for (int i = 0; i < 12; ++i) { now += 0.2; brain.tick(0.2, now); }
    controller.set_fleet_hold(true);
    CHECK(brain.is_fleet_holding(), "fleet_holding_ true before reset_all");
    diag.clear();
    adapter.call_log.clear();
    brain.reset_all(now);
    CHECK(!brain.is_fleet_holding(), "reset_all clears fleet_holding_");
    const int da_ped_clr = find_call_index(adapter.call_log, "clear_ped_tasks");
    const int da_veh_clr = find_call_index(adapter.call_log, "clear_vehicle_tasks");
    const int da_del = find_call_index(adapter.call_log, "delete_entity");
    CHECK(da_ped_clr >= 0 && da_del >= 0 && da_ped_clr < da_del, "reset_all clears ped tasks before delete");
    CHECK(da_veh_clr >= 0 && da_del >= 0 && da_veh_clr < da_del, "reset_all clears vehicle tasks before delete");
    bool saw_post_dismiss_da = false;
    for (const auto& entry : diag.recent(16)) {
        if (entry.message.find("Post-dismiss slot 1: driver_ped_exists=0") != std::string::npos) saw_post_dismiss_da = true;
    }
    CHECK(saw_post_dismiss_da, "reset_all logs post-dismiss diagnostic line");

    // Bug 1c: Dismiss All directly from active Clip A reverts SET_VEHICLE_IS_RACING(false) before delete
    CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted && slot == 0, "re-adopt car for racing revert order");
    for (int i = 0; i < 12; ++i) { now += 0.2; brain.tick(0.2, now); }
    adapter.call_log.clear();
    brain.dismiss_all(now);
    const int da2_race_off = find_call_index(adapter.call_log, "set_vehicle_is_racing_false");
    const int da2_del = find_call_index(adapter.call_log, "delete_entity");
    CHECK(da2_race_off >= 0 && da2_del >= 0 && da2_race_off < da2_del, "dismiss_all reverts racing before delete");
}

void test_dynamic_pack_ordering() {
    using namespace convoy;
    MockAdapter adapter;
    adapter.player.valid = true;
    adapter.player.alive = true;
    adapter.player.ped = {1, 0};
    adapter.player.vehicle = {2, 0};
    adapter.player.in_vehicle = true;
    adapter.player.is_driver = true;
    adapter.player.position = {0.0f, 100.0f, 0.0f};
    adapter.player.heading_rad = 0.0f; // North (+Y)
    adapter.player.speed_mps = 15.0f;

    Diagnostics diag(16, 0.0);
    ConvoyConfig cfg;
    cfg.escort_vehicle_count = 2;
    cfg.formation_preset = FormationPreset::ColumnTrail;
    cfg.warp_enabled = false;
    cfg.slots[0].crew_count = 1;
    cfg.slots[1].crew_count = 1;

    ConvoyBrain brain(adapter, diag, cfg);
    double now = 0.0;

    // Adopt veh0 at y=60 (slot 0) and veh1 at y=80 (slot 1).
    EntityRef veh0{8001, 0x1};
    EntityRef veh1{8002, 0x1};
    adapter.exists[8001] = true;
    adapter.dead[8001] = false;
    adapter.locked[8001] = false;
    adapter.entity_pos[8001] = {0.0f, 60.0f, 0.0f};
    adapter.nearby_vehicles = {veh0};
    int slot = -1;
    CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted && slot == 0, "adopt veh0 into slot 0");

    adapter.exists[8002] = true;
    adapter.dead[8002] = false;
    adapter.locked[8002] = false;
    adapter.entity_pos[8002] = {0.0f, 80.0f, 0.0f};
    adapter.nearby_vehicles = {veh1};
    CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted && slot == 1, "adopt veh1 into slot 1");

    for (int i = 0; i < 30; ++i) {
        now += 0.2;
        brain.tick(0.2, now);
    }
    CHECK(brain.unit(0).state == UnitState::Escorting && brain.unit(1).state == UnitState::Escorting, "both units Escorting");
    const EntityRef drv0 = brain.unit(0).crew[0];
    const EntityRef drv1 = brain.unit(1).crew[0];

    // 1. Initial rank order: slot 1 (y=80) ahead of slot 0 (y=60).
    CHECK(brain.pack_order().size() == 2 && brain.pack_order()[0] == 1 && brain.pack_order()[1] == 0,
          "initial pack_order ranks closer-ahead slot 1 first");
    CHECK(adapter.last_follow_target_ped_by_driver[drv1.a] == adapter.player.ped, "slot 1 chases player ped");
    CHECK(adapter.last_follow_target_ped_by_driver[drv0.a] == drv1, "slot 0 chases slot 1 driver ped");

    // 2. Hysteresis — lead margin (< 6.0 m): veh0 at y=85 vs veh1 at y=80 blocks swap.
    const int chase_before_margin = adapter.companion_follow_calls;
    adapter.entity_pos[veh0.a] = {0.0f, 85.0f, 0.0f};
    now += 2.0;
    for (int i = 0; i < 2; ++i) { now += 0.1; brain.tick(0.1, now); }
    CHECK(brain.pack_order().size() == 2 && brain.pack_order()[0] == 1 && brain.pack_order()[1] == 0,
          "lead margin under 6.0 m blocks pack swap");
    CHECK(adapter.companion_follow_calls == chase_before_margin, "margin block avoids re-dispatch");

    // 3. Low-speed freeze (< 5.0 m/s): veh0 at y=90 (10 m ahead) blocked while player speed is 4.0 m/s.
    adapter.player.speed_mps = 4.0f;
    adapter.entity_pos[veh0.a] = {0.0f, 90.0f, 0.0f};
    now += 2.0;
    for (int i = 0; i < 2; ++i) { now += 0.1; brain.tick(0.1, now); }
    CHECK(brain.pack_order().size() == 2 && brain.pack_order()[0] == 1 && brain.pack_order()[1] == 0,
          "player speed under 5.0 m/s freezes pack order");
    CHECK(adapter.companion_follow_calls == chase_before_margin, "low-speed freeze avoids re-dispatch");

    // 4. Pass-and-swap order (> 6.0 m lead, >= 1.5 s cooldown, >= 5.0 m/s).
    adapter.player.speed_mps = 15.0f;
    for (int i = 0; i < 2; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(brain.pack_order().size() == 2 && brain.pack_order()[0] == 0 && brain.pack_order()[1] == 1,
          "pass-and-swap promotes slot 0 ahead of slot 1");
    CHECK(adapter.companion_follow_calls > chase_before_margin, "swap re-dispatches TASK_VEHICLE_CHASE");
    CHECK(adapter.last_follow_target_ped_by_driver[drv0.a] == adapter.player.ped, "slot 0 now chases player ped");
    CHECK(adapter.last_follow_target_ped_by_driver[drv1.a] == drv0, "slot 1 now chases slot 0 driver ped");

    // 5. Hysteresis — cooldown (< 1.5 s) blocks immediate reverse swap, then allows swap after 1.5 s.
    adapter.entity_pos[veh1.a] = {0.0f, 98.0f, 0.0f};
    for (int i = 0; i < 2; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(brain.pack_order().size() == 2 && brain.pack_order()[0] == 0 && brain.pack_order()[1] == 1,
          "cooldown under 1.5 s blocks immediate swap");
    now += 1.6;
    for (int i = 0; i < 2; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(brain.pack_order().size() == 2 && brain.pack_order()[0] == 1 && brain.pack_order()[1] == 0,
          "swap succeeds after 1.5 s cooldown elapses");
    CHECK(adapter.last_follow_target_ped_by_driver[drv1.a] == adapter.player.ped, "slot 1 chases player ped again");
    CHECK(adapter.last_follow_target_ped_by_driver[drv0.a] == drv1, "slot 0 chases slot 1 driver ped again");

    // 6. Clean dropout fallback: removing pack_order_[0] (slot 1) immediately relinks slot 0 to player.ped.
    CHECK(brain.remove_driver(1, now), "remove front escort slot 1 succeeds");
    CHECK(brain.pack_order().size() == 1 && brain.pack_order()[0] == 0, "dropout prunes slot 1 immediately");
    CHECK(adapter.last_follow_target_ped_by_driver[drv0.a] == adapter.player.ped,
          "slot 0 immediately relinks to player ped without cooldown");

    // 7. Reset hygiene clears pack_order_ and last_pack_swap_s_.
    brain.reset_all(now);
    CHECK(brain.pack_order().empty(), "reset_all clears pack_order_");
    CHECK(brain.last_pack_swap_s() < 0.0, "reset_all resets last_pack_swap_s_");
}

void test_wasted_indestructible_and_racing_hysteresis() {
    using namespace convoy;
    auto count_call = [](const std::vector<std::string>& log, const char* name) -> int {
        int n = 0;
        for (const auto& s : log) {
            if (s == name) ++n;
        }
        return n;
    };

    MockAdapter adapter;
    adapter.player.valid = true;
    adapter.player.alive = true;
    adapter.player.ped = {1, 0};
    adapter.player.vehicle = {2, 0};
    adapter.player.in_vehicle = true;
    adapter.player.is_driver = true;
    adapter.player.position = {0.0f, 100.0f, 0.0f};
    adapter.player.heading_rad = 0.0f;
    adapter.player.speed_mps = 22.0f;

    Diagnostics diag(16, 0.0);
    ConvoyConfig cfg;
    cfg.escort_vehicle_count = 2;
    cfg.formation_preset = FormationPreset::ColumnTrail;
    cfg.warp_enabled = false;
    cfg.veh_indestructible = false;
    cfg.slots[0].crew_count = 1;
    cfg.slots[1].crew_count = 1;

    ConvoyBrain brain(adapter, diag, cfg);
    ConvoyController controller(brain, cfg);
    double now = 0.0;

    // Adopt veh0 into slot 0 and tick into Clip A Escorting.
    EntityRef veh0{9001, 0x1};
    adapter.exists[9001] = true;
    adapter.dead[9001] = false;
    adapter.locked[9001] = false;
    adapter.entity_pos[9001] = {0.0f, 80.0f, 0.0f};
    adapter.nearby_vehicles = {veh0};
    int slot = -1;
    CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted && slot == 0, "adopt veh0 into slot 0");
    for (int i = 0; i < 12; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(brain.unit(0).state == UnitState::Escorting, "slot 0 reaches Escorting");
    CHECK(adapter.vehicle_racing[veh0.a], "slot 0 has racing enabled at 15 m/s");
    const uint64_t drv0 = brain.unit(0).crew[0].a;

    // Queue a pending ped spawn in slot 1 to verify spawner_.tick() pauses while dead.
    EntityRef veh1{9002, 0x1};
    adapter.exists[9002] = true;
    adapter.dead[9002] = false;
    adapter.locked[9002] = false;
    adapter.entity_pos[9002] = {0.0f, 60.0f, 0.0f};
    adapter.nearby_vehicles = {veh1};
    CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted && slot == 1, "adopt veh1 into slot 1");
    CHECK(brain.unit(1).state == UnitState::Spawning, "slot 1 pending spawn");

    // A. Wasted safety stop: skips spawner_.tick(), stops Clip A, clears pack_order_.
    adapter.call_log.clear();
    adapter.player.alive = false;
    for (int i = 0; i < 2; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(brain.unit(1).state == UnitState::Spawning, "spawner_.tick() skipped while player dead");
    CHECK(count_call(adapter.call_log, "clear_ped_tasks") >= 1, "Wasted calls clear_ped_tasks");
    CHECK(count_call(adapter.call_log, "clear_vehicle_tasks") >= 1, "Wasted calls clear_vehicle_tasks");
    CHECK(count_call(adapter.call_log, "set_vehicle_is_racing_false") >= 1, "Wasted reverts racing flag");
    CHECK(!adapter.vehicle_racing[veh0.a], "veh0 racing is false while dead");
    CHECK(brain.pack_order().empty(), "Wasted clears pack_order_");

    // Respawn with new player.ped handle {99, 0}: re-acquires without per-tick restart.
    const EntityRef respawn_ped{99, 0};
    adapter.player.alive = true;
    adapter.player.ped = respawn_ped;
    adapter.player.in_vehicle = true;
    for (int i = 0; i < 12; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(adapter.last_follow_target_ped_by_driver[drv0] == respawn_ped, "respawn re-acquires new player.ped handle");
    CHECK(!brain.pack_order().empty(), "pack_order_ rebuilt after respawn");
    CHECK(brain.unit(1).state == UnitState::Escorting, "slot 1 resumes spawning and reaches Escorting after respawn");
    const int chase_after_respawn = adapter.companion_follow_calls;
    for (int i = 0; i < 5; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(adapter.companion_follow_calls == chase_after_respawn, "no repeated Clip A dispatch after respawn");

    // B. Indestructible Cars toggle applies immediately and reverts on toggle-off and remove_driver().
    controller.set_veh_indestructible(true);
    CHECK(adapter.indestructible[veh0.a], "Indestructible Cars toggle on applies immediately");
    controller.set_veh_indestructible(false);
    CHECK(!adapter.indestructible[veh0.a], "Indestructible Cars toggle off reverts immediately");
    controller.set_veh_indestructible(true);
    CHECK(adapter.indestructible[veh0.a], "Indestructible Cars re-enabled");
    CHECK(brain.remove_driver(0, now), "remove_driver slot 0 succeeds");
    CHECK(!adapter.indestructible[veh0.a] && adapter.exists[veh0.a], "remove_driver reverts indestructible and keeps car");

    // C. Phase 4 mood-driven racing hysteresis on slot 1 (already Escorting at 22 m/s Cut-Up).
    for (int i = 0; i < 12; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(brain.unit(1).state == UnitState::Escorting, "slot 1 reaches Escorting");
    CHECK(adapter.vehicle_racing[veh1.a], "slot 1 racing starts true at 22 m/s (Cut-Up)");
    const int chase_before_hyst = adapter.companion_follow_calls;

    adapter.call_log.clear();
    adapter.player.speed_mps = 14.0f;
    // Stay below 3.0 s dwell first: racing must remain on.
    for (int i = 0; i < 10; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(adapter.vehicle_racing[veh1.a], "racing stays on before 3.0 s Calm dwell");
    // Complete 3.0 s dwell: flips to Calm and turns racing off once.
    for (int i = 0; i < 6; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(!adapter.vehicle_racing[veh1.a], "racing turns off after 3.0 s Calm dwell at <= 14.0 m/s");
    CHECK(count_call(adapter.call_log, "set_vehicle_is_racing_false") == 1, "racing off called once (no spam)");
    CHECK(adapter.companion_follow_calls == chase_before_hyst, "racing off does not restart TASK_VEHICLE_CHASE");

    adapter.call_log.clear();
    adapter.player.speed_mps = 16.0f;
    for (int i = 0; i < 4; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(!adapter.vehicle_racing[veh1.a], "racing stays off in 14.0..19.99 m/s band");
    CHECK(count_call(adapter.call_log, "set_vehicle_is_racing_true") == 0 &&
          count_call(adapter.call_log, "set_vehicle_is_racing_false") == 0, "no racing calls in hysteresis band");
    CHECK(adapter.companion_follow_calls == chase_before_hyst, "band keeps TASK_VEHICLE_CHASE unchanged");

    adapter.call_log.clear();
    adapter.player.speed_mps = 20.0f;
    for (int i = 0; i < 2; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(adapter.vehicle_racing[veh1.a], "racing turns back on at >= 20.0 m/s (Cut-Up)");
    CHECK(count_call(adapter.call_log, "set_vehicle_is_racing_true") == 1, "racing on called once (no spam)");
    CHECK(adapter.companion_follow_calls == chase_before_hyst, "racing on does not restart TASK_VEHICLE_CHASE");

    adapter.call_log.clear();
    adapter.player.speed_mps = 16.0f;
    for (int i = 0; i < 4; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(adapter.vehicle_racing[veh1.a], "racing stays on in 14.0..19.99 m/s band");
    CHECK(count_call(adapter.call_log, "set_vehicle_is_racing_true") == 0 &&
          count_call(adapter.call_log, "set_vehicle_is_racing_false") == 0, "no racing spam returning to band");
}

void test_protection_toggles_and_vehicle_catalog() {
    using namespace convoy;

    // A. Default & independent protection toggles.
    ConvoyConfig cfg;
    CHECK(cfg.veh_bulletproof_tires, "Bulletproof Tires defaults ON");
    CHECK(!cfg.veh_auto_repair, "Auto-Repair defaults OFF");
    CHECK(!cfg.veh_indestructible, "Indestructible defaults OFF");
    CHECK(cfg.ped_no_knockoff, "ped_no_knockoff defaults ON");

    MockAdapter adapter;
    adapter.player.valid = true;
    adapter.player.alive = true;
    adapter.player.ped = {1, 0};
    adapter.player.vehicle = {2, 0};
    adapter.player.in_vehicle = true;
    adapter.player.is_driver = true;
    adapter.player.position = {0.0f, 100.0f, 0.0f};
    adapter.player.speed_mps = 15.0f;

    Diagnostics diag(16, 0.0);
    cfg.escort_vehicle_count = 1;
    cfg.formation_preset = FormationPreset::ColumnTrail;
    cfg.warp_enabled = false;
    cfg.slots[0].crew_count = 1;

    ConvoyBrain brain(adapter, diag, cfg);
    ConvoyController controller(brain, cfg);
    double now = 0.0;

    EntityRef veh0{9101, 0x1};
    adapter.exists[9101] = true;
    adapter.dead[9101] = false;
    adapter.locked[9101] = false;
    adapter.entity_pos[9101] = {0.0f, 80.0f, 0.0f};
    adapter.nearby_vehicles = {veh0};
    int slot = -1;
    CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted && slot == 0, "adopt veh0");
    for (int i = 0; i < 12; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(brain.unit(0).state == UnitState::Escorting, "veh0 Escorting");

    // Auto-Repair throttled to at most once every 1.5 s.
    adapter.auto_repair_calls = 0;
    controller.set_veh_auto_repair(true);
    for (int i = 0; i < 5; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(adapter.auto_repair_calls == 1, "Auto-Repair throttled to once within 1.0 s");
    now += 1.6;
    brain.tick(0.2, now);
    CHECK(adapter.auto_repair_calls == 2, "Auto-Repair fires again after 1.5 s");

    // Indestructible applies once (no repeated call on unrelated sync) and reverts on remove_driver().
    const int mod_before_ind = adapter.veh_mod_calls;
    controller.set_veh_indestructible(true);
    CHECK(adapter.indestructible[veh0.a], "Indestructible applied");
    const int mod_after_ind = adapter.veh_mod_calls;
    CHECK(mod_after_ind > mod_before_ind, "Indestructible invokes hygiene once on enable");
    brain.sync_live_config();
    CHECK(adapter.veh_mod_calls == mod_after_ind, "Indestructible skips redundant re-apply on sync");
    CHECK(brain.remove_driver(0, now), "remove_driver slot 0");
    CHECK(!adapter.indestructible[veh0.a] && adapter.exists[veh0.a], "remove_driver reverts indestructible and keeps car");

    // B. VehicleCatalog retries lazily after empty catalogGet results and parses Kerosene vehicles.txt fallback.
    VehicleCatalog catalog;
    int fetch_calls = 0;
    catalog.set_catalog_fetcher([&]() -> std::string {
        ++fetch_calls;
        if (fetch_calls == 1) return "";
        if (fetch_calls == 2) return "[]";
        return "[{\"key\":\"0x4A107770FE63D53A\",\"name\":\"Buffalo STX\"}]";
    });
    CHECK(catalog.get_display_name(0x4A107770FE63D53Aull) == "Veh 0xFE63D53A", "empty fetch falls back to short hash");
    CHECK(catalog.get_display_name(0x4A107770FE63D53Aull) == "Veh 0xFE63D53A", "empty JSON retries lazily");
    CHECK(catalog.get_display_name(0x4A107770FE63D53Aull) == "Buffalo STX", "populated JSON resolves real name");
    CHECK(catalog.get_display_name(0x4A107770FE63D53Aull) == "Buffalo STX" && fetch_calls == 3,
          "cached name avoids re-fetching once populated");

    VehicleCatalog txt_catalog;
    txt_catalog.set_catalog_fetcher([]() -> std::string { return ""; });
    auto mock_hash = [](const char* name) -> ModelKey {
        if (std::strcmp(name, "comet7") == 0) return 0xAAAABBBBCCCCDDDDull;
        return 0;
    };
    const int loaded = txt_catalog.parse_kerosene_vehicles_txt(
        "# comment\nSports|comet7||title=Comet S2\nSuper|emerus|0x1122334455667788|\n",
        mock_hash);
    CHECK(loaded == 2, "parse_kerosene_vehicles_txt parses 2 entries");
    CHECK(txt_catalog.get_display_name(0xAAAABBBBCCCCDDDDull) == "Comet S2", "title= overrides model name");
    CHECK(txt_catalog.get_display_name(0x1122334455667788ull) == "Emerus", "explicit hex key pretty-prints model name");
}

void test_saved_fleets() {
    using namespace convoy;

    // 1. INI round-trip (10 slots, 64-bit keys, sanitized nicknames, 32-bit part IDs, last_used_slot).
    SavedFleetStore store;
    SavedFleetSlot s0;
    s0.slot_name = "Boss|Pack\nLine";
    s0.cars.push_back(SavedCarRecord{0x4A107770FE63D53Aull, "Buffalo STX", "Lead|Car\r\n1", {0x11223344u, 0xAABBCCDDu}});
    s0.cars.push_back(SavedCarRecord{0x1122334455667788ull, "Comet S2", "", {0x00FF00AAu}});
    CHECK(store.set_slot(0, s0), "set slot 0");
    SavedFleetSlot s9;
    s9.slot_name = "Slot Ten";
    s9.cars.push_back(SavedCarRecord{0x9988776655443322ull, "Emerus", "Tail", {0xDEAD0001u}});
    CHECK(store.set_slot(9, s9), "set slot 9");
    store.set_last_used_slot(9);

    SavedFleetStore parsed;
    CHECK(parsed.parse_ini(store.serialize_ini()), "parse saved fleets INI");
    CHECK(parsed.last_used_slot() == 9, "last_used_slot round-trips");
    CHECK(parsed.slot(0).slot_name == "Boss PackLine", "slot name sanitizes | and newlines");
    CHECK(parsed.slot(0).cars.size() == 2, "slot 0 car count round-trips");
    CHECK(parsed.slot(0).cars[0].model_key == 0x4A107770FE63D53Aull, "64-bit model key round-trips");
    CHECK(parsed.slot(0).cars[0].custom_name == "Lead Car1", "nickname sanitizes | and CRLF");
    CHECK(parsed.slot(0).cars[0].parts.size() == 2 &&
          parsed.slot(0).cars[0].parts[0] == 0x11223344u &&
          parsed.slot(0).cars[0].parts[1] == 0xAABBCCDDu, "32-bit part IDs round-trip");
    CHECK(parsed.slot(9).cars[0].model_key == 0x9988776655443322ull, "slot 9 model key round-trips");

    // 2. Preview formatter (Name (CarModel) vs CarModel, +N more truncation, <= 512 bytes).
    CHECK(SavedFleetStore::format_slot_preview(parsed.slot(0)) == "Lead Car1 (Buffalo STX) \xE2\x80\xA2 Comet S2",
          "preview formats named and unnamed cars");
    SavedFleetSlot big;
    for (int i = 0; i < 20; ++i) {
        big.cars.push_back(SavedCarRecord{static_cast<ModelKey>(i + 1), "VeryLongVehicleModelNameXYZ", "SuperLongNicknameABC", {}});
    }
    const std::string big_prev = SavedFleetStore::format_slot_preview(big);
    CHECK(big_prev.size() <= 512, "preview stays within 512 bytes");
    CHECK(big_prev.find("more") != std::string::npos, "preview appends +N more on truncation");

    // 3. Controller quick-save, empty-fleet refusal, and all-10-full message.
    MockAdapter adapter;
    adapter.player.valid = true;
    adapter.player.alive = true;
    adapter.player.ped = {1, 0};
    adapter.player.vehicle = {2, 0};
    adapter.player.in_vehicle = true;
    adapter.player.is_driver = true;
    adapter.player.position = {0.0f, 100.0f, 0.0f};
    adapter.player.speed_mps = 10.0f;

    Diagnostics diag(32, 0.0);
    ConvoyConfig cfg;
    cfg.escort_vehicle_count = 2;
    cfg.warp_enabled = false;
    ConvoyBrain brain(adapter, diag, cfg);
    ConvoyController controller(brain, cfg);
    std::string last_toast;
    brain.set_notify_callback([&](const char* msg) { last_toast = msg ? msg : ""; });
    double now = 0.0;

    CHECK(controller.save_current_fleet() == "No active fleet cars to save.", "empty fleet save refused");

    // Adopt 1 street car (slot 0) and save to first empty slot when last_used_slot is unset.
    EntityRef street_car{7501, 0x1};
    adapter.exists[7501] = true;
    adapter.dead[7501] = false;
    adapter.locked[7501] = false;
    adapter.entity_pos[7501] = {0.0f, 80.0f, 0.0f};
    adapter.veh_names[7501] = "Buffalo STX";
    adapter.vehicle_parts_by_id[7501] = {0xB0000001u, 0xC0000002u};
    adapter.nearby_vehicles = {street_car};
    int slot = -1;
    CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted && slot == 0, "adopt street car");
    for (int i = 0; i < 12; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(controller.save_current_fleet() == "Saved 1 car to Slot 1", "quick-save picks Slot 1");
    CHECK(controller.save_current_fleet_to_slot(1, "Mid") == "Saved 1 car to Slot 2", "direct save to Slot 2");
    CHECK(controller.saved_fleet_slot_view(1).slot_name == "Mid", "direct save sets custom name");
    CHECK(controller.save_current_fleet_to_slot(1, "") == "Saved 1 car to Slot 2", "empty optional name keeps existing");
    CHECK(controller.saved_fleet_slot_view(1).slot_name == "Mid", "existing name preserved on empty submit");
    CHECK(controller.save_current_fleet() == "Saved 1 car to Slot 3", "quick-save picks Slot 3 without overwriting Slot 1 or 2");
    CHECK(controller.save_current_fleet_to_slot(2, "My|Custom\nName") == "Saved 1 car to Slot 3", "custom name sanitized save");
    CHECK(controller.saved_fleet_slot_view(2).slot_name == "My CustomName", "sanitized custom name stored");
    CHECK(controller.rename_saved_car(0, 0, "Boss"), "rename saved car 0");
    CHECK(controller.saved_fleet_slot_view(0).car_display_labels[0] == "Boss (Buffalo STX)", "slot view shows renamed car");

    // Fill slots 3..9 and verify delete message + all-10-full refusal preserving all slots.
    for (int i = 3; i < 10; ++i) {
        CHECK(controller.save_current_fleet_to_slot(i).find("to Slot") != std::string::npos, "fill slot");
    }
    CHECK(controller.saved_fleet_slot_view(3).slot_name == "Fleet 4", "empty default name becomes Fleet N");
    CHECK(controller.save_current_fleet() == "All 10 slots full. Use Save Current Fleet As... to overwrite.",
          "all 10 slots full message refuses overwrite");
    CHECK(controller.saved_fleet_slot_view(0).car_display_labels[0] == "Boss (Buffalo STX)", "full refusal preserves Slot 1");
    CHECK(controller.delete_saved_fleet(9) == "Deleted Slot 10", "delete_saved_fleet returns Deleted Slot N");
    CHECK(controller.saved_fleet_slot_view(9).empty, "deleted slot is empty");
    CHECK(controller.save_current_fleet() == "Saved 1 car to Slot 10", "next quick-save fills cleared Slot 10");

    // 4. Replace preserves adopted street car and deletes mod-spawned car, then restores parts + nickname.
    adapter.removed_parts_log.clear();
    adapter.added_parts_log.clear();
    diag.clear();
    brain.spawn_saved_fleet(SavedFleetSlot{"Boss Pack", {SavedCarRecord{0x4A107770FE63D53Aull, "Buffalo STX", "Boss", {0xB0000001u, 0xC0000002u}}}}, true, now);
    CHECK(adapter.exists[street_car.a], "Replace keeps adopted street car alive");
    CHECK(!brain.unit(0).vehicle_adopted, "Replace cleared adopted flag on replaced slot");

    // Advance until vehicle spawns, then seed mismatched stock parts {0xA, 0xB} to test diff restore.
    for (int i = 0; i < 4; ++i) { now += 0.2; brain.tick(0.2, now); }
    const EntityRef spawned_veh = brain.unit(0).vehicle;
    CHECK(spawned_veh.valid(), "saved car spawned");
    CHECK(brain.unit(0).custom_name == "Boss", "spawned unit keeps custom_name");
    adapter.vehicle_parts_by_id[spawned_veh.a] = {0xA0000001u, 0xB0000001u};
    // Wait 4 frames for apply + 1 frame for verify log.
    for (int i = 0; i < 8; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(adapter.removed_parts_log.size() == 1 && adapter.removed_parts_log[0] == 0xA0000001u,
          "part restore removes extra part 0xA only");
    CHECK(adapter.added_parts_log.size() == 1 && adapter.added_parts_log[0] == 0xC0000002u,
          "part restore adds missing part 0xC only");
    bool saw_restore_log = false;
    for (const auto& entry : diag.recent(16)) {
        if (entry.message.find("saved=2 removed=1 added=1 matched=2") != std::string::npos) saw_restore_log = true;
    }
    CHECK(saw_restore_log, "part restore logs saved=2 removed=1 added=1 matched=2");

    // Re-save preserves custom_name.
    std::vector<SavedCarRecord> recaptured;
    CHECK(brain.capture_active_fleet(recaptured) && recaptured.size() == 1 && recaptured[0].custom_name == "Boss",
          "re-capture preserves custom_name");

    // 5. Merge keeps existing car and reports partial spawn on LimitReached (2/4 cars).
    last_toast.clear();
    adapter.veh_spawns_started = 0;
    adapter.veh_spawn_limit_after = 2;
    SavedFleetSlot four_cars;
    four_cars.slot_name = "Four";
    for (int i = 0; i < 4; ++i) {
        four_cars.cars.push_back(SavedCarRecord{0x2222ull + i, "Car", "", {}});
    }
    brain.spawn_saved_fleet(four_cars, false, now);
    for (int i = 0; i < 20; ++i) { now += 0.2; brain.tick(0.2, now); }
    adapter.veh_spawn_limit_after = -1;
    CHECK(adapter.exists[spawned_veh.a], "Merge keeps existing active car alive");
    CHECK(last_toast.find("Spawned 2/4 cars") != std::string::npos, "partial spawn reports Spawned 2/4 cars");
    CHECK(brain.active_unit_count() == 3, "Merge leaves original 1 + spawned 2 active");

    // Replace with 1 car deletes mod-spawned car.
    const int del_before = adapter.deleted_count;
    brain.spawn_saved_fleet(SavedFleetSlot{"One", {SavedCarRecord{0x3333ull, "Car", "", {}}}}, true, now);
    CHECK(adapter.deleted_count > del_before && !adapter.exists[spawned_veh.a], "Replace deletes mod-spawned car");
}

void test_wasted_grouped_respawn() {
    using namespace convoy;
    MockAdapter adapter;
    adapter.player.valid = true;
    adapter.player.alive = true;
    adapter.player.ped = {1, 0};
    adapter.player.vehicle = {2, 0};
    adapter.player.in_vehicle = true;
    adapter.player.is_driver = true;
    adapter.player.position = {0.0f, 100.0f, 0.0f};
    adapter.player.heading_rad = 0.0f;
    adapter.player.speed_mps = 12.0f;

    Diagnostics diag(16, 0.0);
    ConvoyConfig cfg;
    cfg.escort_vehicle_count = 3;
    cfg.formation_preset = FormationPreset::ColumnTrail;
    cfg.warp_enabled = false;
    cfg.slots[0].crew_count = 1;
    cfg.slots[1].crew_count = 1;
    cfg.slots[2].crew_count = 1;

    ConvoyBrain brain(adapter, diag, cfg);
    std::vector<std::string> toasts;
    brain.set_notify_callback([&](const char* msg) { toasts.emplace_back(msg); });
    double now = 0.0;

    // Adopt 3 cars with distinct parts and custom names.
    const EntityRef vehs[3] = {{9101, 0x1}, {9102, 0x1}, {9103, 0x1}};
    const char* names[3] = {"Alpha", "Bravo", "Charlie"};
    const std::vector<uint32_t> parts[3] = {{11u, 12u}, {21u, 22u}, {31u, 32u}};
    for (int i = 0; i < 3; ++i) {
        adapter.exists[vehs[i].a] = true;
        adapter.dead[vehs[i].a] = false;
        adapter.driveable[vehs[i].a] = true;
        adapter.locked[vehs[i].a] = false;
        adapter.entity_pos[vehs[i].a] = {0.0f, 80.0f - static_cast<float>(i) * 15.0f, 0.0f};
        adapter.vehicle_parts_by_id[vehs[i].a] = parts[i];
        adapter.nearby_vehicles = {vehs[i]};
        int slot = -1;
        CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted && slot == i, "adopt car for respawn");
        const_cast<ConvoyUnit&>(brain.unit(i)).custom_name = names[i];
    }
    for (int i = 0; i < 20; ++i) { now += 0.2; brain.tick(0.2, now); }
    for (int i = 0; i < 3; ++i) {
        CHECK(brain.unit(i).state == UnitState::Escorting, "3 cars reach Escorting");
    }
    const uint64_t drv0 = brain.unit(0).crew[0].a;
    const uint64_t drv1 = brain.unit(1).crew[0].a;
    const uint64_t drv2 = brain.unit(2).crew[0].a;

    // 1. Die, respawn at hospital with 2 s settle window.
    adapter.player.alive = false;
    now += 0.2; brain.tick(0.2, now);

    const float road_h = 1.5707963f; // +90 deg: forward = (-1, 0)
    adapter.override_safe_ground = true;
    adapter.mock_safe_ground_pos = {500.0f, 500.0f, 10.0f};
    adapter.mock_safe_ground_heading_rad = road_h;
    adapter.override_ground_z = true;
    adapter.mock_ground_z = 9.5f;

    adapter.warp_calls = 0;
    adapter.set_velocity_zero_calls = 0;
    adapter.set_vehicle_on_ground_calls = 0;
    toasts.clear();

    const EntityRef respawn_ped1{101, 0};
    adapter.player.alive = true;
    adapter.player.ped = respawn_ped1;
    adapter.player.in_vehicle = false;
    adapter.player.is_driver = false;
    adapter.player.speed_mps = 0.0f;
    adapter.player.position = {495.0f, 505.0f, 10.0f};
    brain.on_load_or_respawn(now);

    // Before 2.0 s settle expires, regroup must NOT fire.
    for (int i = 0; i < 5; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(adapter.warp_calls == 0, "no regroup before 2 s settle window");
    CHECK(toasts.empty(), "no regroup toast before 2 s settle window");

    // 2. After 2.0 s settle window, all 3 cars regroup neatly along road heading.
    for (int i = 0; i < 6; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(adapter.warp_calls == 3, "all 3 surviving cars teleported in-place");
    CHECK(adapter.set_velocity_zero_calls == 3, "velocity zeroed for 3 cars");
    CHECK(adapter.set_vehicle_on_ground_calls == 3, "set_vehicle_on_ground called for 3 cars");
    CHECK(distance_2d(adapter.entity_pos[vehs[0].a], adapter.entity_pos[vehs[1].a]) >= 7.0f, "spacing 0-1 >= 7.0 m");
    CHECK(distance_2d(adapter.entity_pos[vehs[1].a], adapter.entity_pos[vehs[2].a]) >= 7.0f, "spacing 1-2 >= 7.0 m");
    CHECK(std::fabs(adapter.entity_pos[vehs[0].a].z - 10.0f) < 0.05f, "ground Z applied (9.5 + 0.5)");
    CHECK(std::fabs(adapter.entity_heading[vehs[0].a] - road_h) < 0.01f, "road heading applied");
    CHECK(brain.unit(0).crew[0].a == drv0 && brain.unit(1).crew[0].a == drv1 && brain.unit(2).crew[0].a == drv2,
          "drivers preserved on regroup");
    CHECK(brain.unit(0).custom_name == "Alpha" && brain.unit(1).custom_name == "Bravo" &&
          brain.unit(2).custom_name == "Charlie", "custom_name preserved on regroup");
    CHECK(adapter.vehicle_parts_by_id[vehs[0].a] == parts[0] && adapter.vehicle_parts_by_id[vehs[1].a] == parts[1],
          "vehicle parts preserved on regroup");
    CHECK(brain.unit(0).is_holding_stay && brain.unit(1).is_holding_stay && brain.unit(2).is_holding_stay,
          "respawned cars stay in Hold");
    CHECK(!toasts.empty() && toasts.back() == "Regrouped 3 cars nearby. Drive off to roll (or press Follow).",
          "full regroup toast matches");

    // 4. Auto-resume on drive: on-foot keeps Hold; entering at < 1.5 m/s keeps Hold; >= 1.5 m/s resumes Clip A.
    for (int i = 0; i < 4; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(brain.unit(0).is_holding_stay, "staying on foot keeps cars in Hold");

    adapter.player.in_vehicle = true;
    adapter.player.is_driver = true;
    adapter.player.speed_mps = 0.5f;
    for (int i = 0; i < 4; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(brain.unit(0).is_holding_stay, "slow drive < 1.5 m/s keeps cars in Hold");

    adapter.player.speed_mps = 1.5f;
    for (int i = 0; i < 8; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(!brain.unit(0).is_holding_stay, "driving >= 1.5 m/s clears respawn Hold");
    CHECK(adapter.last_follow_target_ped_by_driver[drv0] == respawn_ped1,
          "auto-resume targets new player.ped handle");

    // 3. Wrecked vehicle: 1 of 3 destroyed/non-driveable -> only 2 move, toast reports 2/3.
    adapter.dead[vehs[2].a] = true;
    adapter.driveable[vehs[2].a] = false;
    const Vec3 wreck_pos = adapter.entity_pos[vehs[2].a];
    adapter.warp_calls = 0;
    toasts.clear();

    adapter.player.alive = false;
    now += 0.2; brain.tick(0.2, now);
    adapter.player.alive = true;
    adapter.player.ped = {102, 0};
    adapter.player.in_vehicle = false;
    adapter.player.is_driver = false;
    adapter.player.speed_mps = 0.0f;
    brain.on_load_or_respawn(now);
    for (int i = 0; i < 12; ++i) { now += 0.2; brain.tick(0.2, now); }

    CHECK(adapter.warp_calls == 2, "only 2 surviving cars move");
    CHECK(distance_3d(adapter.entity_pos[vehs[2].a], wreck_pos) < 0.01f, "wrecked car untouched");
    CHECK(!toasts.empty() && toasts.back() == "Fleet regrouped nearby (2/3). Drive off to roll (or press Follow).",
          "partial regroup toast reports 2/3");

    // 5. Manual Hold override clears respawn_parked_hold_ so driving leaves fleet parked.
    brain.set_fleet_hold(true);
    adapter.player.in_vehicle = true;
    adapter.player.is_driver = true;
    adapter.player.speed_mps = 10.0f;
    for (int i = 0; i < 6; ++i) { now += 0.2; brain.tick(0.2, now); }
    CHECK(brain.unit(0).is_holding_stay && brain.unit(1).is_holding_stay,
          "manual Hold overrides auto-resume");

    // 6. Empty fleet: dying and respawning emits no regroup calls or toast.
    MockAdapter empty_adapter;
    empty_adapter.player.valid = true;
    empty_adapter.player.alive = true;
    empty_adapter.player.ped = {200, 0};
    Diagnostics empty_diag(8, 0.0);
    ConvoyConfig empty_cfg;
    ConvoyBrain empty_brain(empty_adapter, empty_diag, empty_cfg);
    int empty_toasts = 0;
    empty_brain.set_notify_callback([&](const char*) { ++empty_toasts; });
    double enow = 0.0;
    empty_adapter.player.alive = false;
    enow += 0.2; empty_brain.tick(0.2, enow);
    empty_adapter.player.alive = true;
    empty_adapter.player.ped = {201, 0};
    empty_brain.on_load_or_respawn(enow);
    for (int i = 0; i < 12; ++i) { enow += 0.2; empty_brain.tick(0.2, enow); }
    CHECK(empty_adapter.warp_calls == 0, "empty fleet emits no regroup calls");
    CHECK(empty_toasts == 0, "empty fleet emits no regroup toast");

    // 7. Standoff Case A (node lands directly on player.position) and Case B (node 5 m ahead).
    auto run_standoff_case = [&](const char* label, const Vec3& player_pos, const Vec3& node_pos, float node_heading) {
        MockAdapter sa;
        sa.player.valid = true;
        sa.player.alive = true;
        sa.player.ped = {300, 0};
        sa.player.vehicle = {301, 0};
        sa.player.in_vehicle = true;
        sa.player.is_driver = true;
        sa.player.position = {0.0f, 100.0f, 0.0f};
        sa.player.heading_rad = 0.0f;
        sa.player.speed_mps = 10.0f;
        sa.override_safe_ground = true;
        sa.mock_safe_ground_pos = node_pos;
        sa.mock_safe_ground_heading_rad = node_heading;

        Diagnostics sdiag(8, 0.0);
        ConvoyConfig scfg;
        scfg.escort_vehicle_count = 3;
        scfg.formation_preset = FormationPreset::ColumnTrail;
        scfg.warp_enabled = false;
        scfg.slots[0].crew_count = 1;
        scfg.slots[1].crew_count = 1;
        scfg.slots[2].crew_count = 1;
        ConvoyBrain sbrain(sa, sdiag, scfg);
        double snow = 0.0;

        const EntityRef svehs[3] = {{9201, 0x1}, {9202, 0x1}, {9203, 0x1}};
        for (int i = 0; i < 3; ++i) {
            sa.exists[svehs[i].a] = true;
            sa.dead[svehs[i].a] = false;
            sa.driveable[svehs[i].a] = true;
            sa.locked[svehs[i].a] = false;
            sa.entity_pos[svehs[i].a] = {0.0f, 80.0f - static_cast<float>(i) * 15.0f, 0.0f};
            sa.nearby_vehicles = {svehs[i]};
            int slot = -1;
            CHECK(sbrain.adopt_closest_vehicle(snow, &slot) == AdoptResult::Adopted && slot == i, label);
        }
        for (int i = 0; i < 20; ++i) { snow += 0.2; sbrain.tick(0.2, snow); }

        sa.player.alive = false;
        snow += 0.2; sbrain.tick(0.2, snow);
        sa.player.alive = true;
        sa.player.ped = {310, 0};
        sa.player.in_vehicle = false;
        sa.player.is_driver = false;
        sa.player.speed_mps = 0.0f;
        sa.player.position = player_pos;
        sbrain.on_load_or_respawn(snow);
        for (int i = 0; i < 12; ++i) { snow += 0.2; sbrain.tick(0.2, snow); }

        for (int i = 0; i < 3; ++i) {
            CHECK(distance_2d(sa.entity_pos[svehs[i].a], player_pos) >= 8.0f, label);
            for (int j = i + 1; j < 3; ++j) {
                CHECK(distance_2d(sa.entity_pos[svehs[i].a], sa.entity_pos[svehs[j].a]) >= 7.0f, label);
            }
        }
    };

    // Case A: node directly on player.
    run_standoff_case("standoff Case A: node on player", {200.0f, 200.0f, 5.0f}, {200.0f, 200.0f, 5.0f}, 0.0f);
    // Case B: node 5.0 m ahead of player along heading 0 (+Y).
    run_standoff_case("standoff Case B: node 5m ahead", {200.0f, 200.0f, 5.0f}, {200.0f, 205.0f, 5.0f}, 0.0f);

    // 8. Full parked swap + lot clustering (3 close spots + 1 outlier > 25 m from seed).
    {
        MockAdapter pa;
        pa.player.valid = true;
        pa.player.alive = true;
        pa.player.ped = {400, 0};
        pa.player.vehicle = {401, 0};
        pa.player.in_vehicle = true;
        pa.player.is_driver = true;
        pa.player.position = {0.0f, 100.0f, 0.0f};
        pa.player.heading_rad = 0.0f;
        pa.player.speed_mps = 10.0f;
        pa.override_safe_ground = true;
        pa.mock_safe_ground_pos = {200.0f, 200.0f, 5.0f};
        pa.mock_safe_ground_heading_rad = 0.0f;

        Diagnostics pdiag(8, 0.0);
        ConvoyConfig pcfg;
        pcfg.escort_vehicle_count = 3;
        pcfg.formation_preset = FormationPreset::ColumnTrail;
        pcfg.warp_enabled = false;
        pcfg.slots[0].crew_count = 1;
        pcfg.slots[1].crew_count = 1;
        pcfg.slots[2].crew_count = 1;
        ConvoyBrain pbrain(pa, pdiag, pcfg);
        double pnow = 0.0;

        const EntityRef pvehs[3] = {{9301, 0x1}, {9302, 0x1}, {9303, 0x1}};
        const char* pnames[3] = {"LotA", "LotB", "LotC"};
        const std::vector<uint32_t> pparts[3] = {{101u}, {102u}, {103u}};
        for (int i = 0; i < 3; ++i) {
            pa.exists[pvehs[i].a] = true;
            pa.dead[pvehs[i].a] = false;
            pa.driveable[pvehs[i].a] = true;
            pa.locked[pvehs[i].a] = false;
            pa.entity_pos[pvehs[i].a] = {0.0f, 80.0f - static_cast<float>(i) * 15.0f, 0.0f};
            pa.vehicle_parts_by_id[pvehs[i].a] = pparts[i];
            pa.nearby_vehicles = {pvehs[i]};
            int slot = -1;
            CHECK(pbrain.adopt_closest_vehicle(pnow, &slot) == AdoptResult::Adopted && slot == i, "parked swap adopt");
            const_cast<ConvoyUnit&>(pbrain.unit(i)).custom_name = pnames[i];
        }
        for (int i = 0; i < 20; ++i) { pnow += 0.2; pbrain.tick(0.2, pnow); }
        const uint64_t pdrvs[3] = {pbrain.unit(0).crew[0].a, pbrain.unit(1).crew[0].a, pbrain.unit(2).crew[0].a};

        // 3 spots clustered near (212, 200, 7.0) + 1 outlier at (255, 200) (> 25 m from seed)
        // + 1 car 2 levels below player (dz = -6.5 m) ignored by scan
        // + 1 car 1 deck below seed (z = 3.5 -> |3.5 - 5.0| <= 2.5 passes scan, |3.5 - 7.0| = 3.5 > 2.5 excluded by cluster).
        const ParkedSpotCandidate spot0{{7001, 0x2}, {212.0f, 200.0f, 7.0f}, 0.5f};
        const ParkedSpotCandidate spot1{{7002, 0x2}, {216.0f, 200.0f, 6.5f}, 1.0f};
        const ParkedSpotCandidate spot2{{7003, 0x2}, {220.0f, 200.0f, 6.0f}, 1.5f};
        const ParkedSpotCandidate outlier{{7099, 0x2}, {255.0f, 200.0f, 7.0f}, 2.0f};
        const ParkedSpotCandidate below_scan{{7098, 0x2}, {212.0f, 200.0f, -1.5f}, 0.0f};
        const ParkedSpotCandidate below_deck{{7097, 0x2}, {214.0f, 200.0f, 3.5f}, 0.0f};
        pa.mock_parked_spots = {outlier, below_scan, below_deck, spot2, spot0, spot1};
        for (const auto& s : pa.mock_parked_spots) pa.exists[s.vehicle.a] = true;

        pa.player.alive = false;
        pnow += 0.2; pbrain.tick(0.2, pnow);
        pa.player.alive = true;
        pa.player.ped = {410, 0};
        pa.player.in_vehicle = false;
        pa.player.is_driver = false;
        pa.player.speed_mps = 0.0f;
        pa.player.position = {200.0f, 200.0f, 5.0f};
        pbrain.on_load_or_respawn(pnow);
        for (int i = 0; i < 12; ++i) { pnow += 0.2; pbrain.tick(0.2, pnow); }

        CHECK(pa.deleted_ambient_ids.size() == 3, "exactly 3 clustered ambient cars deleted");
        CHECK(pa.exists[outlier.vehicle.a], "outlier > 25 m from seed not deleted");
        CHECK(pa.exists[below_scan.vehicle.a], "car 2 levels below (dz = -6.5 m) ignored by scan");
        CHECK(pa.exists[below_deck.vehicle.a], "car 1 deck below seed (dz = -3.5 m) excluded by cluster");
        const ParkedSpotCandidate expected[3] = {spot0, spot1, spot2};
        for (int i = 0; i < 3; ++i) {
            CHECK(distance_3d(pa.entity_pos[pvehs[i].a], expected[i].position) < 0.01f, "escort placed at exact parked spot");
            CHECK(std::fabs(pa.entity_heading[pvehs[i].a] - expected[i].heading_rad) < 0.01f, "escort matches parked heading");
            CHECK(pbrain.unit(i).crew[0].a == pdrvs[i], "parked swap preserves driver");
            CHECK(pbrain.unit(i).custom_name == pnames[i], "parked swap preserves custom_name");
            CHECK(pa.vehicle_parts_by_id[pvehs[i].a] == pparts[i], "parked swap preserves parts");
            CHECK(pbrain.unit(i).is_holding_stay, "parked swap keeps Hold state");
        }
    }

    // 9. Partial swap + failed delete skip + non-overlapping road fallback.
    {
        MockAdapter fa;
        fa.player.valid = true;
        fa.player.alive = true;
        fa.player.ped = {500, 0};
        fa.player.vehicle = {501, 0};
        fa.player.in_vehicle = true;
        fa.player.is_driver = true;
        fa.player.position = {0.0f, 100.0f, 0.0f};
        fa.player.heading_rad = 0.0f;
        fa.player.speed_mps = 10.0f;
        fa.override_safe_ground = true;
        fa.mock_safe_ground_pos = {200.0f, 200.0f, 5.0f};
        fa.mock_safe_ground_heading_rad = 0.0f;

        Diagnostics fdiag(8, 0.0);
        ConvoyConfig fcfg;
        fcfg.escort_vehicle_count = 3;
        fcfg.formation_preset = FormationPreset::ColumnTrail;
        fcfg.warp_enabled = false;
        fcfg.slots[0].crew_count = 1;
        fcfg.slots[1].crew_count = 1;
        fcfg.slots[2].crew_count = 1;
        ConvoyBrain fbrain(fa, fdiag, fcfg);
        double fnow = 0.0;

        const EntityRef fvehs[3] = {{9401, 0x1}, {9402, 0x1}, {9403, 0x1}};
        for (int i = 0; i < 3; ++i) {
            fa.exists[fvehs[i].a] = true;
            fa.dead[fvehs[i].a] = false;
            fa.driveable[fvehs[i].a] = true;
            fa.locked[fvehs[i].a] = false;
            fa.entity_pos[fvehs[i].a] = {0.0f, 80.0f - static_cast<float>(i) * 15.0f, 0.0f};
            fa.nearby_vehicles = {fvehs[i]};
            int slot = -1;
            CHECK(fbrain.adopt_closest_vehicle(fnow, &slot) == AdoptResult::Adopted && slot == i, "partial swap adopt");
        }
        for (int i = 0; i < 20; ++i) { fnow += 0.2; fbrain.tick(0.2, fnow); }

        // 1 spot whose delete fails (closest) + 1 valid spot directly on the fallback line (200, 192).
        const ParkedSpotCandidate fail_spot{{8001, 0x2}, {200.0f, 190.0f, 5.0f}, 0.7f};
        const ParkedSpotCandidate ok_spot{{8002, 0x2}, {200.0f, 186.0f, 5.0f}, 0.9f};
        fa.mock_parked_spots = {fail_spot, ok_spot};
        fa.exists[fail_spot.vehicle.a] = true;
        fa.exists[ok_spot.vehicle.a] = true;
        fa.fail_delete_ambient_ids[fail_spot.vehicle.a] = true;

        const Vec3 player_pos{200.0f, 200.0f, 5.0f};
        fa.player.alive = false;
        fnow += 0.2; fbrain.tick(0.2, fnow);
        fa.player.alive = true;
        fa.player.ped = {510, 0};
        fa.player.in_vehicle = false;
        fa.player.is_driver = false;
        fa.player.speed_mps = 0.0f;
        fa.player.position = player_pos;
        fbrain.on_load_or_respawn(fnow);
        for (int i = 0; i < 12; ++i) { fnow += 0.2; fbrain.tick(0.2, fnow); }

        CHECK(fa.deleted_ambient_ids.size() == 1 && fa.deleted_ambient_ids[0] == ok_spot.vehicle.a,
              "only valid parked spot deleted");
        CHECK(distance_3d(fa.entity_pos[fvehs[0].a], ok_spot.position) < 0.01f,
              "escort 0 takes valid parked spot, skipping failed delete");
        CHECK(distance_2d(fa.entity_pos[fvehs[1].a], fail_spot.position) >= 1.0f &&
              distance_2d(fa.entity_pos[fvehs[2].a], fail_spot.position) >= 1.0f,
              "no escort placed on failed-delete spot");
        CHECK(distance_2d(fa.entity_pos[fvehs[1].a], player_pos) >= 8.0f &&
              distance_2d(fa.entity_pos[fvehs[2].a], player_pos) >= 8.0f,
              "fallback cars clear 8 m player standoff");
        CHECK(distance_2d(fa.entity_pos[fvehs[1].a], fa.entity_pos[fvehs[0].a]) >= 6.0f &&
              distance_2d(fa.entity_pos[fvehs[2].a], fa.entity_pos[fvehs[0].a]) >= 6.0f,
              "fallback cars clear 6 m from parked escort");
        CHECK(distance_2d(fa.entity_pos[fvehs[1].a], fa.entity_pos[fvehs[2].a]) >= 7.0f,
              "fallback cars keep >= 7 m gap");
    }
}

void test_busted_and_fade_regroup() {
    using namespace convoy;
    auto count_call = [](const std::vector<std::string>& log, const char* name) -> int {
        int n = 0;
        for (const auto& s : log) {
            if (s == name) ++n;
        }
        return n;
    };

    // 1. Busted / relocated fade (alive throughout) + pending spawn pause.
    {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.ped = {600, 0};
        adapter.player.vehicle = {601, 0};
        adapter.player.in_vehicle = true;
        adapter.player.is_driver = true;
        adapter.player.position = {0.0f, 0.0f, 0.0f};
        adapter.player.heading_rad = 0.0f;
        adapter.player.speed_mps = 12.0f;
        adapter.override_safe_ground = true;
        adapter.mock_safe_ground_pos = {500.0f, 0.0f, 5.0f};
        adapter.mock_safe_ground_heading_rad = 0.0f;

        Diagnostics diag(16, 0.0);
        ConvoyConfig cfg;
        cfg.escort_vehicle_count = 3;
        cfg.formation_preset = FormationPreset::ColumnTrail;
        cfg.warp_enabled = false;
        for (int i = 0; i < 4; ++i) cfg.slots[i].crew_count = 1;
        ConvoyBrain brain(adapter, diag, cfg);
        std::vector<std::string> toasts;
        brain.set_notify_callback([&](const char* msg) { toasts.emplace_back(msg); });
        double now = 0.0;

        const EntityRef vehs[3] = {{9501, 0x1}, {9502, 0x1}, {9503, 0x1}};
        for (int i = 0; i < 3; ++i) {
            adapter.exists[vehs[i].a] = true;
            adapter.dead[vehs[i].a] = false;
            adapter.driveable[vehs[i].a] = true;
            adapter.locked[vehs[i].a] = false;
            adapter.entity_pos[vehs[i].a] = {0.0f, -10.0f - static_cast<float>(i) * 10.0f, 0.0f};
            adapter.nearby_vehicles = {vehs[i]};
            int slot = -1;
            CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted && slot == i, "busted adopt");
        }
        for (int i = 0; i < 20; ++i) { now += 0.2; brain.tick(0.2, now); }
        for (int i = 0; i < 3; ++i) {
            CHECK(brain.unit(i).state == UnitState::Escorting, "busted 3 cars Escorting");
        }

        // Queue pending spawn in slot 3 to confirm spawner_.tick() pauses while fading.
        const EntityRef veh3{9504, 0x1};
        adapter.exists[veh3.a] = true;
        adapter.dead[veh3.a] = false;
        adapter.driveable[veh3.a] = true;
        adapter.locked[veh3.a] = false;
        adapter.entity_pos[veh3.a] = {0.0f, -45.0f, 0.0f};
        adapter.nearby_vehicles = {veh3};
        int slot3 = -1;
        CHECK(brain.adopt_closest_vehicle(now, &slot3) == AdoptResult::Adopted && slot3 == 3, "slot 3 pending spawn");
        CHECK(brain.unit(3).state == UnitState::Spawning, "slot 3 starts Spawning");

        // Fade starts at (0, 0) with player alive.
        adapter.call_log.clear();
        adapter.warp_calls = 0;
        toasts.clear();
        adapter.mock_fading = true;
        for (int i = 0; i < 3; ++i) { now += 0.2; brain.tick(0.2, now); }
        CHECK(count_call(adapter.call_log, "clear_ped_tasks") == 3, "fade stops Clip A once across 3 mounted units");
        CHECK(!brain.unit(0).is_holding_stay, "fade start does not set is_holding_stay");
        CHECK(brain.unit(3).state == UnitState::Spawning, "spawner_.tick() paused while fading");

        // Player relocated to (500, 0) and fade ends; must wait 1.5 s post-fade settle.
        adapter.player.position = {500.0f, 0.0f, 5.0f};
        adapter.player.in_vehicle = false;
        adapter.player.is_driver = false;
        adapter.player.speed_mps = 0.0f;
        adapter.mock_fading = false;
        for (int i = 0; i < 5; ++i) { now += 0.2; brain.tick(0.2, now); } // 1.0 s < 1.5 s
        CHECK(adapter.warp_calls == 0, "no Busted regroup before 1.5 s post-fade settle");

        for (int i = 0; i < 5; ++i) { now += 0.2; brain.tick(0.2, now); } // past 1.5 s
        CHECK(adapter.warp_calls >= 3, "Busted relocated fade regroups surviving cars");
        CHECK(distance_2d(adapter.entity_pos[vehs[0].a], {500.0f, 0.0f, 5.0f}) >= 8.0f, "regroup near (500, 0) with standoff");
        CHECK(brain.unit(0).is_holding_stay && brain.unit(1).is_holding_stay && brain.unit(2).is_holding_stay,
              "Busted regroup sets Hold");
        CHECK(!toasts.empty(), "Busted regroup emits toast");

        // Driving >= 1.5 m/s clears respawn_parked_hold_.
        adapter.player.in_vehicle = true;
        adapter.player.is_driver = true;
        adapter.player.speed_mps = 2.0f;
        for (int i = 0; i < 4; ++i) { now += 0.2; brain.tick(0.2, now); }
        CHECK(!brain.unit(0).is_holding_stay, "driving >= 1.5 m/s auto-resumes after Busted regroup");
    }

    // 2. Local same-spot fade (< 50 m): no regroup, no toast, Hold stays false, Clip A resumes.
    {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.ped = {610, 0};
        adapter.player.vehicle = {611, 0};
        adapter.player.in_vehicle = true;
        adapter.player.is_driver = true;
        adapter.player.position = {0.0f, 0.0f, 0.0f};
        adapter.player.heading_rad = 0.0f;
        adapter.player.speed_mps = 10.0f;

        Diagnostics diag(8, 0.0);
        ConvoyConfig cfg;
        cfg.escort_vehicle_count = 1;
        cfg.formation_preset = FormationPreset::ColumnTrail;
        cfg.warp_enabled = false;
        cfg.slots[0].crew_count = 1;
        ConvoyBrain brain(adapter, diag, cfg);
        int toasts = 0;
        brain.set_notify_callback([&](const char*) { ++toasts; });
        double now = 0.0;

        const EntityRef veh0{9511, 0x1};
        adapter.exists[veh0.a] = true;
        adapter.dead[veh0.a] = false;
        adapter.driveable[veh0.a] = true;
        adapter.locked[veh0.a] = false;
        adapter.entity_pos[veh0.a] = {0.0f, -12.0f, 0.0f};
        adapter.nearby_vehicles = {veh0};
        int slot = -1;
        CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted, "local fade adopt");
        for (int i = 0; i < 12; ++i) { now += 0.2; brain.tick(0.2, now); }
        const int chase_before = adapter.companion_follow_calls;

        adapter.warp_calls = 0;
        toasts = 0;
        adapter.mock_fading = true;
        now += 0.2; brain.tick(0.2, now);
        adapter.player.position = {15.0f, 0.0f, 0.0f};
        adapter.mock_fading = false;
        for (int i = 0; i < 12; ++i) { now += 0.2; brain.tick(0.2, now); }
        CHECK(adapter.warp_calls == 0, "local fade triggers no regroup");
        CHECK(toasts == 0, "local fade emits no toast");
        CHECK(!brain.unit(0).is_holding_stay, "local fade keeps is_holding_stay false");
        CHECK(adapter.companion_follow_calls > chase_before, "local fade resumes Clip A");
    }

    // 3. Wasted + fade combo: waits until fade clears AND both settle windows expire.
    {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.ped = {620, 0};
        adapter.player.vehicle = {621, 0};
        adapter.player.in_vehicle = true;
        adapter.player.is_driver = true;
        adapter.player.position = {0.0f, 0.0f, 0.0f};
        adapter.player.heading_rad = 0.0f;
        adapter.player.speed_mps = 10.0f;
        adapter.override_safe_ground = true;
        adapter.mock_safe_ground_pos = {500.0f, 0.0f, 5.0f};
        adapter.mock_safe_ground_heading_rad = 0.0f;

        Diagnostics diag(8, 0.0);
        ConvoyConfig cfg;
        cfg.escort_vehicle_count = 1;
        cfg.formation_preset = FormationPreset::ColumnTrail;
        cfg.warp_enabled = false;
        cfg.slots[0].crew_count = 1;
        ConvoyBrain brain(adapter, diag, cfg);
        double now = 0.0;

        const EntityRef veh0{9521, 0x1};
        adapter.exists[veh0.a] = true;
        adapter.dead[veh0.a] = false;
        adapter.driveable[veh0.a] = true;
        adapter.locked[veh0.a] = false;
        adapter.entity_pos[veh0.a] = {0.0f, -12.0f, 0.0f};
        adapter.nearby_vehicles = {veh0};
        int slot = -1;
        CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted, "wasted+fade adopt");
        for (int i = 0; i < 12; ++i) { now += 0.2; brain.tick(0.2, now); }

        adapter.warp_calls = 0;
        adapter.player.alive = false;
        adapter.mock_fading = true;
        now += 0.2; brain.tick(0.2, now);

        // Revive while still faded.
        adapter.player.alive = true;
        adapter.player.ped = {622, 0};
        adapter.player.position = {500.0f, 0.0f, 5.0f};
        adapter.player.in_vehicle = false;
        adapter.player.is_driver = false;
        adapter.player.speed_mps = 0.0f;
        brain.on_load_or_respawn(now);
        for (int i = 0; i < 12; ++i) { now += 0.2; brain.tick(0.2, now); }
        CHECK(adapter.warp_calls == 0, "wasted+fade does not regroup while still faded");

        adapter.mock_fading = false;
        for (int i = 0; i < 5; ++i) { now += 0.2; brain.tick(0.2, now); } // 1.0 s < 1.5 s post-fade settle
        CHECK(adapter.warp_calls == 0, "wasted+fade waits for post-fade settle");

        for (int i = 0; i < 6; ++i) { now += 0.2; brain.tick(0.2, now); } // past 1.5 s
        CHECK(adapter.warp_calls == 1, "wasted+fade regroups after fade and settle expire");
    }

    // 4. Empty fleet fade: 500 m relocation across fade emits no regroup or toast.
    {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.ped = {630, 0};
        adapter.player.position = {0.0f, 0.0f, 0.0f};
        Diagnostics diag(8, 0.0);
        ConvoyConfig cfg;
        ConvoyBrain brain(adapter, diag, cfg);
        int toasts = 0;
        brain.set_notify_callback([&](const char*) { ++toasts; });
        double now = 0.0;

        now += 0.2; brain.tick(0.2, now);
        adapter.mock_fading = true;
        now += 0.2; brain.tick(0.2, now);
        adapter.player.position = {500.0f, 0.0f, 0.0f};
        adapter.mock_fading = false;
        for (int i = 0; i < 12; ++i) { now += 0.2; brain.tick(0.2, now); }
        CHECK(adapter.warp_calls == 0, "empty fleet fade triggers no regroup");
        CHECK(toasts == 0, "empty fleet fade emits no toast");
    }

    // 5. Pre-fade pos hygiene: invalid player on fade-start uses last_valid_player_pos_, not (0, 0, 0).
    {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.ped = {640, 0};
        adapter.player.vehicle = {641, 0};
        adapter.player.in_vehicle = true;
        adapter.player.is_driver = true;
        adapter.player.position = {100.0f, 100.0f, 0.0f};
        adapter.player.heading_rad = 0.0f;
        adapter.player.speed_mps = 10.0f;

        Diagnostics diag(8, 0.0);
        ConvoyConfig cfg;
        cfg.escort_vehicle_count = 1;
        cfg.formation_preset = FormationPreset::ColumnTrail;
        cfg.warp_enabled = false;
        cfg.slots[0].crew_count = 1;
        ConvoyBrain brain(adapter, diag, cfg);
        double now = 0.0;

        const EntityRef veh0{9541, 0x1};
        adapter.exists[veh0.a] = true;
        adapter.dead[veh0.a] = false;
        adapter.driveable[veh0.a] = true;
        adapter.locked[veh0.a] = false;
        adapter.entity_pos[veh0.a] = {100.0f, 88.0f, 0.0f};
        adapter.nearby_vehicles = {veh0};
        int slot = -1;
        CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted, "pre-fade hygiene adopt");
        for (int i = 0; i < 12; ++i) { now += 0.2; brain.tick(0.2, now); }

        adapter.warp_calls = 0;
        adapter.player.valid = false;
        adapter.player.position = {0.0f, 0.0f, 0.0f};
        adapter.mock_fading = true;
        now += 0.2; brain.tick(0.2, now);

        adapter.player.valid = true;
        adapter.player.position = {110.0f, 100.0f, 0.0f}; // 10 m from (100,100), > 50 m from (0,0)
        adapter.mock_fading = false;
        for (int i = 0; i < 12; ++i) { now += 0.2; brain.tick(0.2, now); }
        CHECK(adapter.warp_calls == 0, "pre-fade hygiene uses last_valid_player_pos_, no false regroup");
    }

    // 6. pop filter predicate: 1..6 allowed, 0 / 7 / 8 rejected.
    CHECK(!is_allowed_parked_pop_type(0u), "pop=0 rejected");
    CHECK(is_allowed_parked_pop_type(1u), "pop=1 accepted");
    CHECK(is_allowed_parked_pop_type(5u), "pop=5 accepted");
    CHECK(is_allowed_parked_pop_type(6u), "pop=6 accepted");
    CHECK(!is_allowed_parked_pop_type(7u), "pop=7 (mission) rejected");
    CHECK(!is_allowed_parked_pop_type(8u), "pop=8 (delivery/scene) rejected");

    // 7. Manual debug trigger with 0 active cars.
    {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.ped = {700, 0};
        adapter.player.position = {0.0f, 0.0f, 0.0f};
        adapter.mock_parked_spots = {{{7101, 0x2}, {15.0f, 0.0f, 0.0f}, 0.0f}};
        adapter.exists[7101] = true;
        Diagnostics diag(8, 0.0);
        ConvoyConfig cfg;
        ConvoyBrain brain(adapter, diag, cfg);
        ConvoyController ctrl(brain, cfg);
        std::string toasted;
        brain.set_notify_callback([&](const char* msg) { toasted = msg; });
        const std::string res = ctrl.test_regroup_nearby();
        CHECK(res == "No active fleet cars to regroup.", "empty manual regroup message");
        CHECK(toasted == res, "empty manual regroup notifies user");
        CHECK(adapter.deleted_ambient_ids.empty(), "empty manual regroup deletes 0 cars");
        CHECK(!brain.is_fleet_holding(), "empty manual regroup leaves Hold false");
    }

    // 8. Manual debug trigger with 3 active cars and 3 valid spots + 1 failed-delete spot.
    {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.ped = {720, 0};
        adapter.player.vehicle = {721, 0};
        adapter.player.in_vehicle = true;
        adapter.player.is_driver = true;
        adapter.player.position = {0.0f, 0.0f, 0.0f};
        adapter.player.heading_rad = 0.0f;
        adapter.player.speed_mps = 10.0f;
        adapter.override_safe_ground = true;
        adapter.mock_safe_ground_pos = {0.0f, 0.0f, 0.0f};
        adapter.mock_safe_ground_heading_rad = 0.0f;

        Diagnostics diag(16, 0.0);
        ConvoyConfig cfg;
        cfg.escort_vehicle_count = 3;
        cfg.formation_preset = FormationPreset::ColumnTrail;
        cfg.warp_enabled = false;
        for (int i = 0; i < 3; ++i) cfg.slots[i].crew_count = 1;
        ConvoyBrain brain(adapter, diag, cfg);
        ConvoyController ctrl(brain, cfg);
        double now = 0.0;

        const EntityRef vehs[3] = {{9601, 0x1}, {9602, 0x1}, {9603, 0x1}};
        for (int i = 0; i < 3; ++i) {
            adapter.exists[vehs[i].a] = true;
            adapter.dead[vehs[i].a] = false;
            adapter.driveable[vehs[i].a] = true;
            adapter.locked[vehs[i].a] = false;
            adapter.entity_pos[vehs[i].a] = {0.0f, -15.0f - static_cast<float>(i) * 10.0f, 0.0f};
            adapter.nearby_vehicles = {vehs[i]};
            int slot = -1;
            CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted && slot == i, "manual regroup adopt");
        }
        for (int i = 0; i < 20; ++i) { now += 0.2; brain.tick(0.2, now); }

        const ParkedSpotCandidate s_fail{{7300, 0x2}, {10.0f, 0.0f, 0.0f}, 0.0f};
        const ParkedSpotCandidate s1{{7301, 0x2}, {14.0f, 0.0f, 0.0f}, 0.3f};
        const ParkedSpotCandidate s2{{7302, 0x2}, {18.0f, 0.0f, 0.0f}, 0.6f};
        const ParkedSpotCandidate s3{{7303, 0x2}, {22.0f, 0.0f, 0.0f}, 0.9f};
        adapter.mock_parked_spots = {s_fail, s1, s2, s3};
        for (const auto& s : adapter.mock_parked_spots) adapter.exists[s.vehicle.a] = true;
        adapter.fail_delete_ambient_ids[s_fail.vehicle.a] = true;

        std::string toasted;
        brain.set_notify_callback([&](const char* msg) { toasted = msg; });
        const std::string res = ctrl.test_regroup_nearby();
        CHECK(res == "Test regroup: replaced 3/3 (found 4, fallback 0, skipped 1).",
              "manual regroup reports exact counts");
        CHECK(toasted == res, "manual regroup toast matches status string");
        CHECK(brain.unit(0).is_holding_stay && brain.unit(1).is_holding_stay && brain.unit(2).is_holding_stay,
              "manual regroup sets Hold");
        CHECK(adapter.deleted_ambient_ids.size() == 3, "manual regroup deleted 3 ambient cars");

        // Driving >= 1.5 m/s clears respawn_parked_hold_.
        adapter.player.in_vehicle = true;
        adapter.player.is_driver = true;
        adapter.player.speed_mps = 2.0f;
        for (int i = 0; i < 4; ++i) { now += 0.2; brain.tick(0.2, now); }
        CHECK(!brain.unit(0).is_holding_stay, "manual regroup sets respawn_parked_hold_ for auto-resume");
    }

    // 9. Deferred same-frame DOES_ENTITY_EXIST regression: ref cleared -> replaced=3, fallback=0, skipped=0.
    {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.ped = {800, 0};
        adapter.player.vehicle = {801, 0};
        adapter.player.in_vehicle = true;
        adapter.player.is_driver = true;
        adapter.player.position = {0.0f, 0.0f, 0.0f};
        adapter.player.heading_rad = 0.0f;
        adapter.player.speed_mps = 10.0f;
        adapter.override_safe_ground = true;
        adapter.mock_safe_ground_pos = {0.0f, 0.0f, 0.0f};
        adapter.mock_safe_ground_heading_rad = 0.0f;
        adapter.keep_exists_after_ambient_delete = true;

        Diagnostics diag(16, 0.0);
        ConvoyConfig cfg;
        cfg.escort_vehicle_count = 3;
        cfg.formation_preset = FormationPreset::ColumnTrail;
        cfg.warp_enabled = false;
        for (int i = 0; i < 3; ++i) cfg.slots[i].crew_count = 1;
        ConvoyBrain brain(adapter, diag, cfg);
        ConvoyController ctrl(brain, cfg);
        double now = 0.0;

        const EntityRef vehs[3] = {{9701, 0x1}, {9702, 0x1}, {9703, 0x1}};
        for (int i = 0; i < 3; ++i) {
            adapter.exists[vehs[i].a] = true;
            adapter.dead[vehs[i].a] = false;
            adapter.driveable[vehs[i].a] = true;
            adapter.locked[vehs[i].a] = false;
            adapter.entity_pos[vehs[i].a] = {0.0f, -15.0f - static_cast<float>(i) * 10.0f, 0.0f};
            adapter.nearby_vehicles = {vehs[i]};
            int slot = -1;
            CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted && slot == i, "deferred delete adopt");
        }
        for (int i = 0; i < 20; ++i) { now += 0.2; brain.tick(0.2, now); }

        const ParkedSpotCandidate s1{{7401, 0x2}, {12.0f, 0.0f, 2.0f}, 0.4f};
        const ParkedSpotCandidate s2{{7402, 0x2}, {16.0f, 0.0f, 2.0f}, 0.8f};
        const ParkedSpotCandidate s3{{7403, 0x2}, {20.0f, 0.0f, 2.0f}, 1.2f};
        adapter.mock_parked_spots = {s1, s2, s3};
        for (const auto& s : adapter.mock_parked_spots) adapter.exists[s.vehicle.a] = true;

        const std::string res = ctrl.test_regroup_nearby();
        CHECK(res == "Test regroup: replaced 3/3 (found 3, fallback 0, skipped 0).",
              "deferred same-frame delete reports replaced 3/3");
        const ParkedSpotCandidate expected[3] = {s1, s2, s3};
        for (int i = 0; i < 3; ++i) {
            CHECK(adapter.exists[expected[i].vehicle.a], "ambient still exists synchronously in mock");
            CHECK(distance_3d(adapter.entity_pos[vehs[i].a], expected[i].position) < 0.01f,
                  "escort lands at exact saved spot pos");
            CHECK(std::fabs(adapter.entity_heading[vehs[i].a] - expected[i].heading_rad) < 0.01f,
                  "escort lands at exact saved spot heading");
        }
    }

    // 10. kMaxSkippedDeletes = 3 cap: 10 failing spots stop after 3 attempts, fallback clears 8 m standoff.
    {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.ped = {820, 0};
        adapter.player.vehicle = {821, 0};
        adapter.player.in_vehicle = true;
        adapter.player.is_driver = true;
        adapter.player.position = {0.0f, 0.0f, 0.0f};
        adapter.player.heading_rad = 0.0f;
        adapter.player.speed_mps = 10.0f;
        adapter.override_safe_ground = true;
        adapter.mock_safe_ground_pos = {0.0f, 0.0f, 0.0f};
        adapter.mock_safe_ground_heading_rad = 0.0f;

        Diagnostics diag(16, 0.0);
        ConvoyConfig cfg;
        cfg.escort_vehicle_count = 3;
        cfg.formation_preset = FormationPreset::ColumnTrail;
        cfg.warp_enabled = false;
        for (int i = 0; i < 3; ++i) cfg.slots[i].crew_count = 1;
        ConvoyBrain brain(adapter, diag, cfg);
        ConvoyController ctrl(brain, cfg);
        double now = 0.0;

        const EntityRef vehs[3] = {{9801, 0x1}, {9802, 0x1}, {9803, 0x1}};
        for (int i = 0; i < 3; ++i) {
            adapter.exists[vehs[i].a] = true;
            adapter.dead[vehs[i].a] = false;
            adapter.driveable[vehs[i].a] = true;
            adapter.locked[vehs[i].a] = false;
            adapter.entity_pos[vehs[i].a] = {0.0f, -15.0f - static_cast<float>(i) * 10.0f, 0.0f};
            adapter.nearby_vehicles = {vehs[i]};
            int slot = -1;
            CHECK(brain.adopt_closest_vehicle(now, &slot) == AdoptResult::Adopted && slot == i, "skip cap adopt");
        }
        for (int i = 0; i < 20; ++i) { now += 0.2; brain.tick(0.2, now); }

        for (int i = 0; i < 10; ++i) {
            const uint64_t id = 7500u + static_cast<uint64_t>(i);
            adapter.mock_parked_spots.push_back(
                ParkedSpotCandidate{{id, 0x2}, {10.0f + static_cast<float>(i) * 2.2f, 0.0f, 0.0f}, 0.0f});
            adapter.exists[id] = true;
            adapter.fail_delete_ambient_ids[id] = true;
        }

        const std::string res = ctrl.test_regroup_nearby();
        CHECK(adapter.delete_ambient_attempts == 3, "kMaxSkippedDeletes caps delete attempts at 3");
        CHECK(res == "Test regroup: replaced 0/3 (found 10, fallback 3, skipped 3).",
              "skip cap reports exact counts");
        for (int i = 0; i < 3; ++i) {
            CHECK(distance_2d(adapter.entity_pos[vehs[i].a], {0.0f, 0.0f, 0.0f}) >= 8.0f,
                  "fallback car clears >= 8.0 m player standoff after cap");
        }
    }
}

void test_phase4_standstill_gap_and_traffic_mood() {
    using namespace convoy;

    MockAdapter adapter;
    adapter.player.valid = true;
    adapter.player.alive = true;
    adapter.player.ped = {1, 0};
    adapter.player.vehicle = {2, 0};
    adapter.player.in_vehicle = true;
    adapter.player.is_driver = true;
    adapter.player.position = {0.0f, 0.0f, 0.0f};
    adapter.player.heading_rad = 0.0f;
    adapter.player.speed_mps = 8.0f;

    Diagnostics diag(32, 0.0);
    ConvoyConfig cfg;
    cfg.escort_vehicle_count = 1;
    cfg.formation_preset = FormationPreset::ColumnTrail;
    cfg.min_distance_m = 8.0f;
    cfg.slots[0].crew_count = 1;

    DrivingCallRecorder trace;
    DrivingController dc(adapter, cfg, trace);

    std::vector<ConvoyUnit> units(1);
    units[0].slot_index = 0;
    units[0].state = UnitState::Escorting;
    units[0].vehicle = {100, 0};
    units[0].crew[0] = {200, 0};
    adapter.exists[100] = true;
    adapter.exists[200] = true;

    double now = 0.0;
    // Initial Clip A dispatch in Calm: uses exact config_.min_distance_m (8.0 m), racing off.
    dc.refresh_vehicle_escort(units[0], adapter.player, units, now);
    const int initial_chase_calls = adapter.companion_follow_calls;
    CHECK(dc.traffic_mood() == TrafficMood::Calm, "starts in Calm mood");
    CHECK(near(dc.effective_companion_chase_distance_m(), 8.0f), "Calm uses exact min_distance_m (8.0 m)");
    CHECK(!adapter.vehicle_racing[100], "Calm forces racing false");
    CHECK(near(adapter.last_chase_ideal_dist_by_driver[200], 8.0f), "initial dispatch uses 8.0 m in Calm");

    // 1. Standstill enter (< 1.0 m/s for >= 0.5 s), tight target (2.0 m), and exit (>= 2.5 m/s).
    adapter.player.speed_mps = 0.5f;
    now += 0.2; dc.update_traffic_mood(adapter.player, units, 0.2, now, &diag);
    now += 0.2; dc.update_traffic_mood(adapter.player, units, 0.2, now, &diag);
    CHECK(!dc.is_standstill_active(), "standstill not active before 0.5 s");
    now += 0.2; dc.update_traffic_mood(adapter.player, units, 0.2, now, &diag);
    CHECK(dc.is_standstill_active(), "standstill activates at >= 0.5 s");
    CHECK(near(dc.effective_companion_chase_distance_m(), 2.0f), "standstill tightens to 2.0 m (8 -> 2 m)");
    CHECK(near(adapter.last_chase_ideal_dist_by_driver[200], 2.0f), "pursuit distance updated to 2.0 m");
    CHECK(!adapter.vehicle_racing[100], "standstill forces racing false");

    // Standstill target stays 2.0 m when min_distance_m > 2.0 m, and clamps to 1.0 m when min_distance_m = 1.0 m.
    cfg.min_distance_m = 12.0f;
    dc.update_companion_chase_distance(units);
    CHECK(near(adapter.last_chase_ideal_dist_by_driver[200], 2.0f), "standstill tightens 12.0 m -> 2.0 m");
    cfg.min_distance_m = 1.0f;
    dc.update_companion_chase_distance(units);
    CHECK(near(adapter.last_chase_ideal_dist_by_driver[200], 1.0f), "standstill clamps <= min_distance_m (1.0 m)");
    cfg.min_distance_m = 8.0f;
    dc.update_companion_chase_distance(units);

    // Stay in standstill across 1.0..1.49 m/s hysteresis band; exit at >= 1.5 m/s.
    adapter.player.speed_mps = 1.2f;
    now += 0.2; dc.update_traffic_mood(adapter.player, units, 0.2, now, &diag);
    CHECK(dc.is_standstill_active(), "standstill holds in 1.0..1.49 m/s band");
    adapter.player.speed_mps = 1.5f;
    now += 0.2; dc.update_traffic_mood(adapter.player, units, 0.2, now, &diag);
    CHECK(!dc.is_standstill_active(), "standstill exits at >= 1.5 m/s");
    CHECK(near(adapter.last_chase_ideal_dist_by_driver[200], 8.0f), "exit standstill restores Calm 8.0 m");

    // 2. Steady 90-degree corner at 12.0 m/s does NOT trigger Cut-Up.
    adapter.player.speed_mps = 12.0f;
    for (int i = 0; i < 15; ++i) {
        adapter.player.heading_rad = normalize_rad(adapter.player.heading_rad + 0.10f);
        now += 0.2;
        dc.update_traffic_mood(adapter.player, units, 0.2, now, &diag);
    }
    CHECK(dc.traffic_mood() == TrafficMood::Calm, "steady 90-deg corner keeps Calm");

    // 3. Left-right weaving reversal at >= 10.0 m/s triggers Cut-Up and tightens distance (8.0 -> 6.0 m).
    adapter.player.heading_rad = normalize_rad(adapter.player.heading_rad + 0.08f); // +0.4 rad/s
    now += 0.2; dc.update_traffic_mood(adapter.player, units, 0.2, now, &diag);
    adapter.player.heading_rad = normalize_rad(adapter.player.heading_rad - 0.08f); // -0.4 rad/s
    now += 0.2; dc.update_traffic_mood(adapter.player, units, 0.2, now, &diag);
    CHECK(dc.traffic_mood() == TrafficMood::CutUp, "left-right weave reversal triggers Cut-Up");
    CHECK(adapter.vehicle_racing[100], "Cut-Up sets racing true");
    CHECK(near(adapter.last_chase_ideal_dist_by_driver[200], 6.0f), "Cut-Up tightens 8.0 m -> 6.0 m");

    // Cut-Up floors at 4.0 m for min_distance_m=5.0 and never widens min_distance_m=1.0.
    cfg.min_distance_m = 5.0f;
    dc.update_companion_chase_distance(units);
    CHECK(near(adapter.last_chase_ideal_dist_by_driver[200], 4.0f), "Cut-Up floors at 4.0 m when min_distance_m=5.0");
    cfg.min_distance_m = 1.0f;
    dc.update_companion_chase_distance(units);
    CHECK(near(adapter.last_chase_ideal_dist_by_driver[200], 1.0f), "Cut-Up never widens min_distance_m=1.0");
    cfg.min_distance_m = 8.0f;
    dc.update_companion_chase_distance(units);

    // 4. High speed triggers Cut-Up and 3.0 s dwell prevents rapid flipping near 14.0 m/s.
    dc.reset_traffic_mood();
    adapter.player.speed_mps = 22.0f;
    now += 0.2; dc.update_traffic_mood(adapter.player, units, 0.2, now, &diag);
    CHECK(dc.traffic_mood() == TrafficMood::CutUp, "speed >= 20.0 m/s triggers Cut-Up");
    adapter.player.speed_mps = 14.0f;
    for (int i = 0; i < 14; ++i) { // 2.8 s
        now += 0.2;
        dc.update_traffic_mood(adapter.player, units, 0.2, now, &diag);
    }
    CHECK(dc.traffic_mood() == TrafficMood::CutUp, "Cut-Up holds before 3.0 s dwell at 14.0 m/s");
    now += 0.25; dc.update_traffic_mood(adapter.player, units, 0.25, now, &diag);
    CHECK(dc.traffic_mood() == TrafficMood::Calm, "returns to Calm after >= 3.0 s dwell");

    // 5. Heading wraparound (359 deg -> 1 deg) does NOT cause a false yaw spike.
    adapter.player.speed_mps = 12.0f;
    adapter.player.heading_rad = deg_to_rad(359.0f);
    now += 0.2; dc.update_traffic_mood(adapter.player, units, 0.2, now, &diag);
    adapter.player.heading_rad = deg_to_rad(1.0f);
    now += 0.2; dc.update_traffic_mood(adapter.player, units, 0.2, now, &diag);
    adapter.player.heading_rad = deg_to_rad(359.0f);
    now += 0.2; dc.update_traffic_mood(adapter.player, units, 0.2, now, &diag);
    CHECK(dc.traffic_mood() == TrafficMood::Calm, "359->1 deg wraparound causes no false Cut-Up");

    // 6. dt_s <= 0 ignored and large dt_s stall spike clamped to 0.25 s.
    adapter.player.speed_mps = 0.0f;
    now += 0.0; dc.update_traffic_mood(adapter.player, units, 0.0, now, &diag);
    CHECK(!dc.is_standstill_active(), "dt_s == 0 ignored");
    now += 5.0; dc.update_traffic_mood(adapter.player, units, 5.0, now, &diag);
    CHECK(!dc.is_standstill_active(), "large dt_s=5.0 clamped to 0.25 s (< 0.5 s standstill delay)");
    now += 0.25; dc.update_traffic_mood(adapter.player, units, 0.25, now, &diag);
    CHECK(dc.is_standstill_active(), "second clamped 0.25 s reaches 0.5 s standstill threshold");

    // 7. Full reset on player leaving vehicle.
    adapter.player.in_vehicle = false;
    now += 0.2; dc.update_traffic_mood(adapter.player, units, 0.2, now, &diag);
    CHECK(!dc.is_standstill_active() && dc.traffic_mood() == TrafficMood::Calm, "exit vehicle resets mood and standstill");

    // 8. Full reset on hold and dismiss via ConvoyBrain, with zero extra TASK_VEHICLE_CHASE dispatches.
    CHECK(adapter.companion_follow_calls == initial_chase_calls, "mood/standstill updates never re-dispatch TASK_VEHICLE_CHASE");

    // 9. Standstill TASK_VEHICLE_DRIVE_TO_COORD pull-up (9..45 m), throttling, and green-light resume.
    {
        MockAdapter pa;
        pa.player.valid = true;
        pa.player.alive = true;
        pa.player.ped = {1, 0};
        pa.player.vehicle = {2, 0};
        pa.player.in_vehicle = true;
        pa.player.is_driver = true;
        pa.player.position = {0.0f, 0.0f, 0.0f};
        pa.player.heading_rad = 0.0f;
        pa.player.speed_mps = 0.0f;

        ConvoyConfig pcfg;
        pcfg.escort_vehicle_count = 3;
        pcfg.formation_preset = FormationPreset::ColumnTrail;
        pcfg.min_distance_m = 8.0f;
        for (int i = 0; i < 3; ++i) pcfg.slots[i].crew_count = 1;

        Diagnostics pdiag(32, 0.0);
        DrivingCallRecorder ptrace;
        DrivingController pdc(pa, pcfg, ptrace);

        std::vector<ConvoyUnit> punits(3);
        for (int i = 0; i < 3; ++i) {
            punits[i].slot_index = i;
            punits[i].state = UnitState::Escorting;
            punits[i].vehicle = {100u + static_cast<uint64_t>(i), 0};
            punits[i].crew[0] = {200u + static_cast<uint64_t>(i), 0};
            punits[i].active_drive_kind = ActiveDriveKind::CompanionChase;
            pa.exists[punits[i].vehicle.a] = true;
            pa.exists[punits[i].crew[0].a] = true;
        }
        // slot 0: 14 m behind player (eligible), slot 1: 6.5 m behind slot 0 (too close <= 7 m), slot 2: 50 m behind slot 1 (too far)
        pa.entity_pos[100] = {0.0f, -14.0f, 0.0f};
        pa.entity_pos[101] = {0.0f, -20.5f, 0.0f};
        pa.entity_pos[102] = {0.0f, -70.5f, 0.0f};
        pa.entity_speed[100] = 0.0f;
        pa.entity_speed[101] = 0.0f;
        pa.entity_speed[102] = 0.0f;

        double t = 0.0;
        pdc.update_pack_order(pa.player, punits, t);
        // Enter standstill (>= 0.5 s at < 1.0 m/s)
        for (int i = 0; i < 3; ++i) {
            t += 0.2;
            pdc.update_traffic_mood(pa.player, punits, 0.2, t, &pdiag);
        }
        CHECK(pdc.is_standstill_active(), "pull-up test enters standstill");
        CHECK(pa.drive_to_coord_calls == 1, "only 14 m unit gets pull-up (6.5 m and 50 m skipped)");
        CHECK(pa.last_drive_to_coord_style == 0x104087u, "pull-up uses verified traffic style 0x104087u");
        CHECK(near(pa.last_drive_to_coord_speed, 6.0f), "pull-up uses 6.0 m/s cruise speed");
        CHECK(near(pa.last_drive_to_coord_stop_radius, 0.5f), "pull-up uses 0.5 m stop radius");
        CHECK(near(pa.last_drive_to_coord_dest.x, 0.0f) && near(pa.last_drive_to_coord_dest.y, -6.0f),
              "pull-up target is 6.0 m behind leader along approach line");
        CHECK(punits[0].standstill_pullup_active && !punits[1].standstill_pullup_active && !punits[2].standstill_pullup_active,
              "only slot 0 marked standstill_pullup_active");

        // Leader shift < 2.5 m does not refresh.
        pa.player.position = {0.0f, 1.5f, 0.0f};
        t += 2.0; pdc.update_traffic_mood(pa.player, punits, 0.2, t, &pdiag);
        CHECK(pa.drive_to_coord_calls == 1, "leader shift < 2.5 m does not refresh pull-up");

        // Leader shift >= 2.5 m blocked during 1.5 s cooldown, then allowed up to max 3 dispatches.
        pa.player.position = {0.0f, 3.0f, 0.0f}; // +3.0 m from original 0.0
        t += 0.2; pdc.update_traffic_mood(pa.player, punits, 0.2, t, &pdiag);
        CHECK(pa.drive_to_coord_calls == 2, "leader shift >= 2.5 m refreshes pull-up after cooldown");
        pa.player.position = {0.0f, 6.0f, 0.0f};
        t += 0.2; pdc.update_traffic_mood(pa.player, punits, 0.2, t, &pdiag);
        CHECK(pa.drive_to_coord_calls == 2, "refresh blocked during 1.5 s cooldown");
        t += 1.6; pdc.update_traffic_mood(pa.player, punits, 0.2, t, &pdiag);
        CHECK(pa.drive_to_coord_calls == 3, "3rd pull-up dispatch allowed after cooldown");
        pa.player.position = {0.0f, 10.0f, 0.0f};
        t += 2.0; pdc.update_traffic_mood(pa.player, punits, 0.2, t, &pdiag);
        CHECK(pa.drive_to_coord_calls == 3, "pull-up capped at max 3 dispatches per stop");

        // Standstill exit at >= 1.5 m/s clears pull-up and immediately resumes Clip A TASK_VEHICLE_CHASE.
        const int chase_before_exit = pa.companion_follow_calls;
        pa.player.speed_mps = 1.5f;
        t += 0.2; pdc.update_traffic_mood(pa.player, punits, 0.2, t, &pdiag);
        CHECK(!pdc.is_standstill_active(), "pull-up test exits standstill at 1.5 m/s");
        CHECK(!punits[0].standstill_pullup_active && punits[0].standstill_pullup_count == 0,
              "pull-up state cleared on standstill exit");
        CHECK(pa.companion_follow_calls == chase_before_exit + 1,
              "standstill exit immediately resumes Clip A TASK_VEHICLE_CHASE");
        CHECK(near(punits[0].last_sent_pursuit_dist_m, 8.0f),
              "last_sent_pursuit_dist_m reset and re-synced on resume");
    }

    ConvoyBrain brain(adapter, diag, cfg);
    adapter.player.in_vehicle = true;
    adapter.player.speed_mps = 22.0f;
    brain.tick(0.2, now + 0.2);
    brain.set_fleet_hold(true);
    CHECK(!brain.is_standstill_active() && brain.traffic_mood() == TrafficMood::Calm, "hold resets mood and standstill");
    brain.dismiss_all(now + 0.4);
    CHECK(!brain.is_standstill_active() && brain.traffic_mood() == TrafficMood::Calm, "dismiss resets mood and standstill");
}

void test_phase5_combat_escort() {
    using namespace convoy;

    // 1. Verified constants & joaat("COP")
    CHECK(kWeaponUnarmedHash == 0x5595784Fu, "unarmed holster hash matches Kerosene 0x5595784Fu");
    CHECK(kCopRelGroupHash == joaat_hash("cop"), "joaat_hash is case-insensitive for COP");
    CHECK(loadout_weapon_key(CombatLoadout::Pistol) == 0x5875B5DCu, "Pistol loadout maps to Klose K17");
    CHECK(loadout_weapon_key(CombatLoadout::Assault) == 0x5DD5E66Du, "Assault loadout maps to Kozlov KZ-59");
    CHECK(loadout_weapon_key(CombatLoadout::Launcher) == 0x1FEF3CBDu, "Launcher loadout maps to Hauners H-AT RPG");

    // 2. Cop-model rejection (deleted, not assigned, Phase5: COP_BLOCKED logged)
    {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.ped = {1, 0};
        adapter.player.position = {0.0f, 0.0f, 0.0f};
        adapter.spawn_next_ped_as_cop = true;

        Diagnostics diag(64, 0.0);
        std::vector<std::string> logs;
        diag.set_sink([&](LogLevel, const std::string& line) { logs.push_back(line); });

        ConvoyConfig cfg;
        cfg.escort_vehicle_count = 1;
        cfg.slots[0].crew_count = 1;
        ConvoyBrain brain(adapter, diag, cfg);
        brain.deploy_all(0.0);
        for (int i = 0; i < 6; ++i) brain.tick(0.2, 0.2 * (i + 1));

        CHECK(!brain.unit(0).crew[0].valid(), "cop ped rejected and not assigned to crew");
        CHECK(adapter.deleted_count >= 1, "cop ped deleted on spawn");
        bool saw_cop_blocked = false;
        for (const auto& l : logs) {
            if (l.find("Phase5: COP_BLOCKED") != std::string::npos) saw_cop_blocked = true;
        }
        CHECK(saw_cop_blocked, "logs Phase5: COP_BLOCKED on cop ped rejection");
    }

    // 3. One-shot arming, holster toggle, loadout re-arm, wanted-level transitions, and ROE filtering
    {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.ped = {1, 0};
        adapter.player.position = {0.0f, 0.0f, 0.0f};
        adapter.story_lead = {200, 0};
        adapter.exists[200] = true;
        adapter.dead[200] = false;

        Diagnostics diag(64, 0.0);
        int wanted_log_count = 0;
        int engage_log_count = 0;
        bool saw_law_strip = false;
        bool saw_arm_queued = false;
        diag.set_sink([&](LogLevel, const std::string& line) {
            if (line.find("Phase5: WANTED") != std::string::npos) ++wanted_log_count;
            if (line.find("Phase5: THREAT_ENGAGE") != std::string::npos) ++engage_log_count;
            if (line.find("Phase5: LAW_STRIPPED") != std::string::npos) saw_law_strip = true;
            if (line.find("Phase5: ARM_QUEUED") != std::string::npos) saw_arm_queued = true;
        });

        ConvoyConfig cfg;
        cfg.escort_vehicle_count = 1;
        cfg.slots[0].crew_count = 1;
        cfg.roe_posture = RoePosture::Passive;
        cfg.combat_loadout = CombatLoadout::Assault;
        ConvoyBrain brain(adapter, diag, cfg);
        ConvoyController controller(brain, cfg);

        double now = 0.0;
        brain.deploy_all(now);
        for (int i = 0; i < 6; ++i) { now += 0.2; brain.tick(0.2, now); }
        CHECK(brain.unit(0).crew[0].valid(), "non-cop ped assigned to crew");
        CHECK(saw_law_strip && saw_arm_queued, "logs LAW_STRIPPED and ARM_QUEUED on spawn");
        CHECK(adapter.arm_calls == 1, "one-shot arming called exactly once on spawn");
        CHECK(adapter.last_armed_weapon == kWeaponDriverPistolHash, "driver seat arms Klose K17 pistol (0x5875B5DC)");
        CHECK(adapter.influences_wanted_calls >= 1, "escort vehicle enables SET_VEHICLE_INFLUENCES_WANTED_LEVEL");

        // Tick repeatedly: must NOT re-arm per tick.
        for (int i = 0; i < 10; ++i) { now += 0.2; brain.tick(0.2, now); }
        CHECK(adapter.arm_calls == 1, "no per-tick re-arm spam");

        // Holster toggle via controller
        controller.set_weapons_holstered(true);
        CHECK(cfg.weapons_holstered && adapter.holster_calls == 1 && adapter.last_holstered_state, "holster sets unarmed state");
        controller.set_weapons_holstered(false);
        CHECK(!cfg.weapons_holstered && adapter.holster_calls == 2 && !adapter.last_holstered_state, "unholster clears unarmed state");

        // Changing loadout re-arms active driver with pistol (0x5875B5DC) for drive-by compatibility.
        controller.set_combat_loadout(CombatLoadout::Shotgun);
        CHECK(adapter.arm_calls == 2 && adapter.last_armed_weapon == kWeaponDriverPistolHash,
              "loadout change keeps driver on Klose K17 pistol");

        // Threat & wanted filtering
        EntityRef dead_ped{301, 0};
        adapter.exists[301] = true; adapter.dead[301] = true;
        EntityRef cop_ped{302, 0};
        adapter.exists[302] = true; adapter.dead[302] = false; adapter.cop_peds[302] = true;
        EntityRef guard_ped = brain.unit(0).crew[0];
        adapter.threats = {adapter.story_lead, guard_ped, dead_ped, cop_ped};

        // Passive ignores all threats even when wanted > 0.
        adapter.mock_wanted_level = 2;
        const int wanted_before = wanted_log_count;
        now += 0.2; brain.tick(0.2, now);
        CHECK(wanted_log_count == wanted_before + 1, "wanted level change logs once on transition");
        now += 0.2; brain.tick(0.2, now);
        CHECK(wanted_log_count == wanted_before + 1, "unchanged wanted level does not spam logs");

        // Calm (wanted == 0) + Defensive: cop ped filtered out, story lead/fleet/dead skipped.
        adapter.mock_wanted_level = 0;
        controller.set_roe_posture(RoePosture::Defensive);
        now += 0.2; brain.tick(0.2, now);
        CHECK(brain.unit(0).state != UnitState::CombatOnFoot && brain.unit(0).state != UnitState::CombatInVehicle,
              "calm cop, dead ped, story lead, and fleet crew ignored in Defensive");

        // Wanted > 0 + Defensive: engages cop ped and logs THREAT_ENGAGE once.
        adapter.mock_wanted_level = 3;
        const int engage_before = engage_log_count;
        now += 0.2; brain.tick(0.2, now); // Escorting -> CombatInVehicle
        now += 0.2; brain.tick(0.2, now); // Engage threat
        CHECK(engage_log_count == engage_before + 1, "logs THREAT_ENGAGE on hostile cop while wanted");
        now += 0.2; brain.tick(0.2, now);
        CHECK(engage_log_count == engage_before + 1, "same threat does not spam THREAT_ENGAGE");
    }
}

void test_phase5_v2_regressions() {
    using namespace convoy;

    // 1. Per-unit threat tracking, >=2.5s cooldown, immediate re-task on target change, driveby_native switch.
    {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.in_vehicle = true;
        adapter.player.is_driver = true;
        adapter.player.ped = {1, 0};
        adapter.player.vehicle = {2, 0};
        adapter.player.speed_mps = 12.0f;
        adapter.exists[1] = true;
        adapter.exists[2] = true;

        Diagnostics diag(128, 0.0);
        int engage_logs = 0;
        int follow_combat_logs = 0;
        int shoot_check_logs = 0;
        int guard_dead_logs = 0;
        bool saw_shooting_1 = false;
        bool saw_guard_dead_surv1 = false;
        bool saw_guard_dead_surv0 = false;
        diag.set_sink([&](LogLevel, const std::string& line) {
            if (line.find("Phase5: THREAT_ENGAGE") != std::string::npos) ++engage_logs;
            if (line.find("Phase5: FOLLOW_COMBAT") != std::string::npos) ++follow_combat_logs;
            if (line.find("Phase5: SHOOT_CHECK") != std::string::npos) {
                ++shoot_check_logs;
                if (line.find("shooting=1") != std::string::npos) saw_shooting_1 = true;
            }
            if (line.find("Phase5: GUARD_DEAD") != std::string::npos) {
                ++guard_dead_logs;
                if (line.find("surviving_crew=1") != std::string::npos) saw_guard_dead_surv1 = true;
                if (line.find("surviving_crew=0") != std::string::npos) saw_guard_dead_surv0 = true;
            }
        });

        ConvoyConfig cfg;
        cfg.escort_vehicle_count = 2;
        cfg.slots[0].crew_count = 2;
        cfg.slots[1].crew_count = 1;
        cfg.roe_posture = RoePosture::Defensive;
        cfg.vehicle_driveby = true;
        cfg.driveby_native = "drive_by";
        cfg.combat_loadout = CombatLoadout::Assault;
        cfg.chase_hostile_vehicles = false;
        cfg.veh_auto_replace_wrecked = false;

        ConvoyBrain brain(adapter, diag, cfg);
        double now = 0.0;
        brain.deploy_all(now);
        for (int i = 0; i < 20; ++i) { now += 0.2; brain.tick(0.2, now); }

        CHECK(adapter.last_armed_by_crew[0] == kWeaponDriverPistolHash, "driver crew=0 armed with Klose K17");
        CHECK(adapter.last_armed_by_crew[1] == loadout_weapon_key(CombatLoadout::Assault), "passenger crew=1 armed with loadout weapon");
        CHECK(brain.unit(0).state == UnitState::Escorting && brain.unit(1).state == UnitState::Escorting,
              "both slots enter Escorting");

        // Two distinct threats: slot 0 & slot 1 must not ping-pong shared threat state.
        EntityRef threat_a{901, 0};
        EntityRef threat_b{902, 0};
        adapter.exists[901] = true; adapter.dead[901] = false; adapter.cop_peds[901] = true;
        adapter.exists[902] = true; adapter.dead[902] = false; adapter.cop_peds[902] = true;
        adapter.mock_wanted_level = 3;
        adapter.threats = {threat_a};

        const ActiveDriveKind prior_kind = brain.unit(0).active_drive_kind;
        const EntityRef prior_target = brain.unit(0).active_drive_target;
        const int drive_by_before = adapter.drive_by_native_calls;
        const int reg_before = adapter.register_target_calls;

        // Enter CombatInVehicle & fire initial tasks on both slots (preserving drive tracking).
        for (int i = 0; i < 4; ++i) { now += 0.2; brain.tick(0.2, now); }
        CHECK(brain.unit(0).state == UnitState::CombatInVehicle && brain.unit(1).state == UnitState::CombatInVehicle,
              "both slots enter CombatInVehicle");
        CHECK(brain.unit(0).active_drive_kind == prior_kind && brain.unit(0).active_drive_target == prior_target,
              "Escorting -> CombatInVehicle preserves drive tracking");
        CHECK(adapter.register_target_calls > reg_before, "REGISTER_TARGET called before drive-by");
        CHECK(adapter.drive_by_native_calls == drive_by_before + 3, "slot 0 (2 crew) + slot 1 (1 crew) call TASK_DRIVE_BY");
        CHECK(follow_combat_logs >= 2, "FOLLOW_COMBAT logged while refreshing escort during combat");

        // Within 2.5s cooldown on steady target: zero additional re-tasks or THREAT_ENGAGE logs.
        const int engage_after_first = engage_logs;
        const int db_after_first = adapter.drive_by_native_calls;
        for (int i = 0; i < 6; ++i) { now += 0.2; brain.tick(0.2, now); } // +1.2s (< 2.5s)
        CHECK(engage_logs == engage_after_first, "no THREAT_ENGAGE spam inside 2.5s cooldown");
        CHECK(adapter.drive_by_native_calls == db_after_first, "no drive-by re-task inside 2.5s cooldown");

        // Target change triggers immediate re-task even inside 2.5s cooldown.
        adapter.threats = {threat_b};
        now += 0.2; brain.tick(0.2, now);
        CHECK(adapter.drive_by_native_calls > db_after_first, "target change triggers immediate re-task");

        // SHOOT_CHECK detects shooting=1 transitions.
        adapter.mock_ped_shooting[brain.unit(0).crew[0].a] = true;
        now += 0.2; brain.tick(0.2, now);
        now += 0.2; brain.tick(0.2, now);
        CHECK(shoot_check_logs >= 1 && saw_shooting_1, "SHOOT_CHECK logs shooting=1");

        // Verify driveby_native = "shoot_at_ped" switch.
        cfg.driveby_native = "shoot_at_ped";
        adapter.threats = {threat_a};
        const int sap_before = adapter.driveby_calls;
        now += 0.2; brain.tick(0.2, now);
        now += 0.2; brain.tick(0.2, now);
        CHECK(adapter.driveby_calls > sap_before, "shoot_at_ped INI option selects TASK_VEHICLE_SHOOT_AT_PED");

        // 2. Dead-driver promotion on 2-crew slot 0.
        const EntityRef old_drv0 = brain.unit(0).crew[0];
        const EntityRef old_pax0 = brain.unit(0).crew[1];
        adapter.dead[old_drv0.a] = true;
        now += 0.2; brain.tick(0.2, now);
        now += 0.2; brain.tick(0.2, now);
        CHECK(saw_guard_dead_surv1, "GUARD_DEAD logs surviving_crew=1 for 2-crew slot");
        CHECK(brain.unit(0).crew[0] == old_pax0, "surviving passenger promoted to driver seat");
        CHECK(adapter.entity_pos.count(old_pax0.a) >= 0 && brain.unit(0).state != UnitState::Unspawned,
              "slot 0 stays active after driver promotion");

        // 3. Dead sole driver on 1-crew slot 1 logs surviving_crew=0 and transitions Unspawned.
        const EntityRef old_drv1 = brain.unit(1).crew[0];
        adapter.dead[old_drv1.a] = true;
        now += 0.2; brain.tick(0.2, now);
        now += 0.2; brain.tick(0.2, now);
        CHECK(saw_guard_dead_surv0, "GUARD_DEAD logs surviving_crew=0 for 1-crew slot");
        CHECK(brain.unit(1).state == UnitState::Unspawned, "dead 1-crew slot transitions to Unspawned");
        CHECK(guard_dead_logs == 2, "GUARD_DEAD logged once per death event");
    }

    // 4. Independent chase timer not shadowed by last_combat_task_s / last_task_refresh_s.
    {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.in_vehicle = true;
        adapter.player.is_driver = true;
        adapter.player.ped = {1, 0};
        adapter.player.vehicle = {2, 0};
        adapter.exists[1] = true;
        adapter.exists[2] = true;
        Diagnostics diag(64, 0.0);
        ConvoyConfig cfg;
        cfg.escort_vehicle_count = 1;
        cfg.slots[0].crew_count = 1;
        cfg.roe_posture = RoePosture::Defensive;
        cfg.chase_hostile_vehicles = true;
        ConvoyBrain brain(adapter, diag, cfg);
        double now = 0.0;
        brain.deploy_all(now);
        for (int i = 0; i < 6; ++i) { now += 0.2; brain.tick(0.2, now); }
        EntityRef threat{950, 0};
        adapter.exists[950] = true; adapter.dead[950] = false; adapter.cop_peds[950] = true;
        adapter.mock_wanted_level = 3;
        adapter.threats = {threat};
        now += 0.2; brain.tick(0.2, now); // Escorting -> CombatInVehicle
        now += 0.2; brain.tick(0.2, now); // First chase
        const double first_chase_t = brain.unit(0).last_chase_refresh_s;
        now += 0.5; brain.tick(0.5, now); // Within 1.0s
        CHECK(near(static_cast<float>(brain.unit(0).last_chase_refresh_s), static_cast<float>(first_chase_t)),
              "chase timer waits for 1.0s interval");
        now += 0.6; brain.tick(0.6, now); // Past 1.0s, still inside 2.5s combat cooldown
        CHECK(brain.unit(0).last_chase_refresh_s > first_chase_t,
              "independent chase timer fires at 1.0s without being shadowed by combat cooldown");
    }

    // 5. INI round-trip for driveby_native.
    {
        NamedPreset p;
        p.id = "p5v2";
        p.config.driveby_native = "shoot_at_ped";
        std::vector<NamedPreset> parsed;
        CHECK(parse_presets_ini(serialize_presets_ini({p}), parsed) && parsed.size() == 1, "driveby_native INI parses");
        CHECK(parsed[0].config.driveby_native == "shoot_at_ped", "driveby_native shoot_at_ped round-trips");
        CHECK(parse_presets_ini("[preset.bad]\ndriveby_native=bogus\n", parsed) && parsed[0].config.driveby_native == "drive_by",
              "invalid driveby_native falls back to drive_by");
    }
}

void test_phase5_v3_regressions() {
    using namespace convoy;

    // 1. Displaced guard when player takes u.vehicle driver seat.
    {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.in_vehicle = true;
        adapter.player.is_driver = true;
        adapter.player.ped = {1, 0};
        adapter.player.vehicle = {2, 0};
        adapter.player.speed_mps = 10.0f;
        adapter.exists[1] = true;
        adapter.exists[2] = true;

        Diagnostics diag(128, 0.0);
        bool saw_displaced = false;
        diag.set_sink([&](LogLevel, const std::string& line) {
            if (line.find("Phase5: GUARD_DISPLACED") != std::string::npos) saw_displaced = true;
        });

        ConvoyConfig cfg;
        cfg.escort_vehicle_count = 1;
        cfg.slots[0].crew_count = 1;
        cfg.roe_posture = RoePosture::Defensive;
        cfg.vehicle_driveby = true;
        cfg.driveby_native = "drive_by";

        ConvoyBrain brain(adapter, diag, cfg);
        double now = 0.0;
        brain.deploy_all(now);
        for (int i = 0; i < 16; ++i) { now += 0.2; brain.tick(0.2, now); }
        CHECK(brain.unit(0).state == UnitState::Escorting, "slot 0 starts in Escorting");

        // Simulate active threat + player taking slot 0's vehicle + guard pushed on foot.
        EntityRef threat{910, 0xABCD0001};
        adapter.exists[910] = true; adapter.dead[910] = false; adapter.cop_peds[910] = true;
        adapter.mock_wanted_level = 4;
        adapter.threats = {threat};
        const EntityRef drv = brain.unit(0).crew[0];
        const EntityRef stolen_veh = brain.unit(0).vehicle;
        adapter.player.vehicle = stolen_veh;
        adapter.entity_veh[drv.a] = EntityRef{};

        const int db_before = adapter.drive_by_native_calls;
        const int combat_before = adapter.combat_calls;
        const int escort_before = adapter.escort_calls;
        now += 0.2; brain.tick(0.2, now); // Detects hijack, detaches vehicle, transitions CombatOnFoot
        CHECK(saw_displaced, "logs Phase5: GUARD_DISPLACED");
        CHECK(!brain.unit(0).vehicle.valid(), "detaches stolen vehicle from unit");
        CHECK(brain.unit(0).state == UnitState::CombatOnFoot, "displaced guard enters CombatOnFoot");
        now += 0.2; brain.tick(0.2, now); // Issues TASK_COMBAT_PED on foot
        CHECK(adapter.combat_calls > combat_before, "displaced guard receives TASK_COMBAT_PED");
        CHECK(adapter.drive_by_native_calls == db_before, "displaced guard does NOT receive TASK_DRIVE_BY");
        CHECK(adapter.escort_calls == escort_before, "never calls refresh_vehicle_escort on player car");
        CHECK(adapter.on_foot_combat_style_on >= 1, "applies WillAdvance on-foot combat style");
    }

    // 2. Sticky target hold suppresses rapid A->B switches inside 2.0s; dead A retargets immediately.
    {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.in_vehicle = true;
        adapter.player.is_driver = true;
        adapter.player.ped = {1, 0};
        adapter.player.vehicle = {2, 0};
        adapter.exists[1] = true;
        adapter.exists[2] = true;

        Diagnostics diag(128, 0.0);
        std::vector<std::string> engage_lines;
        diag.set_sink([&](LogLevel, const std::string& line) {
            if (line.find("Phase5: THREAT_ENGAGE") != std::string::npos) engage_lines.push_back(line);
        });

        ConvoyConfig cfg;
        cfg.escort_vehicle_count = 1;
        cfg.slots[0].crew_count = 1;
        cfg.roe_posture = RoePosture::Defensive;
        cfg.vehicle_driveby = true;
        cfg.driveby_native = "drive_by";

        ConvoyBrain brain(adapter, diag, cfg);
        double now = 0.0;
        brain.deploy_all(now);
        for (int i = 0; i < 12; ++i) { now += 0.2; brain.tick(0.2, now); }

        EntityRef threat_a{920, 0x1111AAAA};
        EntityRef threat_b{921, 0x2222BBBB};
        adapter.exists[920] = true; adapter.dead[920] = false; adapter.cop_peds[920] = true;
        adapter.exists[921] = true; adapter.dead[921] = false; adapter.cop_peds[921] = true;
        adapter.mock_wanted_level = 3;
        adapter.threats = {threat_a};

        now += 0.2; brain.tick(0.2, now); // Escorting -> CombatInVehicle
        now += 0.2; brain.tick(0.2, now); // Engages threat_a
        CHECK(engage_lines.size() == 1 && engage_lines[0].find("0x000000001111AAAA") != std::string::npos,
              "logs full 64-bit threat.b handle for target A");

        // Flip threat ordering to {B, A} inside 2.0s hold while A is alive -> keeps A.
        adapter.threats = {threat_b, threat_a};
        const int db_after_a = adapter.drive_by_native_calls;
        now += 0.5; brain.tick(0.5, now);
        CHECK(adapter.drive_by_native_calls == db_after_a, "sticky hold prevents A->B flip inside 2.0s");

        // Kill A inside 2.0s hold -> immediately retargets B.
        adapter.dead[920] = true;
        now += 0.2; brain.tick(0.2, now);
        CHECK(adapter.drive_by_native_calls > db_after_a, "dead target A immediately retargets B");
        CHECK(engage_lines.size() == 2 && engage_lines[1].find("0x000000002222BBBB") != std::string::npos,
              "logs full 64-bit threat.b handle for target B");
    }

    // 3. Shot latch captures a single-tick shot and resets after the 2.0s log flush.
    {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.in_vehicle = true;
        adapter.player.is_driver = true;
        adapter.player.ped = {1, 0};
        adapter.player.vehicle = {2, 0};
        adapter.exists[1] = true;
        adapter.exists[2] = true;

        Diagnostics diag(128, 0.0);
        std::vector<std::string> shoot_lines;
        diag.set_sink([&](LogLevel, const std::string& line) {
            if (line.find("Phase5: SHOOT_CHECK") != std::string::npos) shoot_lines.push_back(line);
        });

        ConvoyConfig cfg;
        cfg.escort_vehicle_count = 1;
        cfg.slots[0].crew_count = 1;
        cfg.roe_posture = RoePosture::Defensive;
        cfg.vehicle_driveby = true;

        ConvoyBrain brain(adapter, diag, cfg);
        double now = 0.0;
        brain.deploy_all(now);
        for (int i = 0; i < 12; ++i) { now += 0.2; brain.tick(0.2, now); }

        EntityRef threat{930, 0x3333CCCC};
        adapter.exists[930] = true; adapter.dead[930] = false; adapter.cop_peds[930] = true;
        adapter.mock_wanted_level = 3;
        adapter.threats = {threat};
        const EntityRef drv = brain.unit(0).crew[0];

        now += 0.2; brain.tick(0.2, now); // Escorting -> CombatInVehicle
        now += 0.2; brain.tick(0.2, now); // Initial flush (shooting=0, latched=0, driveby=0)
        // Fire for 1 tick, then stop before the 5.0s steady-state flush.
        adapter.mock_ped_shooting[drv.a] = true;
        now += 0.2; brain.tick(0.2, now); // Latches shot inside 2.0s edge window
        adapter.mock_ped_shooting[drv.a] = false;
        now += 0.2; brain.tick(0.2, now);
        CHECK(brain.unit(0).fired_in_window, "latch stays set until 5.0s interval flush");
        // Advance past 5.0s interval flush.
        now += 5.1; brain.tick(0.1, now);
        CHECK(!brain.unit(0).fired_in_window, "latch resets after 5.0s interval flush");
        bool saw_latched_1 = false;
        bool saw_driveby_field = false;
        for (const auto& l : shoot_lines) {
            if (l.find("latched=1") != std::string::npos) saw_latched_1 = true;
            if (l.find("driveby=") != std::string::npos) saw_driveby_field = true;
        }
        CHECK(saw_latched_1, "SHOOT_CHECK reports latched=1 for single-tick shot");
        CHECK(saw_driveby_field, "SHOOT_CHECK includes driveby=<0|1> field");
    }
}

void test_phase5_v4_regressions() {
    using namespace convoy;

    MockAdapter adapter;
    adapter.player.valid = true;
    adapter.player.alive = true;
    adapter.player.in_vehicle = true;
    adapter.player.is_driver = true;
    adapter.player.ped = {1, 0};
    adapter.player.vehicle = {2, 0};
    adapter.exists[1] = true;
    adapter.exists[2] = true;

    Diagnostics diag(128, 0.0);
    std::vector<std::string> engage_lines;
    diag.set_sink([&](LogLevel, const std::string& line) {
        if (line.find("Phase5: THREAT_ENGAGE") != std::string::npos) engage_lines.push_back(line);
    });

    ConvoyConfig cfg;
    cfg.escort_vehicle_count = 1;
    cfg.slots[0].crew_count = 1;
    cfg.roe_posture = RoePosture::Defensive;
    cfg.vehicle_driveby = true;
    cfg.driveby_native = "drive_by";

    ConvoyBrain brain(adapter, diag, cfg);
    double now = 0.0;
    brain.deploy_all(now);
    for (int i = 0; i < 12; ++i) { now += 0.2; brain.tick(0.2, now); }

    // 4. Arming path enables infinite ammo clip.
    CHECK(adapter.infinite_ammo_clip_calls >= 1 && adapter.last_infinite_ammo_clip,
          "arming enables SET_PED_INFINITE_AMMO_CLIP(true)");

    const EntityRef drv = brain.unit(0).crew[0];
    // Two distinct cops sharing the exact same low 32 bits (0x6B2BADE6).
    EntityRef cop1{100, 0x000200016B2BADE6ull};
    EntityRef cop2{100, 0x000200026B2BADE6ull};
    adapter.exists[100] = true;
    adapter.dead[100] = false;
    adapter.cop_peds[100] = true;
    adapter.mock_wanted_level = 3;
    adapter.threats = {cop1};

    now += 0.2; brain.tick(0.2, now); // Escorting -> CombatInVehicle
    now += 0.2; brain.tick(0.2, now); // Initial TASK_DRIVE_BY for cop1
    CHECK(adapter.drive_by_native_calls == 1, "issues initial TASK_DRIVE_BY for cop1");

    // 1. Same target + is_ped_doing_driveby == true skips re-issue after 2.5s.
    adapter.mock_ped_doing_driveby[drv.a] = true;
    now += 3.0; brain.tick(0.2, now);
    CHECK(adapter.drive_by_native_calls == 1 && engage_lines.size() == 1,
          "skips re-issue and THREAT_ENGAGE log while is_ped_doing_driveby is true");

    // 3. Target change (same low 32 bits, different upper 32 bits) re-issues even when doing_driveby == true.
    adapter.threats = {cop2};
    now += 0.2; brain.tick(0.2, now);
    CHECK(adapter.drive_by_native_calls == 2 && engage_lines.size() == 2,
          "target change re-issues immediately even while is_ped_doing_driveby is true");

    // 5. Full 64-bit threat.b values logged distinctly.
    CHECK(engage_lines[0].find("target=0x000200016B2BADE6") != std::string::npos,
          "logs full 64-bit target for cop1");
    CHECK(engage_lines[1].find("target=0x000200026B2BADE6") != std::string::npos,
          "logs full 64-bit target for cop2");

    // 2. Same target + is_ped_doing_driveby == false does NOT re-issue before 2.5s, DOES re-issue after 2.5s.
    adapter.mock_ped_doing_driveby[drv.a] = false;
    now += 1.0; brain.tick(0.2, now);
    CHECK(adapter.drive_by_native_calls == 2, "does not re-issue before 2.5s cooldown");
    now += 1.6; brain.tick(0.2, now);
    CHECK(adapter.drive_by_native_calls == 3, "re-issues after 2.5s when is_ped_doing_driveby is false");
}

void test_phase5_v5_regressions() {
    using namespace convoy;

    // (a) 2-crew spawn caps correctly on 2-door and 4-door in both SavedFleetSpawner and adopt_closest_vehicle.
    {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.ped = {1, 0};
        adapter.player.position = {0.0f, 0.0f, 0.0f};
        adapter.exists[1] = true;

        Diagnostics diag(64, 0.0);
        ConvoyConfig cfg;
        cfg.slots[0].crew_count = 4; // Should cap to 2 on 2-door adopt
        cfg.slots[1].crew_count = 2; // Should stay 2 on 4-door adopt
        ConvoyBrain brain(adapter, diag, cfg);

        EntityRef two_door{201, 0x1};
        EntityRef four_door{202, 0x2};
        adapter.exists[201] = true; adapter.dead[201] = false; adapter.driveable[201] = true;
        adapter.exists[202] = true; adapter.dead[202] = false; adapter.driveable[202] = true;
        adapter.entity_pos[201] = {5.0f, 0.0f, 0.0f};
        adapter.entity_pos[202] = {12.0f, 0.0f, 0.0f};
        adapter.mock_max_passengers[201] = 1; // 2-door (driver + 1)
        adapter.mock_max_passengers[202] = 3; // 4-door (driver + 3)
        adapter.nearby_vehicles = {two_door, four_door};

        int slot0 = -1, slot1 = -1;
        CHECK(brain.adopt_closest_vehicle(0.0, &slot0) == AdoptResult::Adopted && slot0 == 0,
              "adopt 2-door into slot 0");
        CHECK(brain.unit(0).pending_crew_spawns == 2, "adopt caps crew_count=4 to 2 on 2-door");
        CHECK(brain.adopt_closest_vehicle(0.1, &slot1) == AdoptResult::Adopted && slot1 == 1,
              "adopt 4-door into slot 1");
        CHECK(brain.unit(1).pending_crew_spawns == 2, "adopt spawns 2 crew on 4-door when crew_count=2");

        // SavedFleetSpawner cap check using model seat count.
        SavedFleetSlot saved;
        SavedCarRecord c0; c0.model_key = 0x1111u; c0.vehicle_label = "Coupe";
        SavedCarRecord c1; c1.model_key = 0x2222u; c1.vehicle_label = "Sedan";
        saved.cars = {c0, c1};
        adapter.mock_model_seats[0x1111u] = 2;
        adapter.mock_model_seats[0x2222u] = 4;
        brain.spawn_saved_fleet(saved, true, 1.0);
        CHECK(brain.unit(0).pending_crew_spawns == 2, "SavedFleetSpawner caps 2-door model to 2 crew");
        CHECK(brain.unit(1).pending_crew_spawns == 2, "SavedFleetSpawner spawns 2 crew on 4-door model");
    }

    // (b) Player rides passenger (!is_driver) -> holds/parks u.vehicle, logs PASSENGER_HOLD once, zero detach.
    {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.in_vehicle = true;
        adapter.player.is_driver = true;
        adapter.player.ped = {1, 0};
        adapter.player.vehicle = {2, 0};
        adapter.exists[1] = true;
        adapter.exists[2] = true;

        Diagnostics diag(64, 0.0);
        int hold_logs = 0;
        diag.set_sink([&](LogLevel, const std::string& line) {
            if (line.find("Phase5: PASSENGER_HOLD") != std::string::npos) ++hold_logs;
        });

        ConvoyConfig cfg;
        cfg.escort_vehicle_count = 1;
        cfg.slots[0].crew_count = 2;
        cfg.roe_posture = RoePosture::Defensive;
        ConvoyBrain brain(adapter, diag, cfg);
        double now = 0.0;
        brain.deploy_all(now);
        for (int i = 0; i < 16; ++i) { now += 0.2; brain.tick(0.2, now); }
        const EntityRef unit_veh = brain.unit(0).vehicle;
        CHECK(brain.unit(0).state == UnitState::Escorting && unit_veh.valid(), "starts Escorting");

        // Player gets in shotgun / backseat (!is_driver).
        adapter.player.vehicle = unit_veh;
        adapter.player.is_driver = false;
        const int clear_before = adapter.clear_tasks_calls;
        now += 0.2; brain.tick(0.2, now);
        now += 0.2; brain.tick(0.2, now);
        CHECK(brain.unit(0).vehicle == unit_veh, "passenger hold keeps vehicle attached");
        CHECK(brain.unit(0).state == UnitState::Escorting, "passenger hold does NOT switch on foot");
        CHECK(adapter.clear_tasks_calls > clear_before, "passenger hold stops chase task");
        CHECK(hold_logs == 1, "PASSENGER_HOLD logged once per entry");
    }

    // (c) Player takes driver seat (Solo) -> detaches u.vehicle, mixed crew[0] on-foot / crew[1] drive-by, SHOOT_CHECK crew=.
    {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.in_vehicle = true;
        adapter.player.is_driver = true;
        adapter.player.ped = {1, 0};
        adapter.player.vehicle = {2, 0};
        adapter.exists[1] = true;
        adapter.exists[2] = true;

        Diagnostics diag(128, 0.0);
        bool saw_sc_c0 = false, saw_sc_c1 = false;
        diag.set_sink([&](LogLevel, const std::string& line) {
            if (line.find("Phase5: SHOOT_CHECK slot=1 crew=0") != std::string::npos) saw_sc_c0 = true;
            if (line.find("Phase5: SHOOT_CHECK slot=1 crew=1") != std::string::npos) saw_sc_c1 = true;
        });

        ConvoyConfig cfg;
        cfg.escort_vehicle_count = 1;
        cfg.slots[0].crew_count = 2;
        cfg.roe_posture = RoePosture::Defensive;
        cfg.vehicle_driveby = true;
        cfg.driveby_native = "drive_by";
        ConvoyBrain brain(adapter, diag, cfg);
        double now = 0.0;
        brain.deploy_all(now);
        for (int i = 0; i < 16; ++i) { now += 0.2; brain.tick(0.2, now); }

        const EntityRef drv = brain.unit(0).crew[0];
        const EntityRef gun = brain.unit(0).crew[1];
        const EntityRef unit_veh = brain.unit(0).vehicle;
        adapter.mock_duo_partner_nearby = false;
        adapter.mock_max_passengers[unit_veh.a] = 1;
        adapter.entity_speed[unit_veh.a] = 0.0f;

        EntityRef threat{940, 0xABCD};
        adapter.exists[940] = true; adapter.dead[940] = false; adapter.cop_peds[940] = true;
        adapter.mock_wanted_level = 3;
        adapter.threats = {threat};

        // Player takes driver seat: crew[0] ejected on foot, crew[1] stays in shotgun.
        adapter.player.vehicle = unit_veh;
        adapter.player.is_driver = true;
        adapter.entity_veh[drv.a] = EntityRef{};
        adapter.entity_veh[gun.a] = unit_veh;

        const int combat_before = adapter.combat_calls;
        const int db_before = adapter.drive_by_native_calls;
        now += 0.2; brain.tick(0.2, now); // Detaches u.vehicle -> CombatOnFoot
        CHECK(!brain.unit(0).vehicle.valid(), "Solo driver takeover detaches vehicle");
        CHECK(adapter.leave_any_vehicle_calls == 0, "Solo driver takeover keeps crew[1] seated");
        now += 0.2; brain.tick(0.2, now); // Mixed per-crew combat
        CHECK(adapter.combat_calls > combat_before, "crew[0] receives TASK_COMBAT_PED on foot");
        CHECK(adapter.drive_by_native_calls > db_before, "crew[1] keeps receiving TASK_DRIVE_BY while seated");
        CHECK(brain.unit(0).crew_on_foot_style[0], "crew[0] on-foot combat style true");
        CHECK(!brain.unit(0).crew_on_foot_style[1], "crew[1] on-foot combat style false");
        CHECK(saw_sc_c0 && saw_sc_c1, "SHOOT_CHECK logs crew=0 and crew=1 separately");
    }

    // (d) Duo bailout rules: 2-door + low speed bails crew[1]; 4-door keeps; high speed skips.
    auto run_duo_case = [](int max_pass, float speed_mps, bool expect_bailout, const char* label) {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.in_vehicle = true;
        adapter.player.is_driver = true;
        adapter.player.ped = {1, 0};
        adapter.player.vehicle = {2, 0};
        adapter.exists[1] = true;
        adapter.exists[2] = true;

        Diagnostics diag(64, 0.0);
        int bail_logs = 0;
        diag.set_sink([&](LogLevel, const std::string& line) {
            if (line.find("Phase5: DUO_BAILOUT") != std::string::npos) ++bail_logs;
        });

        ConvoyConfig cfg;
        cfg.escort_vehicle_count = 1;
        cfg.slots[0].crew_count = 2;
        cfg.roe_posture = RoePosture::Defensive;
        ConvoyBrain brain(adapter, diag, cfg);
        double now = 0.0;
        brain.deploy_all(now);
        for (int i = 0; i < 16; ++i) { now += 0.2; brain.tick(0.2, now); }

        const EntityRef drv = brain.unit(0).crew[0];
        const EntityRef gun = brain.unit(0).crew[1];
        const EntityRef unit_veh = brain.unit(0).vehicle;
        adapter.mock_duo_partner_nearby = true;
        adapter.mock_max_passengers[unit_veh.a] = max_pass;
        adapter.entity_speed[unit_veh.a] = speed_mps;
        adapter.player.vehicle = unit_veh;
        adapter.player.is_driver = true;
        adapter.entity_veh[drv.a] = EntityRef{};
        adapter.entity_veh[gun.a] = unit_veh;

        now += 0.2; brain.tick(0.2, now);
        CHECK((adapter.leave_any_vehicle_calls == (expect_bailout ? 1 : 0)), label);
        CHECK((bail_logs == (expect_bailout ? 1 : 0)), "DUO_BAILOUT log matches expectation");
    };
    run_duo_case(1, 0.5f, true, "Duo 2-door low speed bails crew[1]");
    run_duo_case(3, 0.5f, false, "Duo 4-door keeps crew[1] seated");
    run_duo_case(1, 5.0f, false, "Duo 2-door high speed skips bailout");

    // (e) Dead-driver promotion guards against player driving u.vehicle; normal promotion re-arms pistol.
    {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.in_vehicle = true;
        adapter.player.is_driver = true;
        adapter.player.ped = {1, 0};
        adapter.player.vehicle = {2, 0};
        adapter.exists[1] = true;
        adapter.exists[2] = true;

        Diagnostics diag(64, 0.0);
        ConvoyConfig cfg;
        cfg.escort_vehicle_count = 1;
        cfg.slots[0].crew_count = 2;
        cfg.roe_posture = RoePosture::Defensive;
        ConvoyBrain brain(adapter, diag, cfg);
        double now = 0.0;
        brain.deploy_all(now);
        for (int i = 0; i < 16; ++i) { now += 0.2; brain.tick(0.2, now); }

        const EntityRef unit_veh = brain.unit(0).vehicle;
        const EntityRef drv = brain.unit(0).crew[0];
        const EntityRef gun = brain.unit(0).crew[1];
        adapter.player.vehicle = unit_veh; // Player occupies unit_veh
        adapter.dead[drv.a] = true;
        const int warp_before = adapter.warp_into_vehicle_calls;
        now += 0.2; brain.tick(0.2, now);
        CHECK(brain.unit(0).crew[0] == gun, "promotes crew[1] data to crew[0]");
        CHECK(adapter.warp_into_vehicle_calls == warp_before,
              "dead-driver promotion does NOT warp crew[1] while player is in u.vehicle");
    }
    {
        MockAdapter adapter;
        adapter.player.valid = true;
        adapter.player.alive = true;
        adapter.player.in_vehicle = true;
        adapter.player.is_driver = true;
        adapter.player.ped = {1, 0};
        adapter.player.vehicle = {2, 0};
        adapter.exists[1] = true;
        adapter.exists[2] = true;

        Diagnostics diag(64, 0.0);
        ConvoyConfig cfg;
        cfg.escort_vehicle_count = 1;
        cfg.slots[0].crew_count = 2;
        cfg.roe_posture = RoePosture::Defensive;
        ConvoyBrain brain(adapter, diag, cfg);
        double now = 0.0;
        brain.deploy_all(now);
        for (int i = 0; i < 16; ++i) { now += 0.2; brain.tick(0.2, now); }

        const EntityRef drv = brain.unit(0).crew[0];
        const EntityRef gun = brain.unit(0).crew[1];
        adapter.dead[drv.a] = true;
        const int warp_before = adapter.warp_into_vehicle_calls;
        const int arm_before = adapter.arm_calls;
        now += 0.2; brain.tick(0.2, now);
        CHECK(brain.unit(0).crew[0] == gun, "normal promotion moves crew[1] to crew[0]");
        CHECK(adapter.warp_into_vehicle_calls == warp_before + 1, "normal promotion warps to driver seat");
        CHECK(adapter.arm_calls == arm_before + 1 && adapter.last_armed_by_crew[0] == kWeaponDriverPistolHash,
              "normal promotion re-arms driver pistol kWeaponDriverPistolHash");
    }
}

} // namespace

int main() {
    run_test("math", test_math);
    run_test("config_store", test_config_store);
    run_test("spawn_cancellation", test_spawn_cancellation);
    run_test("fsm_lifecycle_and_hygiene", test_fsm_lifecycle_and_hygiene);
    run_test("fault_isolation", test_fault_isolation);
    run_test("adopt_closest_vehicle", test_adopt_closest_vehicle);
    run_test("fleet_stress", test_fleet_stress);
    run_test("ui_cleanup_fixes", test_ui_cleanup_fixes);
    run_test("clock_skew_spawn_regression", test_clock_skew_spawn_regression);
    run_test("driving_call_recorder", test_driving_call_recorder);
    run_test("single_file_driving_ai", test_single_file_driving_ai);
    run_test("ui_controller_isolation", test_ui_controller_isolation);
    run_test("expandable_fleet_and_target_preview", test_expandable_fleet_and_target_preview);
    run_test("dismiss_hold_and_follow_distance", test_dismiss_hold_and_follow_distance);
    run_test("dynamic_pack_ordering", test_dynamic_pack_ordering);
    run_test("wasted_indestructible_and_racing_hysteresis", test_wasted_indestructible_and_racing_hysteresis);
    run_test("protection_toggles_and_vehicle_catalog", test_protection_toggles_and_vehicle_catalog);
    run_test("saved_fleets", test_saved_fleets);
    run_test("wasted_grouped_respawn", test_wasted_grouped_respawn);
    run_test("busted_and_fade_regroup", test_busted_and_fade_regroup);
    run_test("phase4_standstill_gap_and_traffic_mood", test_phase4_standstill_gap_and_traffic_mood);
    run_test("phase5_combat_escort", test_phase5_combat_escort);
    run_test("phase5_v2_regressions", test_phase5_v2_regressions);
    run_test("phase5_v3_regressions", test_phase5_v3_regressions);
    run_test("phase5_v4_regressions", test_phase5_v4_regressions);
    run_test("phase5_v5_regressions", test_phase5_v5_regressions);

    if (g_failures == 0) {
        std::printf("[PASS] %d/%d tests passed (0 failed).\n", g_tests_passed, g_tests_run);
        return 0;
    }
    std::fprintf(stderr, "[FAIL] %d/%d tests passed, %zu failed:", g_tests_passed, g_tests_run, g_failed_tests.size());
    for (const auto& name : g_failed_tests) {
        std::fprintf(stderr, " %s", name.c_str());
    }
    std::fprintf(stderr, " (%d assertion failures)\n", g_failures);
    return 1;
}
