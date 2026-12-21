#include "native_adapter.h"

#ifdef CONVOY_WITH_VICEHOOK

#include "kerosene_addon.h"
#include "main.h"
#include "types.h"
#include "nativecaller.h"
#include "natives.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <memory>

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

struct SpawnJobPayload {
    const KeroseneApiV1* api = nullptr;
    bool is_vehicle = true;
    ModelKey key = 0;
    Vec3 pos;
    float heading_rad = 0.0f;
    volatile long* state = nullptr;
    volatile long* canceled = nullptr;
    uint64_t* out_a = nullptr;
    uint64_t* out_b = nullptr;
};

void KEROSENE_CALL spawn_worker_job(void* user) {
    std::unique_ptr<SpawnJobPayload> p(static_cast<SpawnJobPayload*>(user));
    if (!p || !p->api || !p->state) return;

    if (InterlockedCompareExchange(p->canceled, 0, 0) != 0) {
        InterlockedExchange(p->state, 2);
        return;
    }

    uint64_t made[2] = {0, 0};
    const int32_t rc = p->is_vehicle
        ? p->api->spawn_vehicle(p->api->context, p->key, p->pos.x, p->pos.y, p->pos.z, p->heading_rad, made)
        : p->api->spawn_ped(p->api->context, p->key, p->pos.x, p->pos.y, p->pos.z, p->heading_rad, made);

    if (rc == KEROSENE_OK && (made[0] != 0 || made[1] != 0)) {
        if (InterlockedCompareExchange(p->canceled, 0, 0) != 0) {
            p->api->delete_spawned(p->api->context, made);
            InterlockedExchange(p->state, 2);
            return;
        }
        *p->out_a = made[0];
        *p->out_b = made[1];
        InterlockedExchange(p->state, 1);
    } else {
        InterlockedExchange(p->state, 2);
    }
}

} // namespace

ViceHookNativeAdapter::ViceHookNativeAdapter(const KeroseneApiV1* api, Diagnostics& diag)
    : api_(api), diag_(diag) {}

ViceHookNativeAdapter::~ViceHookNativeAdapter() {
    revert_all_hygiene();
    for (auto* p : pending_spawns_) {
        InterlockedExchange(&p->canceled, 1);
        delete p;
    }
    pending_spawns_.clear();
}

void ViceHookNativeAdapter::track_vehicle(const EntityRef& v) {
    if (!v.valid()) return;
    if (std::find(modified_vehicles_.begin(), modified_vehicles_.end(), v) == modified_vehicles_.end()) {
        modified_vehicles_.push_back(v);
    }
}

void ViceHookNativeAdapter::track_ped(const EntityRef& p) {
    if (!p.valid()) return;
    if (std::find(modified_peds_.begin(), modified_peds_.end(), p) == modified_peds_.end()) {
        modified_peds_.push_back(p);
    }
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
        snap.vehicle_model = ENTITY::GET_ENTITY_MODEL(veh);
        const Entity drv = VEHICLE::GET_PED_IN_VEHICLE_SEAT(veh, constants_.seat_driver);
        snap.is_driver = (drv == ped);
    } else {
        snap.speed_mps = ENTITY::GET_ENTITY_SPEED(ped);
    }
    return snap;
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
    return static_cast<ModelKey>(ENTITY::GET_ENTITY_MODEL(to_vh(e)));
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

bool ViceHookNativeAdapter::get_aimed_entity(EntityRef& out_target) {
    Entity hit{};
    if (PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(0, reinterpret_cast<Any>(&hit)) && hit.valid()) {
        out_target = from_vh(hit);
        return true;
    }
    return false;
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
    if (!api_ || !KEROSENE_API_HAS(api_, spawn_vehicle) || !KEROSENE_API_HAS(api_, post_job)) {
        return 0;
    }
    auto* slot = new PendingJobSpawn{};
    slot->token = next_spawn_token_++;
    pending_spawns_.push_back(slot);

    auto payload = std::make_unique<SpawnJobPayload>();
    payload->api = api_;
    payload->is_vehicle = true;
    payload->key = key;
    payload->pos = pos;
    payload->heading_rad = heading_rad;
    payload->state = &slot->state;
    payload->canceled = &slot->canceled;
    payload->out_a = &slot->entity_a;
    payload->out_b = &slot->entity_b;

    if (api_->post_job(api_->context, "Convoy vehicle spawn", spawn_worker_job, payload.get()) != KEROSENE_OK) {
        pending_spawns_.pop_back();
        delete slot;
        return 0;
    }
    payload.release();
    return slot->token;
}

