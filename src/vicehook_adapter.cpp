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
#include <cmath>
#include <cstdio>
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

// Corroborated boat/train checks invoked with 64-bit model key (matches Kerosene game.cpp pattern).
inline bool is_model_boat64(uint64_t key) {
    return key != 0 && (vh::invoke<uint64_t>(0xA48BC4EA86630383ull, key) & 0xFFull) != 0;
}

inline bool is_model_train64(uint64_t key) {
    return key != 0 && (vh::invoke<uint64_t>(0x3E120E8B03F73707ull, key) & 0xFFull) != 0;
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
    out_parts.clear();
    out_truncated = false;
    if (!veh.valid()) return false;
    const Entity v = to_vh(veh);
    if (!ENTITY::DOES_ENTITY_EXIST(v)) return false;

    constexpr int kInitialCap = 256;
    constexpr int kMaxCap = 2048;
    std::vector<uint32_t> buf(kInitialCap, 0u);
    int n = getVehicleParts(v, buf.data(), kInitialCap);
    if (n < 0) return false;
    if (n > kInitialCap) {
        const int retry_cap = std::min(n, kMaxCap);
        buf.assign(static_cast<size_t>(retry_cap), 0u);
        n = getVehicleParts(v, buf.data(), retry_cap);
        if (n < 0) return false;
    }
    const int buf_cap = static_cast<int>(buf.size());
    out_truncated = (n > buf_cap);
    const int keep = std::min(n, buf_cap);
    buf.resize(static_cast<size_t>(keep));
    out_parts = std::move(buf);
    return true;
}

bool ViceHookNativeAdapter::add_vehicle_part(const EntityRef& veh, uint32_t part_id) {
    if (!veh.valid() || part_id == 0) return false;
    return addVehiclePart(to_vh(veh), part_id) != FALSE;
}

bool ViceHookNativeAdapter::remove_vehicle_part(const EntityRef& veh, uint32_t part_id) {
    if (!veh.valid() || part_id == 0) return false;
    return removeVehiclePart(to_vh(veh), part_id) != FALSE;
}

bool ViceHookNativeAdapter::find_safe_ground_near(const Vec3& near_pos, float max_radius_m, Vec3& out_pos, float& out_heading_rad) {
    Vector3 node_pos = to_vh_vec(near_pos);
    float node_heading = 0.0f;
    // GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(Vector3, &outPos, &outHeading, nodeType, zMeasureMult, zTolerance)
    if (PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(
            to_vh_vec(near_pos),
            reinterpret_cast<Any>(&node_pos),
            reinterpret_cast<Any>(&node_heading),
            1, 3.0f, FALSE)) {
        const float dx = node_pos.x - near_pos.x;
        const float dy = node_pos.y - near_pos.y;
        if ((dx * dx + dy * dy) <= (max_radius_m * max_radius_m)) {
            out_pos = from_vh_vec(node_pos);
            out_heading_rad = node_heading;
            return true;
        }
    }
    // Fallback to ground Z probe
    float gz = near_pos.z;
    Vector3 normal{};
    if (MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(
            to_vh_vec(Vec3{near_pos.x, near_pos.y, near_pos.z + 25.0f}),
            reinterpret_cast<Any>(&gz),
            reinterpret_cast<Any>(&normal))) {
        out_pos = Vec3{near_pos.x, near_pos.y, gz + 0.5f};
        out_heading_rad = out_heading_rad;
        return true;
    }
    return false;
}

bool ViceHookNativeAdapter::get_ground_z_at(const Vec3& pos, float& out_z) {
    float gz = pos.z;
    Vector3 normal{};
    if (MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(
            to_vh_vec(Vec3{pos.x, pos.y, pos.z + 25.0f}),
            reinterpret_cast<Any>(&gz),
            reinterpret_cast<Any>(&normal))) {
        out_z = gz;
        return true;
    }
    return false;
}

bool ViceHookNativeAdapter::get_aimed_entity(EntityRef& out_target) {
    Entity hit{};
    if (PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(0, reinterpret_cast<Any>(&hit)) && hit.valid()) {
        out_target = from_vh(hit);
        return true;
    }
    return false;
}

