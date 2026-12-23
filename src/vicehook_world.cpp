#include "vicehook_world.h"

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

bool ViceHookWorld::get_vehicle_parts(const EntityRef& veh, std::vector<uint32_t>& out_parts, bool& out_truncated) {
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

bool ViceHookWorld::add_vehicle_part(const EntityRef& veh, uint32_t part_id) {
    if (!veh.valid() || part_id == 0) return false;
    return addVehiclePart(to_vh(veh), part_id) != FALSE;
}

bool ViceHookWorld::remove_vehicle_part(const EntityRef& veh, uint32_t part_id) {
    if (!veh.valid() || part_id == 0) return false;
    return removeVehiclePart(to_vh(veh), part_id) != FALSE;
}

bool ViceHookWorld::find_safe_ground_near(const Vec3& near_pos, float max_radius_m, Vec3& out_pos, float& out_heading_rad) {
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

bool ViceHookWorld::get_ground_z_at(const Vec3& pos, float& out_z) {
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

bool ViceHookWorld::get_aimed_entity(EntityRef& out_target) {
    Entity hit{};
    if (PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(0, reinterpret_cast<Any>(&hit)) && hit.valid()) {
        out_target = from_vh(hit);
        return true;
    }
    return false;
}

bool ViceHookWorld::find_closest_vehicle(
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

std::vector<ParkedSpotCandidate> ViceHookWorld::find_parked_ambient_vehicles(
    const Vec3& center, float min_dist_m, float max_dist_m, const std::vector<EntityRef>& exclude) {

    std::vector<ParkedSpotCandidate> out;
    int pool = 0;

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

            const float dz = pos.z - center.z;
            if (std::fabs(dz) > kMaxSameLevelDeltaZM) {
                continue;
            }

            if (VEHICLE::IS_VEHICLE_DRIVEABLE(v, FALSE, FALSE) == FALSE) {
                continue;
            }

            // GTA VI v1.0.2.1: IS_ENTITY_A_MISSION_ENTITY is TRUE for all ambient cars; allow pop 1..6 (7=mission, 8=delivery/scene).
            const uint32_t pop = static_cast<uint32_t>(ENTITY::GET_ENTITY_POPULATION_TYPE(v));
            if (!is_allowed_parked_pop_type(pop)) {
                continue;
            }

            const float spd = ENTITY::GET_ENTITY_SPEED(v);
            if (spd >= 0.5f) {
                continue;
            }

            if (VEHICLE::IS_VEHICLE_SEAT_FREE(v, -1) == FALSE) {
                continue;
            }

            const int pass = VEHICLE::GET_VEHICLE_NUMBER_OF_PASSENGERS(v);
            if (pass != 0) {
                continue;
            }

            const uint64_t model = get_entity_model64(v);
            if (is_model_boat64(model)) {
                continue;
            }
            if (is_model_train64(model)) {
                continue;
            }

            out.push_back(ParkedSpotCandidate{ref, pos, ENTITY::GET_ENTITY_HEADING(v)});
        }
    }

    return out;
}

bool ViceHookWorld::delete_ambient_vehicle(const EntityRef& vehicle) {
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

} // namespace convoy

#endif // CONVOY_WITH_VICEHOOK