uint64_t ViceHookNativeAdapter::spawn_ped_begin(ModelKey key, const Vec3& pos, float heading_rad) {
    if (!api_ || !KEROSENE_API_HAS(api_, spawn_ped) || !KEROSENE_API_HAS(api_, post_job)) {
        return 0;
    }
    auto* slot = new PendingJobSpawn{};
    slot->token = next_spawn_token_++;
    pending_spawns_.push_back(slot);

    auto payload = std::make_unique<SpawnJobPayload>();
    payload->api = api_;
    payload->is_vehicle = false;
    payload->key = key;
    payload->pos = pos;
    payload->heading_rad = heading_rad;
    payload->state = &slot->state;
    payload->canceled = &slot->canceled;
    payload->out_a = &slot->entity_a;
    payload->out_b = &slot->entity_b;

    if (api_->post_job(api_->context, "Convoy ped spawn", spawn_worker_job, payload.get()) != KEROSENE_OK) {
        pending_spawns_.pop_back();
        delete slot;
        return 0;
    }
    payload.release();
    return slot->token;
}

SpawnPollStatus ViceHookNativeAdapter::spawn_poll(uint64_t handle, EntityRef& out_entity) {
    for (auto it = pending_spawns_.begin(); it != pending_spawns_.end(); ++it) {
        PendingJobSpawn* p = *it;
        if (p->token != handle) continue;
        const long st = InterlockedCompareExchange(&p->state, 0, 0);
        if (st == 0) return SpawnPollStatus::Pending;
        if (st == 1) {
            out_entity = EntityRef{p->entity_a, p->entity_b};
            delete p;
            pending_spawns_.erase(it);
            return SpawnPollStatus::Ready;
        }
        delete p;
        pending_spawns_.erase(it);
        return SpawnPollStatus::Failed;
    }
    return SpawnPollStatus::Failed;
}

void ViceHookNativeAdapter::spawn_cancel(uint64_t handle) {
    for (auto* p : pending_spawns_) {
        if (p->token == handle) {
            InterlockedExchange(&p->canceled, 1);
            return;
        }
    }
}

void ViceHookNativeAdapter::delete_entity(const EntityRef& e) {
    if (!e.valid()) return;
    if (api_ && KEROSENE_API_HAS(api_, delete_spawned)) {
        const uint64_t h[2] = {e.a, e.b};
        if (api_->delete_spawned(api_->context, h) == KEROSENE_OK) return;
    }
    if (ENTITY::DOES_ENTITY_EXIST(to_vh(e))) {
        Entity handle = to_vh(e);
        ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&handle));
    }
}

ModelKey ViceHookNativeAdapter::resolve_model_key(const char* name) {
    if (!name || !*name) return 0;
    if (api_ && KEROSENE_API_HAS(api_, model_key)) {
        return static_cast<ModelKey>(api_->model_key(api_->context, name));
    }
    return 0;
}

