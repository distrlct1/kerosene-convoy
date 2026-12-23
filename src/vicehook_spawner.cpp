#include "vicehook_spawner.h"

#ifdef CONVOY_WITH_VICEHOOK

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "kerosene_addon.h"
#include "main.h"
#include "types.h"
#include "nativecaller.h"
#include "natives.h"

#include <cstdio>
#include <memory>

namespace convoy {
namespace {

inline Entity to_vh(const EntityRef& r) noexcept {
    Entity e;
    e.a = r.a;
    e.b = r.b;
    return e;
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
    } else if (rc == KEROSENE_LIMIT) {
        InterlockedExchange(p->state, 3);
    } else {
        InterlockedExchange(p->state, 2);
    }
}

struct ArmJobPayload {
    const KeroseneApiV1* api = nullptr;
    EntityRef ped;
    uint32_t weapon_key = 0;
    bool holstered = false;
    int slot_index = -1;
    int crew_index = -1;
};

void log_arm_result(const KeroseneApiV1* api, int slot_index, int crew_index,
                    uint32_t weapon_key, uint32_t equipped, bool ok) {
    if (!api || !KEROSENE_API_HAS(api, log)) return;
    char msg[128] = {};
    std::snprintf(msg, sizeof(msg),
                  "Phase5: ARMED slot=%d crew=%d weapon=0x%08X equipped=0x%08X ok=%d",
                  slot_index, crew_index, weapon_key, equipped, ok ? 1 : 0);
    api->log(api->context, KEROSENE_LOG_INFO, msg);
}

uint32_t get_current_weapon_hash(Entity p) {
    alignas(16) uint64_t out[2] = {};
    vh::invoke<uint64_t>(0x465FE2ABC5781BB4ull, p, out, 0, FALSE);
    return static_cast<uint32_t>(out[0]);
}

void KEROSENE_CALL arm_worker_job(void* user) {
    std::unique_ptr<ArmJobPayload> job(static_cast<ArmJobPayload*>(user));
    if (!job || !job->ped.valid() || job->weapon_key == 0) return;
    const Entity p = to_vh(job->ped);
    if (!ENTITY::DOES_ENTITY_EXIST(p) || ENTITY::IS_ENTITY_DEAD(p) != FALSE) {
        log_arm_result(job->api, job->slot_index, job->crew_index, job->weapon_key, 0u, false);
        return;
    }

    // ViceHook giveWeapon wraps VI_GIVE_ITEM_TO_PED_ASYNC (0xF6B90B9A3B4F8493ull) with task token/pin/unpin on script fibers.
    if (giveWeapon(p, job->weapon_key) == FALSE) {
        log_arm_result(job->api, job->slot_index, job->crew_index, job->weapon_key, 0u, false);
        return;
    }
    if (!ENTITY::DOES_ENTITY_EXIST(p) || ENTITY::IS_ENTITY_DEAD(p) != FALSE) {
        log_arm_result(job->api, job->slot_index, job->crew_index, job->weapon_key, 0u, false);
        return;
    }

    const uint32_t ammo = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(p, job->weapon_key);
    if (ammo != 0) {
        int mx = 0;
        vh::invoke<uint64_t>(0x85DF36CC23E9EDD3ull, p, &mx, job->weapon_key);
        if (mx <= 0) mx = 9999;
        WEAPON::SET_PED_AMMO_BY_TYPE(p, ammo, mx, 0);
    }
    // Keep clip full without calling SET_AMMO_IN_CLIP (crashes GTA VI 1.0.2.1 per Kerosene ammo.cpp:6-7).
    WEAPON::SET_PED_INFINITE_AMMO_CLIP(p, TRUE);

    if (job->holstered) {
        WEAPON::SET_CURRENT_PED_WEAPON(p, kWeaponUnarmedHash, TRUE, 0, FALSE, FALSE, 0);
        const uint32_t eq = get_current_weapon_hash(p);
        log_arm_result(job->api, job->slot_index, job->crew_index, job->weapon_key, eq, eq == kWeaponUnarmedHash);
        return;
    }

    // Retry equip up to 4 times (mirrors Kerosene weapons.cpp:1351-1360).
    for (int i = 0; i < 4; ++i) {
        if (!ENTITY::DOES_ENTITY_EXIST(p) || ENTITY::IS_ENTITY_DEAD(p) != FALSE) {
            log_arm_result(job->api, job->slot_index, job->crew_index, job->weapon_key, 0u, false);
            return;
        }
        WEAPON::SET_CURRENT_PED_WEAPON(p, job->weapon_key, TRUE, 0, FALSE, FALSE, 0);
        for (int f = 0; f < 15; ++f) {
            const uint32_t eq = get_current_weapon_hash(p);
            if (eq == job->weapon_key) {
                log_arm_result(job->api, job->slot_index, job->crew_index, job->weapon_key, eq, true);
                return;
            }
            WAIT(0);
        }
    }
    const uint32_t final_eq = get_current_weapon_hash(p);
    log_arm_result(job->api, job->slot_index, job->crew_index, job->weapon_key, final_eq, final_eq == job->weapon_key);
}

} // namespace

ViceHookSpawner::ViceHookSpawner(const KeroseneApiV1* api)
    : api_(api) {}

ViceHookSpawner::~ViceHookSpawner() {
    for (auto* p : pending_spawns_) {
        InterlockedExchange(&p->canceled, 1);
        delete p;
    }
    pending_spawns_.clear();
}

uint64_t ViceHookSpawner::spawn_vehicle_begin(ModelKey key, const Vec3& pos, float heading_rad) {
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

uint64_t ViceHookSpawner::spawn_ped_begin(ModelKey key, const Vec3& pos, float heading_rad) {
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

SpawnPollStatus ViceHookSpawner::spawn_poll(uint64_t handle, EntityRef& out_entity) {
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
        return (st == 3) ? SpawnPollStatus::LimitReached : SpawnPollStatus::Failed;
    }
    return SpawnPollStatus::Failed;
}

void ViceHookSpawner::spawn_cancel(uint64_t handle) {
    for (auto* p : pending_spawns_) {
        if (p->token == handle) {
            InterlockedExchange(&p->canceled, 1);
            return;
        }
    }
}

void ViceHookSpawner::delete_entity(const EntityRef& e) {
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

ModelKey ViceHookSpawner::resolve_model_key(const char* name) {
    if (!name || !*name) return 0;
    if (api_ && KEROSENE_API_HAS(api_, model_key)) {
        return static_cast<ModelKey>(api_->model_key(api_->context, name));
    }
    return 0;
}

bool ViceHookSpawner::give_weapon_async(const EntityRef& ped, ModelKey weapon_key, bool holstered,
                                       int slot_index, int crew_index) {
    if (!api_ || !KEROSENE_API_HAS(api_, post_job) || !ped.valid() || weapon_key == 0) {
        return false;
    }
    auto payload = std::make_unique<ArmJobPayload>();
    payload->api = api_;
    payload->ped = ped;
    payload->weapon_key = static_cast<uint32_t>(weapon_key);
    payload->holstered = holstered;
    payload->slot_index = slot_index;
    payload->crew_index = crew_index;
    if (api_->post_job(api_->context, "Convoy arm ped", arm_worker_job, payload.get()) != KEROSENE_OK) {
        return false;
    }
    payload.release();
    return true;
}

} // namespace convoy

#endif // CONVOY_WITH_VICEHOOK
