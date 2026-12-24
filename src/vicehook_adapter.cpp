#include "vicehook_adapter.h"

#ifdef CONVOY_WITH_VICEHOOK

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "main.h"
#include "types.h"
#include "nativecaller.h"
#include "natives.h"

#include <algorithm>
#include <vector>

namespace convoy {
namespace {

inline Entity to_vh(const EntityRef& r) noexcept {
    Entity e;
    e.a = r.a;
    e.b = r.b;
    return e;
}

inline EntityRef from_vh(const Entity& e) noexcept {
    return EntityRef{e.a, e.b};
}

inline Vector3 to_vh_vec(const Vec3& v) noexcept {
    Vector3 out;
    out.x = v.x;
    out.y = v.y;
    out.z = v.z;
    out._w = 0.0f;
    return out;
}

inline Vec3 from_vh_vec(const Vector3& v) noexcept {
    return Vec3{v.x, v.y, v.z};
}

// ENTITY::GET_ENTITY_MODEL in natives.h returns 32-bit Hash; invoke directly as uint64_t to preserve 64-bit model keys.
inline uint64_t get_entity_model64(Entity e) {
    return vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, e);
}

} // namespace

ViceHookNativeAdapter::ViceHookNativeAdapter(const KeroseneApiV1* api, Diagnostics& diag)
    : diag_(diag)
    , spawner_(api) {}

ViceHookNativeAdapter::~ViceHookNativeAdapter() {
    revert_all_hygiene();
}

void ViceHookNativeAdapter::configure_vehicle_catalog(const std::string& addon_data_dir) {
    catalog_.load_kerosene_vehicle_lists(addon_data_dir, [this](const char* name) {
        return spawner_.resolve_model_key(name);
    });
}

PlayerSnapshot ViceHookNativeAdapter::query_player() {
    PlayerSnapshot snap;
    const Entity ped = PLAYER::PLAYER_PED_ID();
    if (!ped.valid() || !ENTITY::DOES_ENTITY_EXIST(ped)) return snap;

    snap.valid = true;
    snap.ped = from_vh(ped);
    snap.alive = !ENTITY::IS_ENTITY_DEAD(ped);
    snap.position = from_vh_vec(ENTITY::GET_ENTITY_COORDS(ped, TRUE));
    snap.heading_rad = ENTITY::GET_ENTITY_HEADING(ped);

    const Entity veh = PED::GET_VEHICLE_PED_IS_USING(ped, FALSE);
    if (veh.valid() && ENTITY::DOES_ENTITY_EXIST(veh)) {
        snap.in_vehicle = true;
        snap.vehicle = from_vh(veh);
        snap.speed_mps = ENTITY::GET_ENTITY_SPEED(veh);
        snap.vehicle_model = get_entity_model64(veh);
        const Entity drv = VEHICLE::GET_PED_IN_VEHICLE_SEAT(veh, constants_.seat_driver);
        snap.is_driver = (drv == ped);
    } else {
        snap.speed_mps = ENTITY::GET_ENTITY_SPEED(ped);
    }
    return snap;
}

bool ViceHookNativeAdapter::is_screen_faded_or_switching() const {
    return (CAM::IS_SCREEN_FADED_OUT() != FALSE) ||
           (STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() != FALSE);
}

bool ViceHookNativeAdapter::entity_exists(const EntityRef& e) {
    return e.valid() && ENTITY::DOES_ENTITY_EXIST(to_vh(e)) != FALSE;
}

bool ViceHookNativeAdapter::entity_is_dead(const EntityRef& e) {
    return !e.valid() || ENTITY::IS_ENTITY_DEAD(to_vh(e)) != FALSE;
}

Vec3 ViceHookNativeAdapter::get_entity_coords(const EntityRef& e) {
    if (!e.valid()) return {};
    return from_vh_vec(ENTITY::GET_ENTITY_COORDS(to_vh(e), TRUE));
}

float ViceHookNativeAdapter::get_entity_heading_rad(const EntityRef& e) {
    if (!e.valid()) return 0.0f;
    return ENTITY::GET_ENTITY_HEADING(to_vh(e));
}

float ViceHookNativeAdapter::get_entity_speed_mps(const EntityRef& e) {
    if (!e.valid()) return 0.0f;
    return ENTITY::GET_ENTITY_SPEED(to_vh(e));
}

ModelKey ViceHookNativeAdapter::get_entity_model(const EntityRef& e) {
    if (!e.valid()) return 0;
    return get_entity_model64(to_vh(e));
}

EntityRef ViceHookNativeAdapter::get_vehicle_ped_is_in(const EntityRef& ped) {
    if (!ped.valid()) return {};
    return from_vh(PED::GET_VEHICLE_PED_IS_USING(to_vh(ped), FALSE));
}