bool ViceHookNativeAdapter::find_closest_vehicle(
    float max_dist_m,
    const std::vector<EntityRef>& exclude,
    EntityRef& out_vehicle) {

    const Entity me = PLAYER::PLAYER_PED_ID();
    if (!me.valid() || !ENTITY::DOES_ENTITY_EXIST(me)) return false;

    const Vector3 my_pos = ENTITY::GET_ENTITY_COORDS(me, TRUE);
    const Entity my_veh = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);

    const int total = worldGetAll(VH_WORLD_VEHICLES, nullptr, 0);
    if (total <= 0) return false;

    std::vector<Entity> vehs(static_cast<size_t>(total));
    const int n = worldGetAll(VH_WORLD_VEHICLES, vehs.data(), total);
    if (n <= 0) return false;

    float best_dist_sq = max_dist_m * max_dist_m;
    Entity best{};

    for (int i = 0; i < n; ++i) {
        const Entity v = vehs[i];
        if (!v.valid() || v == my_veh) continue;

        const EntityRef ref = from_vh(v);
        if (std::find(exclude.begin(), exclude.end(), ref) != exclude.end()) continue;

        if (!ENTITY::DOES_ENTITY_EXIST(v) || ENTITY::IS_ENTITY_DEAD(v)) continue;
        if (!VEHICLE::IS_VEHICLE_DRIVEABLE(v, FALSE, FALSE)) continue;

        const Vector3 p = ENTITY::GET_ENTITY_COORDS(v, TRUE);
        const float dx = p.x - my_pos.x;
        const float dy = p.y - my_pos.y;
        const float dz = p.z - my_pos.z;
        const float dist_sq = dx * dx + dy * dy + dz * dz;
        if (dist_sq <= best_dist_sq) {
            best_dist_sq = dist_sq;
            best = v;
        }
    }

    if (!best.valid()) return false;
    out_vehicle = from_vh(best);
    return true;
}

std::vector<ParkedSpotCandidate> ViceHookNativeAdapter::find_parked_ambient_vehicles(
    const Vec3& center, float min_dist_m, float max_dist_m, const std::vector<EntityRef>& exclude) {

    std::vector<ParkedSpotCandidate> out;
    int pool = 0;
    int in_range = 0;
    int rej_z = 0;
    float sample_dz = 0.0f;
    int rej_drv = 0;
    int rej_pop = 0;
    uint32_t sample_pop = 0;
    int rej_spd = 0;
    float sample_spd = 0.0f;
    int rej_seat = 0;
    int rej_pass = 0;
    int sample_pass = 0;
    int rej_boat = 0;
    int rej_train = 0;

    const Entity me = PLAYER::PLAYER_PED_ID();
    const Entity my_veh = (me.valid() && ENTITY::DOES_ENTITY_EXIST(me))
        ? PED::GET_VEHICLE_PED_IS_USING(me, FALSE)
        : Entity{};

    const int total = worldGetAll(VH_WORLD_VEHICLES, nullptr, 0);
    if (total > 0) {
        std::vector<Entity> vehs(static_cast<size_t>(total));
        const int n = worldGetAll(VH_WORLD_VEHICLES, vehs.data(), total);
        pool = (n > 0) ? n : 0;

        for (int i = 0; i < pool; ++i) {
            const Entity v = vehs[i];
            if (!v.valid() || v == my_veh) continue;

            const EntityRef ref = from_vh(v);
            if (std::find(exclude.begin(), exclude.end(), ref) != exclude.end()) continue;
            if (!ENTITY::DOES_ENTITY_EXIST(v) || ENTITY::IS_ENTITY_DEAD(v) != FALSE) continue;

            const Vec3 pos = from_vh_vec(ENTITY::GET_ENTITY_COORDS(v, TRUE));
            const float dx = pos.x - center.x;
            const float dy = pos.y - center.y;
            const float dist = std::sqrt(dx * dx + dy * dy);
            if (dist < min_dist_m || dist > max_dist_m) continue;
            ++in_range;

            const float dz = pos.z - center.z;
            if (std::fabs(dz) > kMaxSameLevelDeltaZM) {
                if (rej_z == 0) sample_dz = dz;
                ++rej_z;
                continue;
            }

            if (VEHICLE::IS_VEHICLE_DRIVEABLE(v, FALSE, FALSE) == FALSE) {
                ++rej_drv;
                continue;
            }

            // GTA VI v1.0.2.1: IS_ENTITY_A_MISSION_ENTITY is TRUE for all ambient cars; allow pop 1..6 (7=mission, 8=delivery/scene).
            const uint32_t pop = static_cast<uint32_t>(ENTITY::GET_ENTITY_POPULATION_TYPE(v));
            if (!is_allowed_parked_pop_type(pop)) {
                if (rej_pop == 0) sample_pop = pop;
                ++rej_pop;
                continue;
            }

            const float spd = ENTITY::GET_ENTITY_SPEED(v);
            if (spd >= 0.5f) {
                if (rej_spd == 0) sample_spd = spd;
                ++rej_spd;
                continue;
            }

            if (VEHICLE::IS_VEHICLE_SEAT_FREE(v, -1) == FALSE) {
                ++rej_seat;
                continue;
            }

            const int pass = VEHICLE::GET_VEHICLE_NUMBER_OF_PASSENGERS(v);
            if (pass != 0) {
                if (rej_pass == 0) sample_pass = pass;
                ++rej_pass;
                continue;
            }

            const uint64_t model = get_entity_model64(v);
            if (is_model_boat64(model)) {
                ++rej_boat;
                continue;
            }
            if (is_model_train64(model)) {
                ++rej_train;
                continue;
            }

            out.push_back(ParkedSpotCandidate{ref, pos, ENTITY::GET_ENTITY_HEADING(v)});
        }
    }

    char msg[192] = {};
    std::snprintf(
        msg, sizeof(msg),
        "ParkedScan: pool=%d in_range=%d z=%d(sample=%.1f) drv=%d pop=%d(sample=%u) spd=%d(sample=%.1f) seat=%d pass=%d(sample=%d) boat=%d train=%d kept=%zu",
        pool, in_range, rej_z, sample_dz, rej_drv, rej_pop, sample_pop, rej_spd, sample_spd, rej_seat, rej_pass, sample_pass, rej_boat, rej_train, out.size());
    diag_.log(LogLevel::Info, 0.0, msg);
    return out;
}

