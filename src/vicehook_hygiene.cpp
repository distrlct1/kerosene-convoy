#include "vicehook_hygiene.h"

#ifdef CONVOY_WITH_VICEHOOK

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "main.h"
#include "types.h"
#include "nativecaller.h"
#include "natives.h"

#include <algorithm>

namespace convoy {
namespace {

inline Entity to_vh(const EntityRef& r) noexcept {
    Entity e;
    e.a = r.a;
    e.b = r.b;
    return e;
}

} // namespace

ViceHookHygiene::~ViceHookHygiene() {
    revert_all();
}

void ViceHookHygiene::track_vehicle(const EntityRef& v) {
    if (!v.valid()) return;
    if (std::find(modified_vehicles_.begin(), modified_vehicles_.end(), v) == modified_vehicles_.end()) {
        modified_vehicles_.push_back(v);
    }
}

void ViceHookHygiene::track_ped(const EntityRef& p) {
    if (!p.valid()) return;
    if (std::find(modified_peds_.begin(), modified_peds_.end(), p) == modified_peds_.end()) {
        modified_peds_.push_back(p);
    }
}

void ViceHookHygiene::set_ped_godmode(const EntityRef& ped, bool on) {
    if (!ped.valid()) return;
    ENTITY::SET_ENTITY_INVINCIBLE(to_vh(ped), on ? TRUE : FALSE);
    if (on) track_ped(ped);
}

void ViceHookHygiene::set_ped_health_mult(const EntityRef& ped, float mult) {
    if (!ped.valid() || mult <= 0.0f) return;
    const int mx = ENTITY::GET_ENTITY_MAX_HEALTH(to_vh(ped), FALSE);
    if (mx > 0) {
        ENTITY::SET_ENTITY_HEALTH(to_vh(ped), static_cast<int>(mx * mult), Entity{}, FALSE, FALSE);
    }
}

void ViceHookHygiene::set_ped_no_knockoff(const EntityRef& ped, bool no_knockoff) {
    if (!ped.valid()) return;
    gameFieldSet(to_vh(ped), "ped.knock_off_vehicle", no_knockoff ? 1.0 : 0.0);
    if (no_knockoff) track_ped(ped);
}

void ViceHookHygiene::set_vehicle_indestructible(const EntityRef& veh, bool on) {
    if (!veh.valid()) return;
    // Kerosene 0.14.2-alpha hygiene rule: retain parts & ALWAYS revert on disable/dismiss/unload.
    ENTITY::SET_ENTITY_INVINCIBLE(to_vh(veh), on ? TRUE : FALSE);
    VEHICLE::SET_VEHICLE_STRONG(to_vh(veh), on ? TRUE : FALSE);
    VEHICLE::SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED(to_vh(veh), on ? FALSE : TRUE);
    if (on) {
        VEHICLE::SET_VEHICLE_FIXED(to_vh(veh));
        track_vehicle(veh);
    }
}

void ViceHookHygiene::auto_repair_if_damaged(const EntityRef& veh) {
    if (!veh.valid()) return;
    // Repair only when engine, body, or petrol tank health drops below full.
    const float eng = VEHICLE::GET_VEHICLE_ENGINE_HEALTH(to_vh(veh));
    const float body = VEHICLE::GET_VEHICLE_BODY_HEALTH(to_vh(veh));
    const float petrol = VEHICLE::GET_VEHICLE_PETROL_TANK_HEALTH(to_vh(veh));
    if (eng < 999.0f || body < 999.0f || petrol < 999.0f) {
        VEHICLE::SET_VEHICLE_FIXED(to_vh(veh));
    }
}

void ViceHookHygiene::set_vehicle_top_speed_modifier(const EntityRef& veh, float modifier) {
    if (!veh.valid()) return;
    gameFieldSet(to_vh(veh), "vehicle.top_speed_modifier", static_cast<double>(modifier));
    if (modifier != 1.0f) track_vehicle(veh);
}

void ViceHookHygiene::set_vehicle_is_racing(const EntityRef& veh, bool racing) {
    if (!veh.valid()) return;
    VEHICLE::SET_VEHICLE_IS_RACING(to_vh(veh), racing ? TRUE : FALSE);
    if (racing) track_vehicle(veh);
}

void ViceHookHygiene::set_vehicle_siren(const EntityRef& veh, bool on, bool muted) {
    if (!veh.valid()) return;
    // SET_VEHICLE_SIREN (0x1B9107B9A2DDFF65, inferred-high in ViceHook HEAD natives.h)
    vh::invoke<void>(0x1B9107B9A2DDFF65ull, to_vh(veh), on ? TRUE : FALSE);
    VEHICLE::SET_VEHICLE_HAS_MUTED_SIRENS(to_vh(veh), muted ? TRUE : FALSE);
    gameFieldSet(to_vh(veh), "vehicle.siren.state", on ? 1.0 : 0.0);
    track_vehicle(veh);
}

int ViceHookHygiene::add_entity_blip(const EntityRef& e, uint32_t style_colour) {
    if (!e.valid()) return 0;
    const int id = mapMarkerAddForEntity(to_vh(e), VH_MARKER_FRIENDLY);
    if (id > 0) {
        if (style_colour != 0) mapMarkerColour(id, style_colour);
        active_blips_.push_back(id);
    }
    return id;
}

void ViceHookHygiene::remove_blip(int blip_id) {
    if (blip_id <= 0) return;
    mapMarkerRemove(blip_id);
    active_blips_.erase(std::remove(active_blips_.begin(), active_blips_.end(), blip_id), active_blips_.end());
}

void ViceHookHygiene::revert_all() {
    for (const auto& v : modified_vehicles_) {
        if (!v.valid()) continue;
        if (ENTITY::DOES_ENTITY_EXIST(to_vh(v))) {
            ENTITY::SET_ENTITY_INVINCIBLE(to_vh(v), FALSE);
            VEHICLE::SET_VEHICLE_STRONG(to_vh(v), FALSE);
            VEHICLE::SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED(to_vh(v), TRUE);
            VEHICLE::SET_VEHICLE_IS_RACING(to_vh(v), FALSE);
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

} // namespace convoy

#endif // CONVOY_WITH_VICEHOOK