EntityRef ViceHookNativeAdapter::get_ped_in_seat(const EntityRef& veh, int seat_index) {
    if (!veh.valid()) return {};
    return from_vh(VEHICLE::GET_PED_IN_VEHICLE_SEAT(to_vh(veh), seat_index));
}

bool ViceHookNativeAdapter::is_vehicle_seat_free(const EntityRef& veh, int seat_index) {
    if (!veh.valid()) return false;
    return VEHICLE::IS_VEHICLE_SEAT_FREE(to_vh(veh), seat_index) != FALSE;
}

int ViceHookNativeAdapter::get_vehicle_max_passengers(const EntityRef& veh) {
    if (!veh.valid()) return -1;
    const Entity v = to_vh(veh);
    if (!ENTITY::DOES_ENTITY_EXIST(v)) return -1;
    return VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(v);
}

int ViceHookNativeAdapter::get_vehicle_model_seats(ModelKey key) {
    // Avoid truncating 64-bit GTA VI ModelKey values into 32-bit Hash.
    if (key == 0 || key > 0xFFFFFFFFull) return -1;
    return VEHICLE::GET_VEHICLE_MODEL_NUMBER_OF_SEATS(static_cast<Hash>(key));
}

bool ViceHookNativeAdapter::is_vehicle_driveable(const EntityRef& veh) {
    if (!veh.valid()) return false;
    return VEHICLE::IS_VEHICLE_DRIVEABLE(to_vh(veh), FALSE, FALSE) != FALSE;
}

bool ViceHookNativeAdapter::is_vehicle_locked(const EntityRef& veh) {
    if (!veh.valid()) return false;
    const Entity v = to_vh(veh);
    // Lock state 0 = none, 1 = unlocked (Kerosene/src/nokey.cpp:9,26), >= 2 = locked.
    const int lock_status = VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS(v);
    if (lock_status >= 2) return true;
    const Entity me = PLAYER::PLAYER_PED_ID();
    if (me.valid() && VEHICLE::GET_VEHICLE_DOORS_LOCKED_FOR_PLAYER(v, me) != FALSE) return true;
    return false;
}

std::string ViceHookNativeAdapter::get_vehicle_display_name(const EntityRef& /*veh*/, ModelKey key) {
    return catalog_.get_display_name(key);
}

bool ViceHookNativeAdapter::get_vehicle_parts(const EntityRef& veh, std::vector<uint32_t>& out_parts, bool& out_truncated) {
    return world_.get_vehicle_parts(veh, out_parts, out_truncated);
}

bool ViceHookNativeAdapter::add_vehicle_part(const EntityRef& veh, uint32_t part_id) {
    return world_.add_vehicle_part(veh, part_id);
}

bool ViceHookNativeAdapter::remove_vehicle_part(const EntityRef& veh, uint32_t part_id) {
    return world_.remove_vehicle_part(veh, part_id);
}

bool ViceHookNativeAdapter::find_safe_ground_near(const Vec3& near_pos, float max_radius_m, Vec3& out_pos, float& out_heading_rad) {
    return world_.find_safe_ground_near(near_pos, max_radius_m, out_pos, out_heading_rad);
}

bool ViceHookNativeAdapter::get_ground_z_at(const Vec3& pos, float& out_z) {
    return world_.get_ground_z_at(pos, out_z);
}

bool ViceHookNativeAdapter::get_aimed_entity(EntityRef& out_target) {
    return world_.get_aimed_entity(out_target);
}

bool ViceHookNativeAdapter::find_closest_vehicle(
    float max_dist_m,
    const std::vector<EntityRef>& exclude,
    EntityRef& out_vehicle) {
    return world_.find_closest_vehicle(max_dist_m, exclude, out_vehicle);
}

std::vector<ParkedSpotCandidate> ViceHookNativeAdapter::find_parked_ambient_vehicles(
    const Vec3& center, float min_dist_m, float max_dist_m, const std::vector<EntityRef>& exclude) {
    return world_.find_parked_ambient_vehicles(center, min_dist_m, max_dist_m, exclude);
}

bool ViceHookNativeAdapter::delete_ambient_vehicle(const EntityRef& vehicle) {
    return world_.delete_ambient_vehicle(vehicle);
}

bool ViceHookNativeAdapter::is_story_lead(const EntityRef& ped) {
    // [PENDING PHASE 1 LIVE TRACE] Extend with verified Jason/Lucia 64-bit model keys.
    const Entity me = PLAYER::PLAYER_PED_ID();
    return ped.valid() && (to_vh(ped) == me);
}

bool ViceHookNativeAdapter::is_protected_npc(const EntityRef& /*ped*/) {
    // [PENDING PHASE 1 LIVE TRACE] Map shop-staff / protected flag check on 1.0.2.1.
    return false;
}

