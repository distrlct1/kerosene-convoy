#include "fleet_manager.h"
#include "convoy_math.h"

#include <algorithm>
#include <cstdio>
#include <vector>

namespace convoy {
namespace {

constexpr int kFaultThreshold = 5;

std::string truncate_toast_label(const std::string& text, size_t max_chars) {
    if (text.size() <= max_chars) return text;
    if (max_chars <= 3) return text.substr(0, max_chars);
    return text.substr(0, max_chars - 3) + "...";
}

} // namespace

FleetManager::FleetManager(
    INativeAdapter& adapter,
    Diagnostics& diag,
    ConvoyConfig& config,
    SpawnManager& spawner,
    DrivingCallRecorder& trace,
    DrivingController& driving)
    : adapter_(adapter)
    , diag_(diag)
    , config_(config)
    , spawner_(spawner)
    , trace_(trace)
    , driving_(driving) {}

void FleetManager::set_notify_callback(NotifyFn fn) {
    notify_cb_ = std::move(fn);
}

void FleetManager::notify_user(const char* msg) const {
    if (notify_cb_ && msg && *msg) {
        notify_cb_(msg);
    }
}

ModelKey FleetManager::resolve_slot_vehicle_key(int slot_index, const PlayerSnapshot& player) const {
    const SlotConfig& s = config_.slots[slot_index];
    if (s.vehicle_mode == VehicleMode::MatchPlayer && player.vehicle_model != 0) {
        return player.vehicle_model;
    }
    if (s.vehicle_key != 0) {
        return s.vehicle_key;
    }
    return adapter_.resolve_model_key("buffalo");
}

ModelKey FleetManager::resolve_slot_ped_key(int slot_index, int crew_idx) const {
    const SlotConfig& s = config_.slots[slot_index];
    if (crew_idx >= 0 && crew_idx < kMaxCrewPerSlot && s.ped_keys[crew_idx] != 0) {
        return s.ped_keys[crew_idx];
    }
    return adapter_.resolve_model_key("a_m_m_aa_corporate_formal_mixed_high_00");
}

void FleetManager::deploy_all(
    std::vector<ConvoyUnit>& units,
    double now_s,
    const TransitionFn& transition) {

    const double t = (now_s > last_now_s_) ? now_s : last_now_s_;
    last_now_s_ = t;
    const PlayerSnapshot player = adapter_.query_player();
    if (!player.valid) {
        diag_.log_rate_limited("deploy_no_player", LogLevel::Warning, t, "Cannot deploy convoy: no player ped yet.");
        return;
    }

    const int cap = static_cast<int>(units.size());
    if (static_cast<int>(config_.slots.size()) < cap) {
        config_.slots.resize(static_cast<size_t>(cap));
    }

    deployed_ = true;
    int guards_remaining = clamp_val(config_.total_guard_cap, 1, kMaxGuardCap);
    const int target_slots = clamp_val(config_.escort_vehicle_count, 0, cap);

    for (int i = 0; i < cap; ++i) {
        ConvoyUnit& u = units[i];
        SlotConfig& sc = config_.slots[i];
        if (i >= target_slots || guards_remaining <= 0) {
            continue;
        }
        sc.enabled = true;
        if (u.state != UnitState::Unspawned && u.state != UnitState::Dismissed && u.state != UnitState::Faulted) {
            continue;
        }

        const Vec3 local_off = compute_formation_offset_rad(
            config_.formation_preset, i, target_slots,
            config_.spawn_distance_m, config_.lateral_offset_m,
            config_.dynamic_narrow_collapse, player.speed_mps, false);
        Vec3 spawn_pos = local_to_world_rad(player.position, player.heading_rad, local_off);
        float spawn_heading = player.heading_rad;
        adapter_.find_safe_ground_near(spawn_pos, 40.0f, spawn_pos, spawn_heading);

        u.consecutive_faults = 0;
        u.stuck_attempts = 0;
        u.stuck_timer_s = 0.0;
        u.last_auto_repair_s = -10.0;
        u.last_progress_pos = spawn_pos;
        u.is_holding_stay = false;
        u.custom_name.clear();
        u.posted = false;
        u.catchup_vehicle_requested = false;
        u.pending_vehicle_spawn = true;
        u.pending_crew_spawns = clamp_val(sc.crew_count, 1, guards_remaining);
        guards_remaining -= u.pending_crew_spawns;

        const ModelKey vkey = resolve_slot_vehicle_key(i, player);
        spawner_.enqueue(i, -1, SpawnKind::Vehicle, vkey, spawn_pos, spawn_heading, t);
        for (int k = 0; k < u.pending_crew_spawns; ++k) {
            const ModelKey pkey = resolve_slot_ped_key(i, k);
            const Vec3 ped_pos{spawn_pos.x + 1.5f * float(k + 1), spawn_pos.y, spawn_pos.z};
            spawner_.enqueue(i, k, SpawnKind::Ped, pkey, ped_pos, spawn_heading, t);
        }

        transition(u, UnitState::Spawning, t);
    }

    diag_.log(LogLevel::Info, t, "Convoy deployment queued.");
}

void FleetManager::cleanup_unit_entities(ConvoyUnit& u) {
    const EntityRef saved_veh = u.vehicle;
    const EntityRef saved_drv = u.crew[0];
    driving_.stop_companion_chase(u, last_now_s_);
    apply_unit_hygiene(u, false);
    if (u.blip_id > 0) {
        adapter_.remove_blip(u.blip_id);
        u.blip_id = 0;
    }
    for (auto& ped : u.crew) {
        if (ped.valid()) {
            adapter_.delete_entity(ped);
            ped = EntityRef{};
        }
    }
    if (saved_veh.valid() || saved_drv.valid()) {
        const bool drv_exists = saved_drv.valid() && adapter_.entity_exists(saved_drv);
        const bool seat_free = saved_veh.valid() && adapter_.is_vehicle_seat_free(saved_veh, adapter_.constants().seat_driver);
        const float veh_speed = saved_veh.valid() ? adapter_.get_entity_speed_mps(saved_veh) : 0.0f;
        char dmsg[128];
        std::snprintf(dmsg, sizeof(dmsg),
            "Post-dismiss slot %d: driver_ped_exists=%d driver_seat_free=%d veh_speed=%.2f",
            u.slot_index + 1, drv_exists ? 1 : 0, seat_free ? 1 : 0, veh_speed);
        diag_.log(LogLevel::Info, last_now_s_, dmsg);
    }
    if (u.vehicle.valid()) {
        if (!u.vehicle_adopted) {
            adapter_.delete_entity(u.vehicle);
        }
        u.vehicle = EntityRef{};
    }
    u.vehicle_model = 0;
    u.vehicle_label.clear();
    u.custom_name.clear();
    u.driver_label.clear();
    u.vehicle_adopted = false;
    u.veh_indestructible_applied = false;
    u.veh_speed_mod_applied = false;
    u.veh_racing_applied = false;
    u.crew_alive_count = 0;
    u.pending_vehicle_spawn = false;
    u.pending_crew_spawns = 0;
    u.last_auto_repair_s = -10.0;
    driving_.reset_drive_tracking(u, last_now_s_);
}

void FleetManager::dismiss_all(
    std::vector<ConvoyUnit>& units,
    double now_s,
    const TransitionFn& transition) {

    deployed_ = false;
    batch_ = SavedSpawnBatch{};
    batch_car_by_slot_.clear();
    pending_part_restores_.clear();
    spawner_.bump_generation_and_cancel_all();

    for (auto& u : units) {
        if (u.state != UnitState::Unspawned) {
            transition(u, UnitState::Dismissed, now_s);
        }
        cleanup_unit_entities(u);
        transition(u, UnitState::Unspawned, now_s);
    }
    adapter_.revert_all_hygiene();
    diag_.log(LogLevel::Info, now_s, "Convoy dismissed and entity hygiene reverted.");
}

void FleetManager::reset_all(
    std::vector<ConvoyUnit>& units,
    double now_s,
    const TransitionFn& transition) {

    dismiss_all(units, now_s, transition);
    for (auto& u : units) {
        u.consecutive_faults = 0;
        u.stuck_attempts = 0;
        u.stuck_timer_s = 0.0;
        u.posted = false;
        u.is_holding_stay = false;
        u.next_respawn_at_s = 0.0;
    }
}

TargetVehicleView FleetManager::inspect_target_vehicle(
    const std::vector<ConvoyUnit>& units,
    bool include_world_pos) const {

    TargetVehicleView view;
    std::vector<EntityRef> exclude;
    exclude.reserve(units.size());
    for (const auto& u : units) {
        if (u.vehicle.valid()) {
            exclude.push_back(u.vehicle);
        }
    }

    EntityRef target_veh{};
    if (adapter_.find_closest_vehicle(50.0f, exclude, target_veh) && target_veh.valid()) {
        const ModelKey model = adapter_.get_entity_model(target_veh);
        view.vehicle_label = adapter_.get_vehicle_display_name(target_veh, model);
        if (include_world_pos) {
            view.has_world_pos = true;
            view.world_pos = adapter_.get_entity_coords(target_veh);
        }
        if (adapter_.entity_is_dead(target_veh) || !adapter_.is_vehicle_driveable(target_veh)) {
            view.status = TargetVehicleStatus::NotDriveable;
        } else if (adapter_.is_vehicle_locked(target_veh)) {
            view.status = TargetVehicleStatus::Locked;
        } else {
            view.status = TargetVehicleStatus::Ready;
        }
        return view;
    }

    EntityRef any_veh{};
    if (adapter_.find_closest_vehicle(50.0f, {}, any_veh) && any_veh.valid()) {
        for (int i = 0; i < static_cast<int>(units.size()); ++i) {
            if (units[i].vehicle == any_veh) {
                view.status = TargetVehicleStatus::AlreadyInFleet;
                view.existing_slot_index = i;
                view.vehicle_label = units[i].vehicle_label.empty()
                    ? adapter_.get_vehicle_display_name(any_veh, adapter_.get_entity_model(any_veh))
                    : units[i].vehicle_label;
                if (include_world_pos) {
                    view.has_world_pos = true;
                    view.world_pos = adapter_.get_entity_coords(any_veh);
                }
                return view;
            }
        }
    }

    view.status = TargetVehicleStatus::None;
    return view;
}

AdoptResult FleetManager::adopt_closest_vehicle(
    std::vector<ConvoyUnit>& units,
    double now_s,
    const TransitionFn& transition,
    int* out_slot_index,
    std::string* out_vehicle_label) {

    if (out_slot_index) *out_slot_index = -1;
    if (out_vehicle_label) out_vehicle_label->clear();
    const double t = (now_s > last_now_s_) ? now_s : last_now_s_;
    last_now_s_ = t;

    const int cap = static_cast<int>(units.size());
    if (static_cast<int>(config_.slots.size()) < cap) {
        config_.slots.resize(static_cast<size_t>(cap));
    }

    // Exclude every vehicle already assigned to any slot, including Faulted slots.
    std::vector<EntityRef> exclude;
    exclude.reserve(units.size());
    for (const auto& u : units) {
        if (u.vehicle.valid()) {
            exclude.push_back(u.vehicle);
        }
    }

    EntityRef target_veh{};
    if (!adapter_.find_closest_vehicle(50.0f, exclude, target_veh) || !target_veh.valid()) {
        EntityRef any_veh{};
        if (adapter_.find_closest_vehicle(50.0f, {}, any_veh) && any_veh.valid()) {
            for (int i = 0; i < cap; ++i) {
                if (units[i].vehicle == any_veh) {
                    if (out_slot_index) *out_slot_index = i;
                    if (out_vehicle_label) {
                        *out_vehicle_label = units[i].vehicle_label.empty()
                            ? adapter_.get_vehicle_display_name(any_veh, adapter_.get_entity_model(any_veh))
                            : units[i].vehicle_label;
                    }
                    return AdoptResult::AlreadyInConvoy;
                }
            }
        }
        return AdoptResult::NoVehicleInView;
    }

    const ModelKey target_model = adapter_.get_entity_model(target_veh);
    const std::string target_label = adapter_.get_vehicle_display_name(target_veh, target_model);
    if (out_vehicle_label) *out_vehicle_label = target_label;

    if (adapter_.entity_is_dead(target_veh) || !adapter_.is_vehicle_driveable(target_veh)) {
        return AdoptResult::NotDriveable;
    }
    if (adapter_.is_vehicle_locked(target_veh)) {
        diag_.log_rate_limited("adopt_locked", LogLevel::Info, now_s, "Car is locked. Driver not assigned.");
        return AdoptResult::VehicleLocked;
    }

    for (int i = 0; i < cap; ++i) {
        if (units[i].vehicle == target_veh) {
            if (out_slot_index) *out_slot_index = i;
            return AdoptResult::AlreadyInConvoy;
        }
    }

    // Never overwrite a slot that still holds a vehicle handle.
    int slot_idx = -1;
    for (int i = 0; i < cap; ++i) {
        if (!units[i].vehicle.valid() &&
            (units[i].state == UnitState::Unspawned || units[i].state == UnitState::Dismissed || units[i].state == UnitState::Faulted)) {
            slot_idx = i;
            break;
        }
    }
    if (slot_idx < 0) {
        return AdoptResult::ConvoyFull;
    }

    ConvoyUnit& u = units[slot_idx];
    SlotConfig& sc = config_.slots[slot_idx];
    sc.enabled = true;
    if (config_.escort_vehicle_count < slot_idx + 1) {
        config_.escort_vehicle_count = slot_idx + 1;
    }

    const Vec3 veh_pos = adapter_.get_entity_coords(target_veh);
    const float veh_heading = adapter_.get_entity_heading_rad(target_veh);

    deployed_ = true;
    u.vehicle = target_veh;
    u.vehicle_model = target_model;
    u.vehicle_label = target_label;
    u.custom_name.clear();
    u.driver_label = sc.ped_archetypes[0];
    u.vehicle_adopted = true;
    u.consecutive_faults = 0;
    u.stuck_attempts = 0;
    u.stuck_timer_s = 0.0;
    u.last_auto_repair_s = -10.0;
    u.last_progress_pos = veh_pos;
    u.is_holding_stay = false;
    u.posted = false;
    u.catchup_vehicle_requested = false;

    adapter_.set_vehicle_lights(target_veh, sc.lights_mode);
    adapter_.set_vehicle_limit_speed_inactive(target_veh, config_.limit_when_inactive);
    if (config_.hud_map_blips_enabled) {
        u.blip_id = adapter_.add_entity_blip(target_veh, 0);
    }
    apply_unit_hygiene(u, true);

    const int crew_to_spawn = 1; // Drivers-only mode: 1 driver per adopted vehicle.

    u.pending_vehicle_spawn = false;
    u.pending_crew_spawns = crew_to_spawn;
    for (int k = 0; k < crew_to_spawn; ++k) {
        const ModelKey pkey = resolve_slot_ped_key(slot_idx, k);
        const Vec3 ped_pos{veh_pos.x + 1.5f * float(k + 1), veh_pos.y, veh_pos.z};
        spawner_.enqueue(slot_idx, k, SpawnKind::Ped, pkey, ped_pos, veh_heading, t);
    }

    transition(u, UnitState::Spawning, t);
    if (out_slot_index) *out_slot_index = slot_idx;

    char msg[64];
    std::snprintf(msg, sizeof(msg), "Adopted closest vehicle into slot %d.", slot_idx + 1);
    diag_.log(LogLevel::Info, t, msg);
    return AdoptResult::Adopted;
}

DriverStatus FleetManager::get_driver_status(
    const std::vector<ConvoyUnit>& units,
    int slot_index) const {

    if (slot_index < 0 || slot_index >= static_cast<int>(units.size())) return DriverStatus::None;
    const ConvoyUnit& u = units[slot_index];
    if (!u.vehicle.valid() && !u.crew[0].valid() && u.pending_crew_spawns == 0) {
        return DriverStatus::None;
    }
    if (u.pending_crew_spawns > 0) {
        return DriverStatus::Spawning;
    }
    if (!u.crew[0].valid() || !adapter_.entity_exists(u.crew[0])) {
        return DriverStatus::Missing;
    }
    if (adapter_.entity_is_dead(u.crew[0])) {
        return DriverStatus::Dead;
    }
    return DriverStatus::Active;
}

bool FleetManager::remove_driver(
    std::vector<ConvoyUnit>& units,
    int slot_index,
    double now_s,
    const TransitionFn& transition) {

    if (slot_index < 0 || slot_index >= static_cast<int>(units.size())) return false;
    ConvoyUnit& u = units[slot_index];
    if (!u.vehicle.valid() && !u.crew[0].valid() && u.pending_crew_spawns == 0) {
        return false; // Idempotent no-op for already-empty slot.
    }

    const EntityRef saved_veh = u.vehicle;
    const EntityRef saved_drv = u.crew[0];
    spawner_.cancel_slot(slot_index);
    batch_car_by_slot_.erase(slot_index);
    pending_part_restores_.erase(
        std::remove_if(pending_part_restores_.begin(), pending_part_restores_.end(),
                       [slot_index](const PendingPartRestore& pr) { return pr.slot_index == slot_index; }),
        pending_part_restores_.end());
    driving_.stop_companion_chase(u, now_s);
    apply_unit_hygiene(u, false);

    // Delete only addon-created driver/crew peds. Never delete or modify the vehicle entity.
    for (auto& ped : u.crew) {
        if (ped.valid()) {
            if (adapter_.entity_exists(ped)) {
                adapter_.delete_entity(ped);
            }
            ped = EntityRef{};
        }
    }
    if (saved_veh.valid() || saved_drv.valid()) {
        const bool drv_exists = saved_drv.valid() && adapter_.entity_exists(saved_drv);
        const bool seat_free = saved_veh.valid() && adapter_.is_vehicle_seat_free(saved_veh, adapter_.constants().seat_driver);
        const float veh_speed = saved_veh.valid() ? adapter_.get_entity_speed_mps(saved_veh) : 0.0f;
        char dmsg[128];
        std::snprintf(dmsg, sizeof(dmsg),
            "Post-dismiss slot %d: driver_ped_exists=%d driver_seat_free=%d veh_speed=%.2f",
            slot_index + 1, drv_exists ? 1 : 0, seat_free ? 1 : 0, veh_speed);
        diag_.log(LogLevel::Info, now_s, dmsg);
    }
    if (u.blip_id > 0) {
        adapter_.remove_blip(u.blip_id);
        u.blip_id = 0;
    }

    u.vehicle = EntityRef{};
    u.vehicle_model = 0;
    u.vehicle_label.clear();
    u.custom_name.clear();
    u.driver_label.clear();
    u.vehicle_adopted = false;
    u.veh_indestructible_applied = false;
    u.veh_speed_mod_applied = false;
    u.veh_racing_applied = false;
    u.crew_alive_count = 0;
    u.pending_vehicle_spawn = false;
    u.pending_crew_spawns = 0;
    u.posted = false;
    u.is_holding_stay = false;
    u.consecutive_faults = 0;
    u.stuck_attempts = 0;
    u.stuck_timer_s = 0.0;
    u.last_auto_repair_s = -10.0;
    transition(u, UnitState::Unspawned, now_s);
    if (active_unit_count(units) == 0) {
        deployed_ = false;
    } else {
        driving_.relink_downstream_slots(slot_index, units, now_s);
    }

    char msg[64];
    std::snprintf(msg, sizeof(msg), "Removed driver from slot %d (car intact).", slot_index + 1);
    diag_.log(LogLevel::Info, now_s, msg);
    return true;
}

void FleetManager::handle_spawn_result(
    std::vector<ConvoyUnit>& units,
    const SpawnResult& res,
    double now_s,
    const TransitionFn& transition) {

    if (res.slot_index < 0 || res.slot_index >= static_cast<int>(units.size())) return;
    ConvoyUnit& u = units[res.slot_index];

    if (res.canceled) {
        u.pending_vehicle_spawn = false;
        u.pending_crew_spawns = 0;
        return;
    }

    if (res.kind == SpawnKind::Vehicle) {
        u.pending_vehicle_spawn = false;
        auto batch_it = batch_car_by_slot_.find(res.slot_index);
        const bool in_saved_batch = (batch_it != batch_car_by_slot_.end());
        if (res.succeeded) {
            u.vehicle = res.entity;
            u.vehicle_model = adapter_.get_entity_model(u.vehicle);
            u.vehicle_label = adapter_.get_vehicle_display_name(u.vehicle, u.vehicle_model);
            u.driver_label = config_.slots[res.slot_index].ped_archetypes[0];
            adapter_.set_vehicle_on_ground(u.vehicle);
            adapter_.set_vehicle_lights(u.vehicle, config_.slots[res.slot_index].lights_mode);
            adapter_.set_vehicle_limit_speed_inactive(u.vehicle, config_.limit_when_inactive);
            if (config_.hud_map_blips_enabled) {
                u.blip_id = adapter_.add_entity_blip(u.vehicle, 0);
            }
            if (in_saved_batch) {
                u.custom_name = batch_it->second.custom_name;
                ++batch_.spawned;
                if (!batch_it->second.parts.empty()) {
                    PendingPartRestore pr;
                    pr.slot_index = res.slot_index;
                    pr.vehicle = res.entity;
                    pr.saved_parts = batch_it->second.parts;
                    pr.wait_frames = 4;
                    pending_part_restores_.push_back(std::move(pr));
                }
                batch_car_by_slot_.erase(batch_it);
                ++batch_.resolved;
                finalize_batch_if_done();
            }
        } else {
            if (in_saved_batch) {
                if (res.limit_reached) batch_.hit_entity_limit = true;
                batch_car_by_slot_.erase(batch_it);
                ++batch_.resolved;
                spawner_.cancel_slot(res.slot_index);
                u.pending_crew_spawns = 0;
                u.custom_name.clear();
                transition(u, UnitState::Unspawned, now_s);
                finalize_batch_if_done();
                return;
            }
            ++u.consecutive_faults;
        }
    } else {
        if (u.pending_crew_spawns > 0) --u.pending_crew_spawns;
        if (res.succeeded && res.crew_index >= 0 && res.crew_index < kMaxCrewPerSlot) {
            const EntityRef ped = res.entity;
            u.crew[res.crew_index] = ped;
            adapter_.setup_ally_relationships(ped, config_.friendly_fire);
            adapter_.set_ped_combat_stats(ped, config_.accuracy, config_.engagement_range_m);
            adapter_.set_ped_health_mult(ped, config_.ped_health_mult);
            const ModelKey wk = config_.slots[res.slot_index].weapon_keys[res.crew_index];
            if (wk != 0) adapter_.give_and_select_weapon(ped, wk, config_.weapons_holstered);
        } else {
            ++u.consecutive_faults;
        }
    }

    auto handle_spawn_failure = [&]() {
        char msg[80];
        if (u.vehicle_adopted) {
            spawner_.cancel_slot(res.slot_index);
            cleanup_unit_entities(u);
            u.consecutive_faults = 0;
            u.stuck_attempts = 0;
            u.stuck_timer_s = 0.0;
            u.posted = false;
            u.is_holding_stay = false;
            transition(u, UnitState::Unspawned, now_s);
            if (active_unit_count(units) == 0) {
                deployed_ = false;
            }
            std::snprintf(msg, sizeof(msg), "Driver failed to spawn for Slot %d. Slot cleared.", res.slot_index + 1);
            diag_.log_rate_limited("adopt_fault", LogLevel::Error, now_s, msg);
            notify_user(msg);
        } else {
            transition(u, UnitState::Faulted, now_s);
            std::snprintf(msg, sizeof(msg), "Slot %d failed to spawn.", res.slot_index + 1);
            diag_.log_rate_limited("slot_fault", LogLevel::Error, now_s, "Convoy slot faulted during spawn; isolated.");
            notify_user(msg);
        }
    };

    if (u.consecutive_faults >= kFaultThreshold) {
        handle_spawn_failure();
        return;
    }

    if (u.state == UnitState::Spawning && !u.pending_vehicle_spawn && u.pending_crew_spawns == 0) {
        if (u.crew[0].valid() && u.vehicle.valid()) {
            apply_unit_hygiene(u, true);
            transition(u, UnitState::Boarding, now_s);
            if (u.vehicle_adopted) {
                char msg[96];
                const std::string lbl = truncate_toast_label(u.vehicle_label.empty() ? "Unknown Veh" : u.vehicle_label, 24);
                std::snprintf(msg, sizeof(msg), "Driver assigned to Slot %d (%s).", res.slot_index + 1, lbl.c_str());
                notify_user(msg);
            }
        } else {
            handle_spawn_failure();
        }
    }
}

void FleetManager::apply_unit_hygiene(ConvoyUnit& u, bool enable) {
    if (u.vehicle.valid()) {
        if (enable) {
            if (config_.veh_indestructible != u.veh_indestructible_applied) {
                adapter_.set_vehicle_indestructible(u.vehicle, config_.veh_indestructible);
                u.veh_indestructible_applied = config_.veh_indestructible;
            }
            if (config_.veh_top_speed_mod != 1.0f || u.veh_speed_mod_applied) {
                adapter_.set_vehicle_top_speed_modifier(u.vehicle, config_.veh_top_speed_mod);
                u.veh_speed_mod_applied = (config_.veh_top_speed_mod != 1.0f);
            }
            adapter_.set_vehicle_tyres_can_burst(u.vehicle, !config_.veh_bulletproof_tires);
            adapter_.set_vehicle_limit_speed_inactive(u.vehicle, config_.limit_when_inactive);
        } else {
            if (u.veh_indestructible_applied) {
                adapter_.set_vehicle_indestructible(u.vehicle, false);
                u.veh_indestructible_applied = false;
            }
            if (u.veh_speed_mod_applied) {
                adapter_.set_vehicle_top_speed_modifier(u.vehicle, 1.0f);
                u.veh_speed_mod_applied = false;
            }
            if (u.veh_racing_applied) {
                adapter_.set_vehicle_is_racing(u.vehicle, false);
                u.veh_racing_applied = false;
            }
            adapter_.set_vehicle_tyres_can_burst(u.vehicle, true);
            adapter_.set_vehicle_limit_speed_inactive(u.vehicle, true);
        }
    }
    for (const auto& p : u.crew) {
        if (!p.valid()) continue;
        adapter_.set_ped_godmode(p, enable && config_.ped_godmode);
        adapter_.set_ped_no_knockoff(p, enable && config_.ped_no_knockoff);
    }
}

void FleetManager::sync_live_config(std::vector<ConvoyUnit>& units) {
    trace_.set_enabled(config_.trace_driving_calls);
    for (auto& u : units) {
        if (u.state == UnitState::Unspawned || u.state == UnitState::Dismissed || u.state == UnitState::Faulted) {
            continue;
        }
        u.driver_profile_dirty = true;
        apply_unit_hygiene(u, true);
        for (const auto& p : u.crew) {
            if (p.valid() && adapter_.entity_exists(p) && !adapter_.entity_is_dead(p)) {
                adapter_.set_ped_combat_stats(p, config_.accuracy, config_.engagement_range_m);
            }
        }
        if (config_.hud_map_blips_enabled && u.blip_id <= 0 && u.vehicle.valid()) {
            u.blip_id = adapter_.add_entity_blip(u.vehicle, 0);
        } else if (!config_.hud_map_blips_enabled && u.blip_id > 0) {
            adapter_.remove_blip(u.blip_id);
            u.blip_id = 0;
        }
    }
}

void FleetManager::finalize_batch_if_done() {
    if (!batch_.active || batch_.resolved < batch_.requested) return;
    char msg[128] = {};
    if (batch_.spawned < batch_.requested) {
        const char* reason = batch_.hit_entity_limit ? "entity limit reached"
                           : (batch_.hit_slot_cap ? "slot cap reached" : "spawn failed");
        std::snprintf(msg, sizeof(msg), "Spawned %d/%d cars (%s).",
                      batch_.spawned, batch_.requested, reason);
    } else {
        std::snprintf(msg, sizeof(msg), "Spawned %d/%d cars.", batch_.spawned, batch_.requested);
    }
    diag_.log(LogLevel::Info, last_now_s_, msg);
    notify_user(msg);
    batch_ = SavedSpawnBatch{};
}

bool FleetManager::capture_active_fleet(
    const std::vector<ConvoyUnit>& units,
    std::vector<SavedCarRecord>& out_cars) const {

    out_cars.clear();
    for (const auto& u : units) {
        if (u.state == UnitState::Unspawned || u.state == UnitState::Dismissed || u.state == UnitState::Faulted) {
            continue;
        }
        if (!u.vehicle.valid() || !adapter_.entity_exists(u.vehicle)) continue;

        SavedCarRecord rec;
        rec.model_key = (u.vehicle_model != 0) ? u.vehicle_model : adapter_.get_entity_model(u.vehicle);
        if (rec.model_key == 0) continue;
        rec.vehicle_label = u.vehicle_label.empty()
            ? adapter_.get_vehicle_display_name(u.vehicle, rec.model_key)
            : u.vehicle_label;
        rec.custom_name = u.custom_name;
        bool truncated = false;
        adapter_.get_vehicle_parts(u.vehicle, rec.parts, truncated);
        out_cars.push_back(std::move(rec));
    }
    return !out_cars.empty();
}

void FleetManager::spawn_saved_fleet(
    std::vector<ConvoyUnit>& units,
    const SavedFleetSlot& slot,
    bool replace_existing,
    double now_s,
    const TransitionFn& transition,
    const std::function<int(int)>& expand_slots_fn) {

    const double t = (now_s > last_now_s_) ? now_s : last_now_s_;
    last_now_s_ = t;
    if (slot.empty()) {
        notify_user("Saved fleet slot is empty.");
        return;
    }

    const PlayerSnapshot player = adapter_.query_player();
    if (!player.valid) {
        diag_.log_rate_limited("saved_spawn_no_player", LogLevel::Warning, t, "Cannot spawn saved fleet: no player ped yet.");
        notify_user("Wait until your character is loaded.");
        return;
    }

    if (replace_existing) {
        spawner_.bump_generation_and_cancel_all();
        batch_ = SavedSpawnBatch{};
        batch_car_by_slot_.clear();
        pending_part_restores_.clear();
        for (int i = 0; i < static_cast<int>(units.size()); ++i) {
            ConvoyUnit& u = units[static_cast<size_t>(i)];
            if (!u.vehicle.valid() && !u.crew[0].valid() && u.pending_crew_spawns == 0) continue;
            if (u.vehicle_adopted) {
                remove_driver(units, i, t, transition);
            } else {
                transition(u, UnitState::Dismissed, t);
                cleanup_unit_entities(u);
                transition(u, UnitState::Unspawned, t);
            }
        }
        driving_.clear_pack_order();
    }

    auto count_free = [&]() -> int {
        int free_n = 0;
        for (const auto& u : units) {
            if (!u.vehicle.valid() &&
                (u.state == UnitState::Unspawned || u.state == UnitState::Dismissed || u.state == UnitState::Faulted)) {
                ++free_n;
            }
        }
        return free_n;
    };

    const int needed = static_cast<int>(slot.cars.size());
    const int free_before = count_free();
    if (free_before < needed && expand_slots_fn) {
        expand_slots_fn(needed - free_before);
    }

    const int cap = static_cast<int>(units.size());
    if (static_cast<int>(config_.slots.size()) < cap) {
        config_.slots.resize(static_cast<size_t>(cap));
    }

    std::vector<Vec3> occupied_positions;
    occupied_positions.reserve(units.size() + slot.cars.size());
    for (const auto& u : units) {
        if (u.vehicle.valid() && adapter_.entity_exists(u.vehicle)) {
            occupied_positions.push_back(adapter_.get_entity_coords(u.vehicle));
        }
    }

    deployed_ = true;
    batch_ = SavedSpawnBatch{};
    batch_.active = true;
    batch_.requested = needed;
    batch_car_by_slot_.clear();

    const float spacing = std::max(6.0f, config_.spawn_distance_m);
    const int base_index = static_cast<int>(occupied_positions.size());
    int queued_idx = 0;

    for (const SavedCarRecord& car : slot.cars) {
        int slot_idx = -1;
        for (int i = 0; i < cap; ++i) {
            const ConvoyUnit& u = units[static_cast<size_t>(i)];
            if (!u.vehicle.valid() &&
                (u.state == UnitState::Unspawned || u.state == UnitState::Dismissed || u.state == UnitState::Faulted)) {
                slot_idx = i;
                break;
            }
        }
        if (slot_idx < 0) {
            batch_.hit_slot_cap = true;
            ++batch_.resolved;
            continue;
        }

        Vec3 spawn_pos = local_to_world_rad(
            player.position, player.heading_rad,
            Vec3{0.0f, -spacing * static_cast<float>(base_index + queued_idx + 1), 0.0f});
        float spawn_heading = player.heading_rad;
        for (int tries = 0; tries < 8; ++tries) {
            bool overlaps = false;
            for (const Vec3& op : occupied_positions) {
                if (distance_2d(spawn_pos, op) < 6.0f) {
                    overlaps = true;
                    break;
                }
            }
            if (!overlaps) break;
            spawn_pos = local_to_world_rad(
                player.position, player.heading_rad,
                Vec3{0.0f, -spacing * static_cast<float>(base_index + queued_idx + tries + 2), 0.0f});
        }
        adapter_.find_safe_ground_near(spawn_pos, 40.0f, spawn_pos, spawn_heading);
        occupied_positions.push_back(spawn_pos);

        ConvoyUnit& u = units[static_cast<size_t>(slot_idx)];
        SlotConfig& sc = config_.slots[static_cast<size_t>(slot_idx)];
        sc.enabled = true;
        if (config_.escort_vehicle_count < slot_idx + 1) {
            config_.escort_vehicle_count = slot_idx + 1;
        }

        u.consecutive_faults = 0;
        u.stuck_attempts = 0;
        u.stuck_timer_s = 0.0;
        u.last_auto_repair_s = -10.0;
        u.last_progress_pos = spawn_pos;
        u.is_holding_stay = false;
        u.posted = false;
        u.catchup_vehicle_requested = false;
        u.vehicle_adopted = false;
        u.vehicle_label = car.vehicle_label;
        u.custom_name = car.custom_name;
        u.pending_vehicle_spawn = true;
        u.pending_crew_spawns = 1;

        spawner_.enqueue(slot_idx, -1, SpawnKind::Vehicle, car.model_key, spawn_pos, spawn_heading, t);
        const ModelKey pkey = resolve_slot_ped_key(slot_idx, 0);
        const Vec3 ped_pos{spawn_pos.x + 1.5f, spawn_pos.y, spawn_pos.z};
        spawner_.enqueue(slot_idx, 0, SpawnKind::Ped, pkey, ped_pos, spawn_heading, t);

        batch_car_by_slot_[slot_idx] = car;
        transition(u, UnitState::Spawning, t);
        ++queued_idx;
    }

    finalize_batch_if_done();
}

void FleetManager::tick_part_restores() {
    for (size_t i = 0; i < pending_part_restores_.size(); ) {
        PendingPartRestore& pr = pending_part_restores_[i];
        if (!pr.vehicle.valid() || !adapter_.entity_exists(pr.vehicle)) {
            pending_part_restores_.erase(pending_part_restores_.begin() + static_cast<ptrdiff_t>(i));
            continue;
        }
        if (pr.wait_frames > 0) {
            --pr.wait_frames;
            ++i;
            continue;
        }

        std::vector<uint32_t> current;
        bool truncated = false;
        if (!adapter_.get_vehicle_parts(pr.vehicle, current, truncated)) {
            pending_part_restores_.erase(pending_part_restores_.begin() + static_cast<ptrdiff_t>(i));
            continue;
        }
        pr.truncated = pr.truncated || truncated;

        if (!pr.applied) {
            // Remove extras first, then add missing parts; do not touch matching parts.
            for (uint32_t cur_id : current) {
                if (std::find(pr.saved_parts.begin(), pr.saved_parts.end(), cur_id) == pr.saved_parts.end()) {
                    if (adapter_.remove_vehicle_part(pr.vehicle, cur_id)) {
                        ++pr.removed;
                    }
                }
            }
            for (uint32_t saved_id : pr.saved_parts) {
                if (std::find(current.begin(), current.end(), saved_id) == current.end()) {
                    if (adapter_.add_vehicle_part(pr.vehicle, saved_id)) {
                        ++pr.added;
                    }
                }
            }
            pr.applied = true;
            pr.wait_frames = 1;
            ++i;
            continue;
        }

        int matched = 0;
        for (uint32_t saved_id : pr.saved_parts) {
            if (std::find(current.begin(), current.end(), saved_id) != current.end()) {
                ++matched;
            }
        }
        char msg[128] = {};
        std::snprintf(msg, sizeof(msg),
            "Part restore slot %d: saved=%zu removed=%d added=%d matched=%d truncated=%d",
            pr.slot_index + 1, pr.saved_parts.size(), pr.removed, pr.added, matched, pr.truncated ? 1 : 0);
        diag_.log(LogLevel::Info, last_now_s_, msg);
        pending_part_restores_.erase(pending_part_restores_.begin() + static_cast<ptrdiff_t>(i));
    }
}

FleetManager::RegroupResult FleetManager::regroup_surviving_units_near(
    std::vector<ConvoyUnit>& units,
    const Vec3& anchor_hint,
    float fallback_heading_rad,
    float spacing_m) {

    constexpr float kMinPlayerStandoffM = 8.0f;
    constexpr float kStandoffNudgeM     = 4.0f;
    constexpr int   kMaxStandoffNudges  = 6;
    constexpr float kClusterRadiusM     = 25.0f;
    constexpr float kMinSpotSpacingM    = 2.0f;
    constexpr float kFallbackClearanceM = 6.0f;
    constexpr int   kMaxSkippedDeletes  = 3;

    RegroupResult res{};

    // Exclude active fleet vehicles when scanning ambient parked spots.
    std::vector<EntityRef> exclude;
    exclude.reserve(units.size());
    for (const auto& u : units) {
        if (u.state == UnitState::Unspawned || u.state == UnitState::Dismissed || u.state == UnitState::Faulted) {
            continue;
        }
        if (u.vehicle.valid()) exclude.push_back(u.vehicle);
    }

    auto candidates = adapter_.find_parked_ambient_vehicles(anchor_hint, kMinPlayerStandoffM, 60.0f, exclude);
    res.found_count = static_cast<int>(candidates.size());

    // Cluster selected spots within 25 m of the candidate closest to the player.
    std::vector<ParkedSpotCandidate> clustered_spots;
    if (!candidates.empty()) {
        size_t seed_idx = 0;
        float best_seed_d = distance_2d(candidates[0].position, anchor_hint);
        for (size_t i = 1; i < candidates.size(); ++i) {
            const float d = distance_2d(candidates[i].position, anchor_hint);
            if (d < best_seed_d) {
                best_seed_d = d;
                seed_idx = i;
            }
        }
        const Vec3 seed_pos = candidates[seed_idx].position;
        std::vector<ParkedSpotCandidate> nearby;
        nearby.reserve(candidates.size());
        for (const auto& c : candidates) {
            if (distance_2d(c.position, seed_pos) <= kClusterRadiusM &&
                std::fabs(c.position.z - seed_pos.z) <= kMaxSameLevelDeltaZM) {
                nearby.push_back(c);
            }
        }
        std::sort(nearby.begin(), nearby.end(), [&](const ParkedSpotCandidate& a, const ParkedSpotCandidate& b) {
            return distance_2d(a.position, seed_pos) < distance_2d(b.position, seed_pos);
        });
        for (const auto& c : nearby) {
            bool too_close = false;
            for (const auto& s : clustered_spots) {
                if (distance_2d(c.position, s.position) < kMinSpotSpacingM) {
                    too_close = true;
                    break;
                }
            }
            if (!too_close) clustered_spots.push_back(c);
        }
    }

    Vec3 anchor_pos = anchor_hint;
    float anchor_heading_rad = fallback_heading_rad;
    adapter_.find_safe_ground_near(anchor_hint, 60.0f, anchor_pos, anchor_heading_rad);

    size_t spot_cursor = 0;
    std::vector<Vec3> placed_positions;
    float cursor_back_m = 0.0f;

    auto too_close_to_placed = [&](const Vec3& pos) -> bool {
        for (const auto& p : placed_positions) {
            if (distance_2d(pos, p) < kFallbackClearanceM) return true;
        }
        return false;
    };

    for (auto& u : units) {
        if (u.state == UnitState::Unspawned || u.state == UnitState::Dismissed || u.state == UnitState::Faulted) {
            continue;
        }
        ++res.total_active_count;
        if (!u.vehicle.valid() || !adapter_.entity_exists(u.vehicle) ||
            adapter_.entity_is_dead(u.vehicle) || !adapter_.is_vehicle_driveable(u.vehicle)) {
            continue;
        }

        // First try replacing an ambient parked car in the clustered lot.
        bool placed = false;
        while (spot_cursor < clustered_spots.size() && res.skipped_delete_count < kMaxSkippedDeletes) {
            const ParkedSpotCandidate spot = clustered_spots[spot_cursor++];
            if (!adapter_.delete_ambient_vehicle(spot.vehicle)) {
                ++res.skipped_delete_count;
                continue;
            }
            adapter_.set_entity_coords_heading(u.vehicle, spot.position, spot.heading_rad);
            adapter_.set_entity_velocity_zero(u.vehicle);
            adapter_.set_vehicle_on_ground(u.vehicle);
            placed_positions.push_back(spot.position);
            ++res.replaced_count;
            ++res.moved_count;
            placed = true;
            break;
        }
        if (placed) continue;

        // Fall back to road-heading lineup, clearing player standoff and already-placed cars.
        Vec3 candidate = local_to_world_rad(anchor_pos, anchor_heading_rad, Vec3{0.0f, -cursor_back_m, 0.0f});
        int nudges = 0;
        while (nudges < kMaxStandoffNudges &&
               (distance_2d(candidate, anchor_hint) < kMinPlayerStandoffM || too_close_to_placed(candidate))) {
            cursor_back_m += kStandoffNudgeM;
            candidate = local_to_world_rad(anchor_pos, anchor_heading_rad, Vec3{0.0f, -cursor_back_m, 0.0f});
            ++nudges;
        }
        float gz = candidate.z;
        if (adapter_.get_ground_z_at(candidate, gz)) {
            candidate.z = gz + 0.5f;
        }

        // Teleport in-place to preserve driver, crew, fitted parts, hygiene, and custom_name.
        adapter_.set_entity_coords_heading(u.vehicle, candidate, anchor_heading_rad);
        adapter_.set_entity_velocity_zero(u.vehicle);
        adapter_.set_vehicle_on_ground(u.vehicle);
        placed_positions.push_back(candidate);
        cursor_back_m += spacing_m;
        ++res.fallback_count;
        ++res.moved_count;
    }

    char log_msg[128] = {};
    std::snprintf(log_msg, sizeof(log_msg),
        "Regroup: active=%d found=%d replaced=%d fallback=%d skipped_delete=%d",
        res.total_active_count, res.found_count, res.replaced_count, res.fallback_count, res.skipped_delete_count);
    diag_.log(LogLevel::Info, last_now_s_, log_msg);
    return res;
}

int FleetManager::active_unit_count(const std::vector<ConvoyUnit>& units) const noexcept {
    int n = 0;
    for (const auto& u : units) {
        if (u.state != UnitState::Unspawned && u.state != UnitState::Dismissed && u.state != UnitState::Faulted) ++n;
    }
    return n;
}

int FleetManager::active_guard_count(const std::vector<ConvoyUnit>& units) const noexcept {
    int n = 0;
    for (const auto& u : units) {
        n += u.crew_alive_count;
    }
    return n;
}

} // namespace convoy
