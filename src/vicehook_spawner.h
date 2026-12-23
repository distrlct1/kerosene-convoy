#pragma once

#ifdef CONVOY_WITH_VICEHOOK

#include "convoy_types.h"
#include "native_adapter.h"

#include <cstdint>
#include <vector>

struct KeroseneApiV1;

namespace convoy {

// Dispatches async vehicle and ped spawns onto Kerosene post_job worker fibers.
class ViceHookSpawner {
public:
    explicit ViceHookSpawner(const KeroseneApiV1* api);
    ~ViceHookSpawner();

    uint64_t spawn_vehicle_begin(ModelKey key, const Vec3& pos, float heading_rad);
    uint64_t spawn_ped_begin(ModelKey key, const Vec3& pos, float heading_rad);
    SpawnPollStatus spawn_poll(uint64_t handle, EntityRef& out_entity);
    void spawn_cancel(uint64_t handle);
    void delete_entity(const EntityRef& e);
    ModelKey resolve_model_key(const char* name);
    bool give_weapon_async(const EntityRef& ped, ModelKey weapon_key, bool holstered,
                           int slot_index = -1, int crew_index = -1);

private:
    struct PendingJobSpawn {
        uint64_t token = 0;
        volatile long state = 0; // 0 = pending, 1 = ready, 2 = failed, 3 = limit_reached
        volatile long canceled = 0;
        uint64_t entity_a = 0;
        uint64_t entity_b = 0;
    };

    const KeroseneApiV1* api_;
    uint64_t next_spawn_token_ = 1;
    std::vector<PendingJobSpawn*> pending_spawns_;
};

} // namespace convoy

#endif // CONVOY_WITH_VICEHOOK
