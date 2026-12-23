#pragma once

#ifdef CONVOY_WITH_VICEHOOK

#include "convoy_types.h"
#include "native_adapter.h"

#include <cstdint>
#include <vector>

namespace convoy {

// Handles ViceHook world queries, ground probes, ambient parked-car sweeps, and vehicle parts.
class ViceHookWorld {
public:
    bool get_vehicle_parts(const EntityRef& veh, std::vector<uint32_t>& out_parts, bool& out_truncated);
    bool add_vehicle_part(const EntityRef& veh, uint32_t part_id);
    bool remove_vehicle_part(const EntityRef& veh, uint32_t part_id);
    bool find_safe_ground_near(const Vec3& near_pos, float max_radius_m, Vec3& out_pos, float& out_heading_rad);
    bool get_ground_z_at(const Vec3& pos, float& out_z);
    bool get_aimed_entity(EntityRef& out_target);
    bool find_closest_vehicle(float max_dist_m, const std::vector<EntityRef>& exclude, EntityRef& out_vehicle);
    std::vector<ParkedSpotCandidate> find_parked_ambient_vehicles(
        const Vec3& center, float min_dist_m, float max_dist_m, const std::vector<EntityRef>& exclude);
    bool delete_ambient_vehicle(const EntityRef& vehicle);
};

} // namespace convoy

#endif // CONVOY_WITH_VICEHOOK