void ViceHookNativeAdapter::set_entity_coords_heading(const EntityRef& e, const Vec3& pos, float heading_rad) {
    if (!e.valid()) return;
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(to_vh(e), to_vh_vec(pos), FALSE, FALSE, FALSE, 0.0f);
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

void ViceHookNativeAdapter::set_drive_cruise_speed(const EntityRef& ped, float speed_mps) {
    if (!ped.valid()) return;
    TASK::SET_DRIVE_TASK_CRUISE_SPEED(to_vh(ped), speed_mps);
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
    if (!veh.valid()) return;
    // SET_VEHICLE_SIREN (0x1B9107B9A2DDFF65, inferred-high in ViceHook HEAD natives.h)
    vh::invoke<void>(0x1B9107B9A2DDFF65ull, to_vh(veh), on ? TRUE : FALSE);
    VEHICLE::SET_VEHICLE_HAS_MUTED_SIRENS(to_vh(veh), muted ? TRUE : FALSE);
    gameFieldSet(to_vh(veh), "vehicle.siren.state", on ? 1.0 : 0.0);
    track_vehicle(veh);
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
        WEAPON::SET_CURRENT_PED_WEAPON(to_vh(ped), 0xA2719263u /* unarmed fallback; verify in Phase 1 */, TRUE, 0, FALSE, FALSE, 0);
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
    if (!ped.valid()) return;
    ENTITY::SET_ENTITY_INVINCIBLE(to_vh(ped), on ? TRUE : FALSE);
    if (on) track_ped(ped);
}

void ViceHookNativeAdapter::set_ped_health_mult(const EntityRef& ped, float mult) {
    if (!ped.valid() || mult <= 0.0f) return;
    const int mx = ENTITY::GET_ENTITY_MAX_HEALTH(to_vh(ped), FALSE);
    if (mx > 0) {
        ENTITY::SET_ENTITY_HEALTH(to_vh(ped), static_cast<int>(mx * mult), Entity{}, FALSE, FALSE);
    }
}

void ViceHookNativeAdapter::set_ped_no_knockoff(const EntityRef& ped, bool no_knockoff) {
    if (!ped.valid()) return;
    gameFieldSet(to_vh(ped), "ped.knock_off_vehicle", no_knockoff ? 1.0 : 0.0);
    if (no_knockoff) track_ped(ped);
}

void ViceHookNativeAdapter::set_vehicle_indestructible(const EntityRef& veh, bool on) {
    if (!veh.valid()) return;
    // Kerosene 0.14.2-alpha hygiene rule: retain parts & ALWAYS revert on disable/dismiss/unload.
    ENTITY::SET_ENTITY_INVINCIBLE(to_vh(veh), on ? TRUE : FALSE);
    VEHICLE::SET_VEHICLE_STRONG(to_vh(veh), on ? TRUE : FALSE);
    VEHICLE::SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED(to_vh(veh), on ? FALSE : TRUE);
    if (on) track_vehicle(veh);
}

void ViceHookNativeAdapter::auto_repair_if_damaged(const EntityRef& veh) {
    if (!veh.valid()) return;
    // Kerosene 0.14.2-alpha #256 lesson: repair ONLY when real damage exists.
    const float eng = VEHICLE::GET_VEHICLE_ENGINE_HEALTH(to_vh(veh));
    const float body = VEHICLE::GET_VEHICLE_BODY_HEALTH(to_vh(veh));
    if (eng < 995.0f || body < 995.0f) {
        VEHICLE::SET_VEHICLE_FIXED(to_vh(veh));
    }
}

void ViceHookNativeAdapter::set_vehicle_top_speed_modifier(const EntityRef& veh, float modifier) {
    if (!veh.valid()) return;
    gameFieldSet(to_vh(veh), "vehicle.top_speed_modifier", static_cast<double>(modifier));
    if (modifier != 1.0f) track_vehicle(veh);
}

void ViceHookNativeAdapter::revert_all_hygiene() {
    for (const auto& v : modified_vehicles_) {
        if (!v.valid()) continue;
        if (ENTITY::DOES_ENTITY_EXIST(to_vh(v))) {
            ENTITY::SET_ENTITY_INVINCIBLE(to_vh(v), FALSE);
            VEHICLE::SET_VEHICLE_STRONG(to_vh(v), FALSE);
            VEHICLE::SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED(to_vh(v), TRUE);
            gameFieldSet(to_vh(v), "vehicle.top_speed_modifier", 1.0);
        }
    }
    modified_vehicles_.clear();

    for (const auto& p : modified_peds_) {
        if (!p.valid()) continue;
        if (ENTITY::DOES_ENTITY_EXIST(to_vh(p))) {
            ENTITY::SET_ENTITY_INVINCIBLE(to_vh(p), FALSE);
            gameFieldSet(to_vh(p), "ped.knock_off_vehicle", 0.0);
        }
    }
    modified_peds_.clear();

    for (int id : active_blips_) {
        mapMarkerRemove(id);
    }
    active_blips_.clear();
}

int ViceHookNativeAdapter::add_entity_blip(const EntityRef& e, uint32_t style_colour) {
    if (!e.valid()) return 0;
    const int id = mapMarkerAddForEntity(to_vh(e), VH_MARKER_FRIENDLY);
    if (id > 0) {
        if (style_colour != 0) mapMarkerColour(id, style_colour);
        active_blips_.push_back(id);
    }
    return id;
}

void ViceHookNativeAdapter::remove_blip(int blip_id) {
    if (blip_id <= 0) return;
    mapMarkerRemove(blip_id);
    active_blips_.erase(std::remove(active_blips_.begin(), active_blips_.end(), blip_id), active_blips_.end());
}

void ViceHookNativeAdapter::play_radio_cue(const Vec3& pos, float volume) {
    (void)pos;
    (void)volume;
    // Hook optional WAV/MP3 path via audioPlayAt once assets are packaged.
}

} // namespace convoy

#endif // CONVOY_WITH_VICEHOOK
