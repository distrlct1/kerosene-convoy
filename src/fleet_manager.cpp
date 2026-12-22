#include "fleet_manager.h"
#include "convoy_math.h"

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
    std::array<ConvoyUnit, kMaxEscortSlots>& units,
    double now_s,
    const TransitionFn& transition) {

    const double t = (now_s > last_now_s_) ? now_s : last_now_s_;
    last_now_s_ = t;
    const PlayerSnapshot player = adapter_.query_player();
    if (!player.valid) {
        diag_.log_rate_limited("deploy_no_player", LogLevel::Warning, t, "Cannot deploy convoy: no player ped yet.");
        return;
    }

    deployed_ = true;
    int guards_remaining = clamp_val(config_.total_guard_cap, 1, kMaxGuardCap);
    const int target_slots = clamp_val(config_.escort_vehicle_count, 0, kMaxEscortSlots);

    for (int i = 0; i < kMaxEscortSlots; ++i) {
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
        u.last_progress_pos = spawn_pos;
        u.is_holding_stay = false;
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
    if (u.vehicle.valid()) {
        if (!u.vehicle_adopted) {
            adapter_.delete_entity(u.vehicle);
        }
        u.vehicle = EntityRef{};
    }
    u.vehicle_model = 0;
    u.vehicle_label.clear();
    u.driver_label.clear();
    u.vehicle_adopted = false;
    u.veh_indestructible_applied = false;
    u.veh_speed_mod_applied = false;
    u.veh_racing_applied = false;
    u.crew_alive_count = 0;
    u.pending_vehicle_spawn = false;
    u.pending_crew_spawns = 0;
    driving_.reset_drive_tracking(u, last_now_s_);
}

void FleetManager::dismiss_all(
    std::array<ConvoyUnit, kMaxEscortSlots>& units,
    double now_s,
    const TransitionFn& transition) {

    deployed_ = false;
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
    std::array<ConvoyUnit, kMaxEscortSlots>& units,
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

AdoptResult FleetManager::adopt_closest_vehicle(
    std::array<ConvoyUnit, kMaxEscortSlots>& units,
    double now_s,
    const TransitionFn& transition,
    int* out_slot_index) {

    if (out_slot_index) *out_slot_index = -1;
    const double t = (now_s > last_now_s_) ? now_s : last_now_s_;
    last_now_s_ = t;

    // Exclude every vehicle already assigned to any slot, including Faulted slots.
    std::vector<EntityRef> exclude;
    exclude.reserve(kMaxEscortSlots);
    for (const auto& u : units) {
        if (u.vehicle.valid()) {
            exclude.push_back(u.vehicle);
        }
    }

    EntityRef target_veh{};
    if (!adapter_.find_closest_vehicle(50.0f, exclude, target_veh) || !target_veh.valid()) {
        return AdoptResult::NoVehicleInView;
    }
    if (adapter_.entity_is_dead(target_veh) || !adapter_.is_vehicle_driveable(target_veh)) {
        return AdoptResult::NotDriveable;
    }
    if (adapter_.is_vehicle_locked(target_veh)) {
        diag_.log_rate_limited("adopt_locked", LogLevel::Info, now_s, "Car is locked. Driver not assigned.");
        return AdoptResult::VehicleLocked;
    }

    for (const auto& u : units) {
        if (u.vehicle == target_veh) {
            return AdoptResult::AlreadyInConvoy;
        }
    }

    // Never overwrite a slot that still holds a vehicle handle.
    int slot_idx = -1;
    for (int i = 0; i < kMaxEscortSlots; ++i) {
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
    u.vehicle_model = adapter_.get_entity_model(target_veh);
    u.vehicle_label = adapter_.get_vehicle_display_name(target_veh, u.vehicle_model);
    u.driver_label = sc.ped_archetypes[0];
    u.vehicle_adopted = true;
    u.consecutive_faults = 0;
    u.stuck_attempts = 0;
    u.stuck_timer_s = 0.0;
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

    const int guards_left = clamp_val(config_.total_guard_cap, 1, kMaxGuardCap) - active_guard_count(units);
    const int desired_crew = clamp_val(sc.crew_count, 1, kMaxCrewPerSlot);
    const int crew_to_spawn = (guards_left > 0) ? clamp_val(desired_crew, 1, guards_left) : 1;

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
    const std::array<ConvoyUnit, kMaxEscortSlots>& units,
    int slot_index) const {

    if (slot_index < 0 || slot_index >= kMaxEscortSlots) return DriverStatus::None;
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
    std::array<ConvoyUnit, kMaxEscortSlots>& units,
    int slot_index,
    double now_s,
    const TransitionFn& transition) {

    if (slot_index < 0 || slot_index >= kMaxEscortSlots) return false;
    ConvoyUnit& u = units[slot_index];
    if (!u.vehicle.valid() && !u.crew[0].valid() && u.pending_crew_spawns == 0) {
        return false; // Idempotent no-op for already-empty slot.
    }

    spawner_.cancel_slot(slot_index);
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
    if (u.blip_id > 0) {
        adapter_.remove_blip(u.blip_id);
        u.blip_id = 0;
    }

    u.vehicle = EntityRef{};
    u.vehicle_model = 0;
    u.vehicle_label.clear();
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
    std::array<ConvoyUnit, kMaxEscortSlots>& units,
    const SpawnResult& res,
    double now_s,
    const TransitionFn& transition) {

    if (res.slot_index < 0 || res.slot_index >= kMaxEscortSlots) return;
    ConvoyUnit& u = units[res.slot_index];

    if (res.canceled) {
        u.pending_vehicle_spawn = false;
        u.pending_crew_spawns = 0;
        return;
    }

    if (res.kind == SpawnKind::Vehicle) {
        u.pending_vehicle_spawn = false;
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
        } else {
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
            if (config_.veh_indestructible || u.veh_indestructible_applied) {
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

void FleetManager::sync_live_config(std::array<ConvoyUnit, kMaxEscortSlots>& units) {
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

int FleetManager::active_unit_count(const std::array<ConvoyUnit, kMaxEscortSlots>& units) const noexcept {
    int n = 0;
    for (const auto& u : units) {
        if (u.state != UnitState::Unspawned && u.state != UnitState::Dismissed && u.state != UnitState::Faulted) ++n;
    }
    return n;
}

int FleetManager::active_guard_count(const std::array<ConvoyUnit, kMaxEscortSlots>& units) const noexcept {
    int n = 0;
    for (const auto& u : units) {
        n += u.crew_alive_count;
    }
    return n;
}

} // namespace convoy