bool ViceHookNativeAdapter::is_cop_ped(const EntityRef& ped) {
    if (!ped.valid()) return false;
    const Entity p = to_vh(ped);
    if (!ENTITY::DOES_ENTITY_EXIST(p)) return false;
    const uint32_t cur = PED::GET_PED_RELATIONSHIP_GROUP_HASH(p);
    const uint32_t def = PED::GET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH(p);
    return (cur == kCopRelGroupHash) || (def == kCopRelGroupHash);
}

bool ViceHookNativeAdapter::has_nearby_on_foot_duo_partner(
    const EntityRef& veh,
    const EntityRef& player_ped,
    const std::vector<EntityRef>& exclude_fleet,
    float radius_m) {
    if (!player_ped.valid()) return false;
    const Entity me = to_vh(player_ped);
    if (!ENTITY::DOES_ENTITY_EXIST(me)) return false;
    const uint32_t player_rel = PED::GET_PED_RELATIONSHIP_GROUP_HASH(me);
    if (player_rel == 0u) return false;

    const Entity anchor = (veh.valid() && ENTITY::DOES_ENTITY_EXIST(to_vh(veh))) ? to_vh(veh) : me;
    const Vec3 anchor_pos = from_vh_vec(ENTITY::GET_ENTITY_COORDS(anchor, TRUE));
    const float max_dist_sq = radius_m * radius_m;

    const int total = worldGetAll(VH_WORLD_PEDS, nullptr, 0);
    if (total <= 0) return false;
    std::vector<Entity> peds(static_cast<size_t>(total));
    const int n = worldGetAll(VH_WORLD_PEDS, peds.data(), total);
    if (n <= 0) return false;

    for (int i = 0; i < n; ++i) {
        const Entity p = peds[i];
        if (!p.valid() || p == me) continue;
        const EntityRef ref = from_vh(p);
        if (std::find(exclude_fleet.begin(), exclude_fleet.end(), ref) != exclude_fleet.end()) continue;
        if (!ENTITY::DOES_ENTITY_EXIST(p) || ENTITY::IS_ENTITY_DEAD(p) != FALSE) continue;
        if (PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE) != FALSE) continue;

        const Vec3 pos = from_vh_vec(ENTITY::GET_ENTITY_COORDS(p, TRUE));
        const float dx = pos.x - anchor_pos.x;
        const float dy = pos.y - anchor_pos.y;
        const float dz = pos.z - anchor_pos.z;
        if (dx * dx + dy * dy + dz * dz > max_dist_sq) continue;

        const Entity pc = PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX(p);
        if (!pc.valid()) continue;
        if (PED::GET_PED_RELATIONSHIP_GROUP_HASH(p) == player_rel) {
            return true;
        }
    }
    return false;
}

int ViceHookNativeAdapter::get_player_wanted_level() {
    const Entity me = PLAYER::PLAYER_PED_ID();
    if (!me.valid() || !ENTITY::DOES_ENTITY_EXIST(me)) return 0;
    return PLAYER::GET_PLAYER_WANTED_LEVEL(me);
}

std::vector<EntityRef> ViceHookNativeAdapter::find_hostile_threats(const Vec3& center, float radius_m) {
    return find_hostile_threats_excluding(center, radius_m, {});
}

