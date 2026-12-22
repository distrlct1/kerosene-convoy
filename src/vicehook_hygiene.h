#pragma once

#ifdef CONVOY_WITH_VICEHOOK

#include "convoy_types.h"

#include <cstdint>
#include <vector>

namespace convoy {

// Tracks modified vehicles, peds, and active map blips and reverts all changes on exit.
class ViceHookHygiene {
public:
    ~ViceHookHygiene();

    void set_ped_godmode(const EntityRef& ped, bool on);
    void set_ped_health_mult(const EntityRef& ped, float mult);
    void set_ped_no_knockoff(const EntityRef& ped, bool no_knockoff);
    void set_vehicle_indestructible(const EntityRef& veh, bool on);
    void auto_repair_if_damaged(const EntityRef& veh);
    void set_vehicle_top_speed_modifier(const EntityRef& veh, float modifier);
    void set_vehicle_is_racing(const EntityRef& veh, bool racing);
    void set_vehicle_siren(const EntityRef& veh, bool on, bool muted);
    int add_entity_blip(const EntityRef& e, uint32_t style_colour);
    void remove_blip(int blip_id);
    void revert_all();

private:
    void track_vehicle(const EntityRef& v);
    void track_ped(const EntityRef& p);

    std::vector<EntityRef> modified_vehicles_;
    std::vector<EntityRef> modified_peds_;
    std::vector<int> active_blips_;
};

} // namespace convoy

#endif // CONVOY_WITH_VICEHOOK