bool ViceHookNativeAdapter::delete_ambient_vehicle(const EntityRef& vehicle) {
    if (!vehicle.valid()) return false;
    Entity e = to_vh(vehicle);
    if (!ENTITY::DOES_ENTITY_EXIST(e)) return true;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE);
    Entity ref = e;
    VEHICLE::DELETE_VEHICLE(reinterpret_cast<Any>(&ref));
    if (!ref.valid() || !ENTITY::DOES_ENTITY_EXIST(e)) return true;
    ref = e;
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&ref));
    return !ref.valid() || !ENTITY::DOES_ENTITY_EXIST(e);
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

std::vector<EntityRef> ViceHookNativeAdapter::find_hostile_threats(const Vec3& /*center*/, float /*radius_m*/) {
    // [PENDING PHASE 1 LIVE TRACE] Query nearby armed/hostile peds via worldGetAll(VH_WORLD_PEDS, ...)
    // once relationship-group / combat-target check natives are verified live.
    return {};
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
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(to_vh(ped), TRUE);
    PED::SET_PED_KEEP_TASK(to_vh(ped), TRUE);
    // [PENDING PHASE 1 LIVE TRACE] Bind dedicated convoy relationship group once relation ints are traced.
}

void ViceHookNativeAdapter::set_ped_combat_stats(const EntityRef& ped, float accuracy_0_100, float /*range_m*/) {
    if (!ped.valid()) return;
    PED::SET_PED_ACCURACY(to_vh(ped), static_cast<int>(accuracy_0_100));
    PED::SET_PED_COMBAT_ABILITY(to_vh(ped), 2);
}

void ViceHookNativeAdapter::give_and_select_weapon(const EntityRef& ped, ModelKey weapon_key, bool holstered) {
    if (!ped.valid() || weapon_key == 0) return;
    giveWeapon(to_vh(ped), static_cast<uint32_t>(weapon_key));
    if (!holstered) {
        WEAPON::SET_CURRENT_PED_WEAPON(to_vh(ped), static_cast<Hash>(weapon_key), TRUE, 0, FALSE, FALSE, 0);
    }
}

void ViceHookNativeAdapter::set_ped_holstered(const EntityRef& ped, bool holstered) {
    if (!ped.valid()) return;
    if (holstered) {
        WEAPON::SET_CURRENT_PED_WEAPON(to_vh(ped), 0xA2719263u /* unarmed fallback */, TRUE, 0, FALSE, FALSE, 0);
    } else {
        const Hash best = WEAPON::GET_BEST_PED_WEAPON(to_vh(ped), FALSE, FALSE);
        if (best != 0) {
            WEAPON::SET_CURRENT_PED_WEAPON(to_vh(ped), best, TRUE, 0, FALSE, FALSE, 0);
        }
    }
}

void ViceHookNativeAdapter::task_combat_ped(const EntityRef& ped, const EntityRef& target) {
    if (!ped.valid() || !target.valid()) return;
    TASK::TASK_COMBAT_PED(to_vh(ped), to_vh(target), 0, 0, 0, 0);
}

void ViceHookNativeAdapter::task_driveby_target(const EntityRef& ped, const EntityRef& target) {
    if (!ped.valid() || !target.valid()) return;
    TASK::TASK_VEHICLE_SHOOT_AT_PED(to_vh(ped), to_vh(target), 1.0f);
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