std::vector<EntityRef> ViceHookNativeAdapter::find_hostile_threats_excluding(
    const Vec3& center, float radius_m, const std::vector<EntityRef>& exclude) {

    const Entity me = PLAYER::PLAYER_PED_ID();
    if (!me.valid() || !ENTITY::DOES_ENTITY_EXIST(me)) return {};
    const Entity my_veh = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
    const int wanted = get_player_wanted_level();
    const float max_dist_sq = radius_m * radius_m;

    const int total = worldGetAll(VH_WORLD_PEDS, nullptr, 0);
    if (total <= 0) return {};
    std::vector<Entity> peds(static_cast<size_t>(total));
    const int n = worldGetAll(VH_WORLD_PEDS, peds.data(), total);
    if (n <= 0) return {};

    struct Candidate {
        EntityRef ref;
        float dist_sq = 0.0f;
    };
    std::vector<Candidate> hits;
    hits.reserve(8);

    for (int i = 0; i < n; ++i) {
        const Entity p = peds[i];
        if (!p.valid() || p == me) continue;
        const EntityRef ref = from_vh(p);
        if (std::find(exclude.begin(), exclude.end(), ref) != exclude.end()) continue;
        if (!ENTITY::DOES_ENTITY_EXIST(p) || ENTITY::IS_ENTITY_DEAD(p) != FALSE) continue;
        if (is_story_lead(ref) || is_protected_npc(ref)) continue;

        const Vec3 pos = from_vh_vec(ENTITY::GET_ENTITY_COORDS(p, TRUE));
        const float dx = pos.x - center.x;
        const float dy = pos.y - center.y;
        const float dz = pos.z - center.z;
        const float dist_sq = dx * dx + dy * dy + dz * dz;
        if (dist_sq > max_dist_sq) continue;

        bool hostile =
            (PED::IS_PED_IN_COMBAT(p, me) != FALSE) ||
            (ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(me, p, TRUE, FALSE) != FALSE) ||
            (my_veh.valid() && ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(my_veh, p, TRUE, FALSE) != FALSE);

        if (!hostile) {
            for (const auto& ex : exclude) {
                if (!ex.valid() || ex == from_vh(me)) continue;
                const Entity ep = to_vh(ex);
                if (PED::IS_PED_IN_COMBAT(p, ep) != FALSE ||
                    ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(ep, p, TRUE, FALSE) != FALSE) {
                    hostile = true;
                    break;
                }
            }
        }
        if (!hostile && wanted > 0 && is_cop_ped(ref)) {
            hostile = true;
        }
        if (!hostile && wanted > 0 && PED::IS_PED_SHOOTING(p) != FALSE) {
            hostile = true;
        }
        if (hostile) {
            hits.push_back(Candidate{ref, dist_sq});
        }
    }

    std::sort(hits.begin(), hits.end(), [](const Candidate& a, const Candidate& b) {
        return a.dist_sq < b.dist_sq;
    });

    constexpr size_t kMaxThreats = 8;
    const size_t keep = std::min(hits.size(), kMaxThreats);
    std::vector<EntityRef> out;
    out.reserve(keep);
    for (size_t i = 0; i < keep; ++i) {
        out.push_back(hits[i].ref);
    }
    return out;
}

uint64_t ViceHookNativeAdapter::spawn_vehicle_begin(ModelKey key, const Vec3& pos, float heading_rad) {
    return spawner_.spawn_vehicle_begin(key, pos, heading_rad);
}

uint64_t ViceHookNativeAdapter::spawn_ped_begin(ModelKey key, const Vec3& pos, float heading_rad) {
    return spawner_.spawn_ped_begin(key, pos, heading_rad);
}

SpawnPollStatus ViceHookNativeAdapter::spawn_poll(uint64_t handle, EntityRef& out_entity) {
    return spawner_.spawn_poll(handle, out_entity);
}

void ViceHookNativeAdapter::spawn_cancel(uint64_t handle) {
    spawner_.spawn_cancel(handle);
}

void ViceHookNativeAdapter::delete_entity(const EntityRef& e) {
    spawner_.delete_entity(e);
}

ModelKey ViceHookNativeAdapter::resolve_model_key(const char* name) {
    return spawner_.resolve_model_key(name);
}

void ViceHookNativeAdapter::set_entity_coords_heading(const EntityRef& e, const Vec3& pos, float heading_rad) {
    if (!e.valid()) return;
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(to_vh(e), to_vh_vec(pos), FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_HEADING(to_vh(e), heading_rad);
}

void ViceHookNativeAdapter::set_entity_velocity_zero(const EntityRef& e) {
    if (!e.valid()) return;
    ENTITY::SET_ENTITY_VELOCITY(to_vh(e), Vector3{0.0f, 0.0f, 0.0f, 0.0f});
}

void ViceHookNativeAdapter::set_vehicle_on_ground(const EntityRef& veh) {
    if (!veh.valid()) return;
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(to_vh(veh), FALSE, 0, FALSE);
}

void ViceHookNativeAdapter::task_enter_vehicle(const EntityRef& ped, const EntityRef& veh, int seat_index, float speed) {
    if (!ped.valid() || !veh.valid()) return;
    TASK::TASK_ENTER_VEHICLE(to_vh(ped), to_vh(veh), 10000, seat_index, speed, 1);
}

void ViceHookNativeAdapter::task_leave_vehicle(const EntityRef& ped, const EntityRef& veh) {
    if (!ped.valid() || !veh.valid()) return;
    TASK::TASK_LEAVE_VEHICLE(to_vh(ped), to_vh(veh), 0, Entity{}, 0, 0);
}

void ViceHookNativeAdapter::task_leave_any_vehicle(const EntityRef& ped, int p1, int flags) {
    if (!ped.valid()) return;
    const Entity p = to_vh(ped);
    if (!ENTITY::DOES_ENTITY_EXIST(p)) return;
    TASK::TASK_LEAVE_ANY_VEHICLE(p, p1, flags);
}

void ViceHookNativeAdapter::task_warp_into_vehicle(const EntityRef& ped, const EntityRef& veh, int seat_index) {
    if (!ped.valid() || !veh.valid()) return;
    TASK::TASK_WARP_PED_INTO_VEHICLE(to_vh(ped), to_vh(veh), seat_index);
}

void ViceHookNativeAdapter::task_vehicle_escort(
    const EntityRef& driver, const EntityRef& veh, const EntityRef& target_veh,
    int mode, float speed_mps, uint32_t driving_style, float min_distance_m) {
    if (!driver.valid() || !veh.valid() || !target_veh.valid()) return;
    // Verified 1.0.2.1 7-arg signature (docs/NATIVE_FINDINGS_1021.md)
    TASK::TASK_VEHICLE_ESCORT(to_vh(driver), to_vh(veh), to_vh(target_veh), mode, speed_mps, driving_style, min_distance_m);
}

void ViceHookNativeAdapter::task_vehicle_follow(
    const EntityRef& driver, const EntityRef& veh, const EntityRef& target_ent,
    float speed_mps, uint32_t driving_style, int min_distance_m) {
    if (!driver.valid() || !veh.valid() || !target_ent.valid()) return;
    // Verified 1.0.2.1 7-arg signature (docs/NATIVE_FINDINGS_1021.md)
    TASK::TASK_VEHICLE_FOLLOW(to_vh(driver), to_vh(veh), to_vh(target_ent), speed_mps, driving_style, min_distance_m,
                              constants_.follow_trailing_bool ? TRUE : FALSE);
}

void ViceHookNativeAdapter::task_vehicle_drive_to_coord(
    const EntityRef& driver, const EntityRef& veh, const Vec3& dest,
    float speed_mps, uint32_t driving_style, float stop_radius_m) {
    if (!driver.valid() || !veh.valid()) return;
    TASK::TASK_VEHICLE_DRIVE_TO_COORD(to_vh(driver), to_vh(veh), to_vh_vec(dest), speed_mps, 1, 0,
                                      static_cast<int>(driving_style), stop_radius_m, -1.0f);
}

void ViceHookNativeAdapter::task_vehicle_companion_follow(
    const EntityRef& driver, const EntityRef& veh, const EntityRef& target_ped,
    uint32_t chase_flags, float ideal_distance_m) {
    if (!driver.valid() || !veh.valid() || !target_ped.valid()) return;
    const Entity d = to_vh(driver);
    const Entity v = to_vh(veh);
    const Entity t = to_vh(target_ped);
    // Clip A Jason/Lucia sequence (unconfirmed flags/hashes noted explicitly).
    AITRANSPORT::SET_TRANSPORT_CONFIG_FLAG(v, 86, FALSE);   // flag 86 unconfirmed
    AITRANSPORT::SET_TRANSPORT_CONFIG_FLAG(v, 3, FALSE);    // flag 3 unconfirmed
    TASK::_0xA270090D76B26A72(d, 48, TRUE);                 // unconfirmed hash
    TASK::_0xA270090D76B26A72(d, 176, TRUE);                // unconfirmed hash
    VEHICLE::_0x92D2F165D48A28BA(v, FALSE);                 // unconfirmed hash
    TASK::TASK_VEHICLE_CHASE(d, t, static_cast<int>(chase_flags)); // 0x00051B7B unconfirmed flags
    if (ideal_distance_m > 0.0f) {
        TASK::SET_TASK_VEHICLE_CHASE_IDEAL_PURSUIT_DISTANCE(d, ideal_distance_m);
    }
    TASK::_0xA012FE5FF833DC7F(v, 2500, 30.0f);              // unconfirmed hash
    hygiene_.set_vehicle_is_racing(veh, true);
}

void ViceHookNativeAdapter::set_chase_ideal_pursuit_distance(const EntityRef& driver, float distance_m) {
    if (!driver.valid() || distance_m <= 0.0f) return;
    TASK::SET_TASK_VEHICLE_CHASE_IDEAL_PURSUIT_DISTANCE(to_vh(driver), distance_m);
}

void ViceHookNativeAdapter::task_vehicle_drive_waypoint(
    const EntityRef& veh, int pace_mode, const Vec3& dest,
    float speed_mps, uint32_t driving_style) {
    if (!veh.valid()) return;
    const Entity v = to_vh(veh);
    // Clip B RydeMe sequence (pace_mode 2=normal, 3=hurry; exact enum & hashes unconfirmed).
    VEHICLE::_0x8604DA1A956F997C(v, FALSE);                 // unconfirmed hash
    TASK::_CLEAR_VEHICLE_TASKS(v);
    VEHICLE::STOP_BRINGING_VEHICLE_TO_HALT(v);
    VEHICLE::_0x92D2F165D48A28BA(v, FALSE);                 // unconfirmed hash
    TASK::_0xB79C24D385DE0363(v, pace_mode, to_vh_vec(dest), speed_mps, static_cast<Hash>(driving_style)); // unconfirmed hash
    VEHICLE::_0x8604DA1A956F997C(v, TRUE);                  // unconfirmed hash
}

void ViceHookNativeAdapter::task_vehicle_chase(const EntityRef& driver, const EntityRef& target_ent) {
    if (!driver.valid() || !target_ent.valid()) return;
    TASK::TASK_VEHICLE_CHASE(to_vh(driver), to_vh(target_ent), 0);
}

void ViceHookNativeAdapter::task_vehicle_reverse_nudge(const EntityRef& driver, const EntityRef& veh) {
    if (!driver.valid() || !veh.valid()) return;
    TASK::TASK_VEHICLE_TEMP_ACTION(to_vh(driver), to_vh(veh), 3, 1200);
}

void ViceHookNativeAdapter::task_follow_ped_offset(
    const EntityRef& ped, const EntityRef& leader, const Vec3& offset,
    float move_speed, float stop_dist_m) {
    if (!ped.valid() || !leader.valid()) return;
    TASK::TASK_FOLLOW_TO_OFFSET_OF_ENTITY(
        to_vh(ped), to_vh(leader), to_vh_vec(offset), move_speed, -1, stop_dist_m,
        TRUE, FALSE, FALSE, FALSE, FALSE);
}

void ViceHookNativeAdapter::task_guard_position(const EntityRef& ped, float radius_m, float /*heading_rad*/) {
    if (!ped.valid()) return;
    TASK::TASK_GUARD_CURRENT_POSITION(to_vh(ped), radius_m, radius_m, TRUE);
}

void ViceHookNativeAdapter::clear_ped_tasks(const EntityRef& ped) {
    if (!ped.valid()) return;
    TASK::CLEAR_PED_TASKS(to_vh(ped), TRUE, TRUE);
}

void ViceHookNativeAdapter::clear_vehicle_tasks(const EntityRef& veh) {
    if (!veh.valid()) return;
    TASK::_CLEAR_VEHICLE_TASKS(to_vh(veh));
}

void ViceHookNativeAdapter::set_drive_cruise_speed(const EntityRef& ped, float speed_mps) {
    if (!ped.valid()) return;
    TASK::SET_DRIVE_TASK_CRUISE_SPEED(to_vh(ped), speed_mps);
}

void ViceHookNativeAdapter::set_drive_task_max_cruise_speed(const EntityRef& ped, float speed_mps) {
    if (!ped.valid()) return;
    TASK::SET_DRIVE_TASK_MAX_CRUISE_SPEED(to_vh(ped), speed_mps);
}

int ViceHookNativeAdapter::get_script_task_status(const EntityRef& ped, uint32_t task_hash) {
    if (!ped.valid() || task_hash == 0u) return 1;
    return TASK::GET_SCRIPT_TASK_STATUS(to_vh(ped), static_cast<Hash>(task_hash), FALSE);
}

void ViceHookNativeAdapter::set_driver_ability(const EntityRef& ped, float ability) {
    if (!ped.valid()) return;
    PED::SET_DRIVER_ABILITY(to_vh(ped), ability);
}

void ViceHookNativeAdapter::set_driver_aggressiveness(const EntityRef& ped, float aggressiveness) {
    if (!ped.valid()) return;
    PED::SET_DRIVER_AGGRESSIVENESS(to_vh(ped), aggressiveness);
}

void ViceHookNativeAdapter::set_vehicle_limit_speed_inactive(const EntityRef& veh, bool limit) {
    if (!veh.valid()) return;
    VEHICLE::SET_VEHICLE_LIMIT_SPEED_WHEN_PLAYER_INACTIVE(to_vh(veh), limit ? TRUE : FALSE);
}

void ViceHookNativeAdapter::set_vehicle_lights(const EntityRef& veh, LightsMode mode) {
    if (!veh.valid()) return;
    int v = constants_.lights_auto;
    if (mode == LightsMode::Off) v = constants_.lights_off;
    else if (mode == LightsMode::On) v = constants_.lights_on;
    else if (mode == LightsMode::HighBeam) v = constants_.lights_high_beam;
    VEHICLE::SET_VEHICLE_LIGHTS(to_vh(veh), v);
}

void ViceHookNativeAdapter::set_vehicle_siren(const EntityRef& veh, bool on, bool muted) {
    hygiene_.set_vehicle_siren(veh, on, muted);
}

void ViceHookNativeAdapter::set_vehicle_tyres_can_burst(const EntityRef& veh, bool can_burst) {
    if (!veh.valid()) return;
    VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(to_vh(veh), can_burst ? TRUE : FALSE);
}

void ViceHookNativeAdapter::setup_ally_relationships(const EntityRef& ped, bool /*friendly_fire*/) {
    if (!ped.valid()) return;
    const Entity p = to_vh(ped);
    if (!ENTITY::DOES_ENTITY_EXIST(p) || is_cop_ped(ped)) return;

    // Clear law flags so non-cop guards ignore crime/arrest AI (Kerosene engine_vicehook.cpp:444).
    LAW::_SET_PED_LAW_BEHAVIOUR(p, 0);

    const Entity me = PLAYER::PLAYER_PED_ID();
    if (me.valid() && ENTITY::DOES_ENTITY_EXIST(me)) {
        const uint32_t side = PED::GET_PED_RELATIONSHIP_GROUP_HASH(me);
        if (side != 0) {
            PED::SET_PED_RELATIONSHIP_GROUP_HASH(p, side);
            PED::SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH(p, side);
        }
    }

    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
    PED::SET_PED_KEEP_TASK(p, TRUE);

    // Verified GTA VI v1.0.2.1 stand-and-fight attributes (Kerosene src/builds/b1794606036.h).
    PED::SET_PED_COMBAT_MOVEMENT(p, 0); // Stationary
    static constexpr int kEnableFlags[] = {
        7,   // AlwaysFight
        43,  // DisableFleeFromCombat
        38,  // DisableBulletReactions
        42,  // DisableEntryReactions
        48,  // DisablePinnedDown
        50,  // DisableReactToBuddyShot
        61,  // DoDrivebys
        113, // UseSweptSphereFriendlyBlockingDetection
    };
    static constexpr int kDisableFlags[] = {
        8,   // AlwaysFlee
        15,  // CanBeOverwhelmed
        64,  // FleeIfVehicleDamaged
        65,  // FleeWhilstInVehicle
        13,  // CanArrest
        22,  // CanExecuteTarget
    };
    for (int id : kEnableFlags) PED::SET_PED_COMBAT_ATTRIBUTES(p, id, TRUE);
    for (int id : kDisableFlags) PED::SET_PED_COMBAT_ATTRIBUTES(p, id, FALSE);
}

void ViceHookNativeAdapter::set_ped_on_foot_combat_style(const EntityRef& ped, bool on_foot) {
    if (!ped.valid()) return;
    const Entity p = to_vh(ped);
    if (!ENTITY::DOES_ENTITY_EXIST(p)) return;
    // Verified GTA VI v1.0.2.1 values (Kerosene engine.h:265, b1794606036.h:22,69, bodyguards.cpp:115).
    PED::SET_PED_COMBAT_MOVEMENT(p, on_foot ? 2 : 0); // WillAdvance vs Stationary
    PED::SET_PED_COMBAT_ATTRIBUTES(p, 17, on_foot ? TRUE : FALSE); // CanChaseTargetOnFoot
}

void ViceHookNativeAdapter::set_ped_combat_stats(const EntityRef& ped, float accuracy_0_100, float /*range_m*/) {
    if (!ped.valid()) return;
    PED::SET_PED_ACCURACY(to_vh(ped), static_cast<int>(accuracy_0_100));
    PED::SET_PED_COMBAT_ABILITY(to_vh(ped), 2);
}

void ViceHookNativeAdapter::give_and_select_weapon(const EntityRef& ped, ModelKey weapon_key, bool holstered,
                                                   int slot_index, int crew_index) {
    if (!ped.valid() || weapon_key == 0) return;
    spawner_.give_weapon_async(ped, weapon_key, holstered, slot_index, crew_index);
}

void ViceHookNativeAdapter::set_ped_holstered(const EntityRef& ped, bool holstered) {
    if (!ped.valid()) return;
    if (holstered) {
        WEAPON::SET_CURRENT_PED_WEAPON(to_vh(ped), kWeaponUnarmedHash, TRUE, 0, FALSE, FALSE, 0);
    } else {
        const Hash best = WEAPON::GET_BEST_PED_WEAPON(to_vh(ped), FALSE, FALSE);
        if (best != 0 && best != kWeaponUnarmedHash) {
            WEAPON::SET_CURRENT_PED_WEAPON(to_vh(ped), best, TRUE, 0, FALSE, FALSE, 0);
        }
    }
}

void ViceHookNativeAdapter::register_target(const EntityRef& ped, const EntityRef& target) {
    if (!ped.valid() || !target.valid()) return;
    PED::REGISTER_TARGET(to_vh(ped), to_vh(target), TRUE);
}

void ViceHookNativeAdapter::task_combat_ped(const EntityRef& ped, const EntityRef& target) {
    if (!ped.valid() || !target.valid()) return;
    TASK::TASK_COMBAT_PED(to_vh(ped), to_vh(target), 0, 0, 0, 0);
}

void ViceHookNativeAdapter::task_driveby_target(const EntityRef& ped, const EntityRef& target) {
    if (!ped.valid() || !target.valid()) return;
    TASK::TASK_VEHICLE_SHOOT_AT_PED(to_vh(ped), to_vh(target), 1.0f);
}

void ViceHookNativeAdapter::task_drive_by(const EntityRef& ped, const EntityRef& target, float range_m) {
    if (!ped.valid() || !target.valid()) return;
    // Pass neutral defaults for p5-p7 (no verified firing-pattern hash exists in Kerosene).
    TASK::TASK_DRIVE_BY(to_vh(ped), to_vh(target), Entity{}, Vector3{0.0f, 0.0f, 0.0f}, range_m, 0, FALSE, 0u);
}

bool ViceHookNativeAdapter::is_ped_shooting(const EntityRef& ped) {
    if (!ped.valid()) return false;
    const Entity p = to_vh(ped);
    if (!ENTITY::DOES_ENTITY_EXIST(p)) return false;
    return PED::IS_PED_SHOOTING(p) != FALSE;
}

bool ViceHookNativeAdapter::is_ped_doing_driveby(const EntityRef& ped) {
    if (!ped.valid()) return false;
    const Entity p = to_vh(ped);
    if (!ENTITY::DOES_ENTITY_EXIST(p)) return false;
    return PED::IS_PED_DOING_DRIVEBY(p) != FALSE;
}

void ViceHookNativeAdapter::set_ped_infinite_ammo_clip(const EntityRef& ped, bool infinite) {
    if (!ped.valid()) return;
    const Entity p = to_vh(ped);
    if (!ENTITY::DOES_ENTITY_EXIST(p)) return;
    WEAPON::SET_PED_INFINITE_AMMO_CLIP(p, infinite ? TRUE : FALSE);
}

void ViceHookNativeAdapter::set_vehicle_influences_wanted_level(const EntityRef& veh, bool influences) {
    if (!veh.valid()) return;
    const Entity v = to_vh(veh);
    if (!ENTITY::DOES_ENTITY_EXIST(v)) return;
    VEHICLE::SET_VEHICLE_INFLUENCES_WANTED_LEVEL(v, influences ? TRUE : FALSE);
}

float ViceHookNativeAdapter::get_entity_health_ratio(const EntityRef& e) {
    if (!e.valid()) return 0.0f;
    const int hp = ENTITY::GET_ENTITY_HEALTH(to_vh(e));
    const int mx = ENTITY::GET_ENTITY_MAX_HEALTH(to_vh(e), FALSE);
    if (mx <= 0) return 0.0f;
    const float r = static_cast<float>(hp) / static_cast<float>(mx);
    return (r < 0.0f) ? 0.0f : (r > 1.0f ? 1.0f : r);
}

void ViceHookNativeAdapter::set_ped_godmode(const EntityRef& ped, bool on) {
    hygiene_.set_ped_godmode(ped, on);
}

void ViceHookNativeAdapter::set_ped_health_mult(const EntityRef& ped, float mult) {
    hygiene_.set_ped_health_mult(ped, mult);
}

void ViceHookNativeAdapter::set_ped_no_knockoff(const EntityRef& ped, bool no_knockoff) {
    hygiene_.set_ped_no_knockoff(ped, no_knockoff);
}

void ViceHookNativeAdapter::set_vehicle_indestructible(const EntityRef& veh, bool on) {
    hygiene_.set_vehicle_indestructible(veh, on);
}

void ViceHookNativeAdapter::auto_repair_if_damaged(const EntityRef& veh) {
    hygiene_.auto_repair_if_damaged(veh);
}

void ViceHookNativeAdapter::set_vehicle_top_speed_modifier(const EntityRef& veh, float modifier) {
    hygiene_.set_vehicle_top_speed_modifier(veh, modifier);
}

void ViceHookNativeAdapter::set_vehicle_is_racing(const EntityRef& veh, bool racing) {
    hygiene_.set_vehicle_is_racing(veh, racing);
}

void ViceHookNativeAdapter::revert_all_hygiene() {
    hygiene_.revert_all();
}

int ViceHookNativeAdapter::add_entity_blip(const EntityRef& e, uint32_t style_colour) {
    return hygiene_.add_entity_blip(e, style_colour);
}

void ViceHookNativeAdapter::remove_blip(int blip_id) {
    hygiene_.remove_blip(blip_id);
}

void ViceHookNativeAdapter::play_radio_cue(const Vec3& pos, float volume) {
    (void)pos;
    (void)volume;
    // Hook optional WAV/MP3 path via audioPlayAt once assets are packaged.
}

} // namespace convoy

#endif // CONVOY_WITH_VICEHOOK
