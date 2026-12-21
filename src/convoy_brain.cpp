#include "convoy_brain.h"
#include "convoy_math.h"

#include <cstdio>

namespace convoy {
namespace {

constexpr double kTaskRefreshIntervalS = 0.20; // ~5 Hz round-robin per unit
constexpr double kLoadStabilizeDelayS  = 2.0;  // Avoid save-load crash regression
constexpr float  kStuckDispThresholdM  = 1.5f;
constexpr int    kFaultThreshold       = 5;

} // namespace

ConvoyBrain::ConvoyBrain(INativeAdapter& adapter, Diagnostics& diag, ConvoyConfig& config)
    : adapter_(adapter)
    , diag_(diag)
    , config_(config)
    , spawner_(2, 12.0) {
    for (int i = 0; i < kMaxEscortSlots; ++i) {
        units_[i].slot_index = i;
    }
}

void ConvoyBrain::transition(ConvoyUnit& u, UnitState next, double now_s) {
    if (u.state == next) return;
    u.prev_state = u.state;
    u.state = next;
    u.last_task_refresh_s = now_s - 10.0; // Force immediate task issue on entry
}

ModelKey ConvoyBrain::resolve_slot_vehicle_key(int slot_index, const PlayerSnapshot& player) const {
    const SlotConfig& s = config_.slots[slot_index];
    if (s.vehicle_mode == VehicleMode::MatchPlayer && player.vehicle_model != 0) {
        return player.vehicle_model;
    }
    if (s.vehicle_key != 0) {
        return s.vehicle_key;
    }
    return adapter_.resolve_model_key("buffalo");
}

ModelKey ConvoyBrain::resolve_slot_ped_key(int slot_index, int crew_idx) const {
    const SlotConfig& s = config_.slots[slot_index];
    if (crew_idx >= 0 && crew_idx < kMaxCrewPerSlot && s.ped_keys[crew_idx] != 0) {
        return s.ped_keys[crew_idx];
    }
    return adapter_.resolve_model_key("a_m_m_aa_corporate_formal_mixed_high_00");
}

uint32_t ConvoyBrain::resolve_driving_style() const noexcept {
    // Raw override lets Phase 1 live testers A/B test GTA VI bitmasks without recompiling.
    if (config_.drive_style_raw_int != 0) {
        return static_cast<uint32_t>(config_.drive_style_raw_int);
    }
    // [PENDING PHASE 1 LIVE TRACE] Placeholders aligned with Kerosene MIT autodrive.cpp (re-verify on 1.0.2.1).
    switch (config_.drive_style_preset) {
        case DriveStylePreset::LawfulTraffic:  return 786603u;
        case DriveStylePreset::EscortTactical: return 786468u;
        case DriveStylePreset::RushedChase:    return 1074528293u;
        case DriveStylePreset::OffRoadDirect:  return 786468u | 256u | 512u | 2097152u | 4194304u;
        case DriveStylePreset::StealthFollow:  return 786603u;
        case DriveStylePreset::CustomFlags:    return static_cast<uint32_t>(config_.drive_style_raw_int);
    }
    return 786468u;
}

int ConvoyBrain::resolve_escort_mode(int slot_index) const noexcept {
    const SlotConfig& s = config_.slots[slot_index];
    if (s.formation_slot_role >= 0) return s.formation_slot_role;

    const auto& c = adapter_.constants();
    switch (config_.formation_preset) {
        case FormationPreset::ColumnLead:     return c.escort_mode_ahead;
        case FormationPreset::FlankLeft:      return c.escort_mode_left;
        case FormationPreset::FlankRight:     return c.escort_mode_right;
        case FormationPreset::ParallelEscort: return (slot_index % 2 == 0) ? c.escort_mode_left : c.escort_mode_right;
        case FormationPreset::DiamondBox:
            if (slot_index == 0) return c.escort_mode_ahead;
            if (slot_index == 1) return c.escort_mode_behind;
            if (slot_index == 2) return c.escort_mode_left;
            if (slot_index == 3) return c.escort_mode_right;
            return c.escort_mode_behind;
        default:
            return c.escort_mode_behind;
    }
}

void ConvoyBrain::deploy_all(double now_s) {
    const PlayerSnapshot player = adapter_.query_player();
    if (!player.valid) {
        diag_.log_rate_limited("deploy_no_player", LogLevel::Warning, now_s, "Cannot deploy convoy: no player ped yet.");
        return;
    }

    deployed_ = true;
    int guards_remaining = clamp_val(config_.total_guard_cap, 1, kMaxGuardCap);
    const int target_slots = clamp_val(config_.escort_vehicle_count, 0, kMaxEscortSlots);

    for (int i = 0; i < kMaxEscortSlots; ++i) {
        ConvoyUnit& u = units_[i];
        SlotConfig& sc = config_.slots[i];
        if (i >= target_slots || !sc.enabled || guards_remaining <= 0) {
            continue;
        }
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
        spawner_.enqueue(i, -1, SpawnKind::Vehicle, vkey, spawn_pos, spawn_heading, now_s);
        for (int k = 0; k < u.pending_crew_spawns; ++k) {
            const ModelKey pkey = resolve_slot_ped_key(i, k);
            const Vec3 ped_pos{spawn_pos.x + 1.5f * float(k + 1), spawn_pos.y, spawn_pos.z};
            spawner_.enqueue(i, k, SpawnKind::Ped, pkey, ped_pos, spawn_heading, now_s);
        }

        transition(u, UnitState::Spawning, now_s);
    }

    diag_.log(LogLevel::Info, now_s, "Convoy deployment queued.");
}

void ConvoyBrain::cleanup_unit_entities(ConvoyUnit& u) {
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
        adapter_.delete_entity(u.vehicle);
        u.vehicle = EntityRef{};
    }
    u.crew_alive_count = 0;
    u.pending_vehicle_spawn = false;
    u.pending_crew_spawns = 0;
}

void ConvoyBrain::dismiss_all(double now_s) {
    deployed_ = false;
    marked_target_ = EntityRef{};
    spawner_.bump_generation_and_cancel_all();

    for (auto& u : units_) {
        if (u.state != UnitState::Unspawned) {
            transition(u, UnitState::Dismissed, now_s);
        }
        cleanup_unit_entities(u);
        transition(u, UnitState::Unspawned, now_s);
    }
    adapter_.revert_all_hygiene();
    diag_.log(LogLevel::Info, now_s, "Convoy dismissed and entity hygiene reverted.");
}

void ConvoyBrain::reset_all(double now_s) {
    dismiss_all(now_s);
    for (auto& u : units_) {
        u.consecutive_faults = 0;
        u.stuck_attempts = 0;
        u.stuck_timer_s = 0.0;
        u.posted = false;
        u.is_holding_stay = false;
        u.next_respawn_at_s = 0.0;
    }
}

void ConvoyBrain::emergency_regroup(double now_s) {
    const PlayerSnapshot player = adapter_.query_player();
    if (!player.valid) return;
    for (auto& u : units_) {
        if (u.state == UnitState::Unspawned || u.state == UnitState::Spawning || u.state == UnitState::Faulted) continue;
        u.posted = false;
        u.is_holding_stay = false;
        transition(u, UnitState::CatchupWarp, now_s);
    }
    diag_.log(LogLevel::Info, now_s, "Emergency regroup ordered.");
}

void ConvoyBrain::cycle_formation() {
    const int next = (static_cast<int>(config_.formation_preset) + 1) % static_cast<int>(FormationPreset::Count);
    config_.formation_preset = static_cast<FormationPreset>(next);
}

void ConvoyBrain::cycle_roe() {
    const int next = (static_cast<int>(config_.roe_posture) + 1) % static_cast<int>(RoePosture::Count);
    config_.roe_posture = static_cast<RoePosture>(next);
}

void ConvoyBrain::order_stay_follow_toggle() {
    for (auto& u : units_) {
        if (u.state == UnitState::Unspawned || u.state == UnitState::Faulted) continue;
        u.is_holding_stay = !u.is_holding_stay;
        if (u.is_holding_stay && u.crew[0].valid()) {
            adapter_.clear_ped_tasks(u.crew[0]);
            adapter_.task_guard_position(u.crew[0], 3.0f, adapter_.get_entity_heading_rad(u.crew[0]));
        }
    }
}

void ConvoyBrain::order_holster_toggle() {
    config_.weapons_holstered = !config_.weapons_holstered;
    for (auto& u : units_) {
        for (const auto& p : u.crew) {
            if (p.valid()) adapter_.set_ped_holstered(p, config_.weapons_holstered);
        }
    }
}

void ConvoyBrain::order_post_at_player() {
    const PlayerSnapshot player = adapter_.query_player();
    if (!player.valid) return;
    for (auto& u : units_) {
        if (u.crew[0].valid() && !u.posted) {
            u.posted = true;
            u.post_pos = player.position;
            u.post_heading_rad = player.heading_rad;
            u.post_radius_m = config_.post_radius_m;
            u.state = UnitState::HoldingPost;
            diag_.log(LogLevel::Info, 0.0, "Guard posted at player coords.");
            return;
        }
    }
}

void ConvoyBrain::order_takedown_aimed() {
    EntityRef target{};
    if (!adapter_.get_aimed_entity(target) || !target.valid()) return;
    // Never target player, Jason, or Lucia when protect_story_leads is enabled.
    if (config_.protect_story_leads && adapter_.is_story_lead(target)) return;
    if (!config_.target_protected_npcs && adapter_.is_protected_npc(target)) return;

    marked_target_ = target;
    for (auto& u : units_) {
        if (u.state == UnitState::Unspawned || u.state == UnitState::Faulted) continue;
        for (const auto& p : u.crew) {
            if (!p.valid() || adapter_.entity_is_dead(p)) continue;
            adapter_.task_combat_ped(p, target);
            if (!config_.all_guards_engage) break;
        }
    }
}

void ConvoyBrain::on_load_or_respawn(double now_s) {
    last_save_or_load_s_ = now_s;
    stabilized_after_s_ = now_s + kLoadStabilizeDelayS;
}

void ConvoyBrain::apply_unit_hygiene(ConvoyUnit& u, bool enable) {
    if (u.vehicle.valid()) {
        adapter_.set_vehicle_indestructible(u.vehicle, enable && config_.veh_indestructible);
        adapter_.set_vehicle_top_speed_modifier(u.vehicle, enable ? config_.veh_top_speed_mod : 1.0f);
        adapter_.set_vehicle_tyres_can_burst(u.vehicle, !(enable && config_.veh_bulletproof_tires));
        adapter_.set_vehicle_limit_speed_inactive(u.vehicle, enable ? config_.limit_when_inactive : true);
    }
    for (const auto& p : u.crew) {
        if (!p.valid()) continue;
        adapter_.set_ped_godmode(p, enable && config_.ped_godmode);
        adapter_.set_ped_no_knockoff(p, enable && config_.ped_no_knockoff);
    }
}

void ConvoyBrain::handle_spawn_result(const SpawnResult& res, double now_s) {
    if (res.slot_index < 0 || res.slot_index >= kMaxEscortSlots) return;
    ConvoyUnit& u = units_[res.slot_index];

    if (res.canceled) {
        u.pending_vehicle_spawn = false;
        u.pending_crew_spawns = 0;
        return;
    }

    if (res.kind == SpawnKind::Vehicle) {
        u.pending_vehicle_spawn = false;
        if (res.succeeded) {
            u.vehicle = res.entity;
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

    if (u.consecutive_faults >= kFaultThreshold) {
        transition(u, UnitState::Faulted, now_s);
        diag_.log_rate_limited("slot_fault", LogLevel::Error, now_s, "Convoy slot faulted during spawn; isolated.");
        return;
    }

    if (u.state == UnitState::Spawning && !u.pending_vehicle_spawn && u.pending_crew_spawns == 0) {
        if (u.crew[0].valid() && u.vehicle.valid()) {
            apply_unit_hygiene(u, true);
            transition(u, UnitState::Boarding, now_s);
        } else {
            transition(u, UnitState::Faulted, now_s);
        }
    }
}

void ConvoyBrain::refresh_vehicle_escort(ConvoyUnit& u, const PlayerSnapshot& player, double /*now_s*/) {
    const EntityRef driver = u.crew[0];
    if (!driver.valid() || !u.vehicle.valid()) return;

    const float speed = compute_speed_match_mps(
        player.speed_mps, u.distance_to_leader_m,
        config_.base_cruise_speed_mps, config_.max_catchup_speed_mps,
        config_.match_leader_speed);

    adapter_.set_driver_ability(driver, config_.driver_ability);
    adapter_.set_driver_aggressiveness(driver, config_.driver_aggressiveness);
    adapter_.set_vehicle_limit_speed_inactive(u.vehicle, config_.limit_when_inactive);
    adapter_.set_drive_cruise_speed(driver, speed);

    if (player.in_vehicle && player.vehicle.valid()) {
        adapter_.task_vehicle_escort(
            driver, u.vehicle, player.vehicle,
            resolve_escort_mode(u.slot_index),
            speed, resolve_driving_style(), config_.min_distance_m);
    } else {
        adapter_.task_vehicle_follow(
            driver, u.vehicle, player.ped,
            speed, resolve_driving_style(), static_cast<int>(config_.min_distance_m));
    }
}

void ConvoyBrain::refresh_follow_on_foot(ConvoyUnit& u, const PlayerSnapshot& player, double now_s) {
    if (config_.on_foot_mode == OnFootMode::FollowInVehicle && u.vehicle.valid() &&
        adapter_.get_vehicle_ped_is_in(u.crew[0]) == u.vehicle) {
        refresh_vehicle_escort(u, player, now_s);
        return;
    }

    for (int k = 0; k < kMaxCrewPerSlot; ++k) {
        const EntityRef p = u.crew[k];
        if (!p.valid() || adapter_.entity_is_dead(p)) continue;

        const float dist = distance_3d(adapter_.get_entity_coords(p), player.position);
        // ViceMenu/spec >8 m sprint catch-up rule
        const float move_speed = (dist > config_.ped_sprint_dist_m) ? 3.0f : 1.5f;
        const Vec3 off{(k % 2 == 0 ? -2.0f : 2.0f), -2.5f * float((k / 2) + 1), 0.0f};
        adapter_.task_follow_ped_offset(p, player.ped, off, move_speed, 2.0f);
    }
}

void ConvoyBrain::refresh_combat(ConvoyUnit& u, const PlayerSnapshot& /*player*/, const EntityRef& threat, bool in_vehicle, double /*now_s*/) {
    if (!threat.valid()) return;
    if (config_.protect_story_leads && adapter_.is_story_lead(threat)) return;

    for (int k = 0; k < kMaxCrewPerSlot; ++k) {
        const EntityRef p = u.crew[k];
        if (!p.valid() || adapter_.entity_is_dead(p)) continue;
        if (k == 0 && config_.disembark_policy == DisembarkPolicy::NeverLeaveDriver && in_vehicle) {
            continue;
        }
        if (in_vehicle && config_.vehicle_driveby) {
            adapter_.task_driveby_target(p, threat);
        } else {
            adapter_.task_combat_ped(p, threat);
        }
        if (!config_.all_guards_engage) break;
    }
}

void ConvoyBrain::tick(double dt_s, double now_s) {
    if (now_s < stabilized_after_s_) return;

    // 1. Advance async spawn queue (frame-sliced, max 2/frame)
    spawner_.tick(adapter_, now_s, [this, now_s](const SpawnResult& res) {
        handle_spawn_result(res, now_s);
    });

    if (!deployed_) return;

    const PlayerSnapshot player = adapter_.query_player();
    if (!player.valid || !player.alive) return;

    // 2. Round-robin tick one active unit per frame to stay well inside 5 ms Kerosene callback budget
    for (int attempt = 0; attempt < kMaxEscortSlots; ++attempt) {
        const int idx = (rr_cursor_ + attempt) % kMaxEscortSlots;
        ConvoyUnit& u = units_[idx];
        if (u.state == UnitState::Unspawned || u.state == UnitState::Faulted) continue;
        tick_unit(u, player, dt_s, now_s);
        rr_cursor_ = (idx + 1) % kMaxEscortSlots;
        break;
    }
}

void ConvoyBrain::tick_unit(ConvoyUnit& u, const PlayerSnapshot& player, double dt_s, double now_s) {
    if (u.state == UnitState::Spawning || u.state == UnitState::Dismissed) return;

    // Alive crew count & vehicle validation
    int alive = 0;
    for (const auto& p : u.crew) {
        if (p.valid() && adapter_.entity_exists(p) && !adapter_.entity_is_dead(p)) ++alive;
    }
    u.crew_alive_count = alive;

    if (alive == 0) {
        if (config_.veh_auto_replace_wrecked) {
            if (u.next_respawn_at_s <= 0.0) {
                u.next_respawn_at_s = now_s + config_.veh_replace_delay_s;
            } else if (now_s >= u.next_respawn_at_s) {
                u.next_respawn_at_s = 0.0;
                cleanup_unit_entities(u);
                transition(u, UnitState::Unspawned, now_s);
                deploy_all(now_s);
            }
        } else {
            transition(u, UnitState::Unspawned, now_s);
        }
        return;
    }

    const EntityRef lead_entity = u.vehicle.valid() ? u.vehicle : u.crew[0];
    const Vec3 unit_pos = adapter_.get_entity_coords(lead_entity);
    u.distance_to_leader_m = distance_3d(unit_pos, player.position);
    u.health_ratio = adapter_.get_entity_health_ratio(u.crew[0]);

    // Real-damage-only auto repair (Kerosene #256 lesson)
    if (config_.veh_auto_repair && u.vehicle.valid() && adapter_.entity_exists(u.vehicle)) {
        adapter_.auto_repair_if_damaged(u.vehicle);
    }

    // Hold Stay order
    if (u.is_holding_stay) {
        return;
    }

    // Threat evaluation (respects ROE & story-lead protection)
    EntityRef active_threat{};
    if (config_.roe_posture != RoePosture::Passive) {
        if (marked_target_.valid() && adapter_.entity_exists(marked_target_) && !adapter_.entity_is_dead(marked_target_)) {
            active_threat = marked_target_;
        } else if (config_.roe_posture == RoePosture::Defensive || config_.roe_posture == RoePosture::Aggressive) {
            auto threats = adapter_.find_hostile_threats(unit_pos, config_.engagement_range_m);
            for (const auto& t : threats) {
                if (config_.protect_story_leads && adapter_.is_story_lead(t)) continue;
                active_threat = t;
                break;
            }
        }
    }

    // State transitions & actions
    switch (u.state) {
        case UnitState::Boarding: {
            bool all_seated = true;
            for (int k = 0; k < kMaxCrewPerSlot; ++k) {
                if (!u.crew[k].valid() || adapter_.entity_is_dead(u.crew[k])) continue;
                if (adapter_.get_vehicle_ped_is_in(u.crew[k]) != u.vehicle) {
                    all_seated = false;
                    const int seat = (k == 0) ? adapter_.constants().seat_driver : (k - 1);
                    if ((now_s - u.last_task_refresh_s) > 1.5) {
                        adapter_.task_enter_vehicle(u.crew[k], u.vehicle, seat, 2.0f);
                        u.last_task_refresh_s = now_s;
                    }
                }
            }
            if (all_seated) {
                if (config_.chauffeur_enabled && player.in_vehicle && !player.is_driver) {
                    transition(u, UnitState::Chauffeur, now_s);
                } else if (player.in_vehicle) {
                    transition(u, UnitState::Escorting, now_s);
                } else {
                    transition(u, UnitState::FollowingOnFoot, now_s);
                }
            }
            break;
        }

        case UnitState::Escorting: {
            if (active_threat.valid()) {
                transition(u, UnitState::CombatInVehicle, now_s);
                return;
            }
            if (!player.in_vehicle) {
                transition(u, UnitState::FollowingOnFoot, now_s);
                return;
            }
            if (config_.warp_enabled && u.distance_to_leader_m > config_.warp_distance_m) {
                transition(u, UnitState::CatchupWarp, now_s);
                return;
            }
            if (u.distance_to_leader_m > config_.acquire_car_dist_m) {
                transition(u, UnitState::CatchupDrive, now_s);
                return;
            }
            // Stuck check: < 1.5 m displacement while leader moves
            if (player.speed_mps > 3.0f) {
                if (distance_3d(unit_pos, u.last_progress_pos) < kStuckDispThresholdM) {
                    u.stuck_timer_s += dt_s;
                    if (u.stuck_timer_s >= config_.stuck_timeout_s) {
                        u.stuck_timer_s = 0.0;
                        transition(u, UnitState::StuckRecovery, now_s);
                        return;
                    }
                } else {
                    u.last_progress_pos = unit_pos;
                    u.stuck_timer_s = 0.0;
                    u.stuck_attempts = 0;
                }
            }
            if ((now_s - u.last_task_refresh_s) >= kTaskRefreshIntervalS) {
                refresh_vehicle_escort(u, player, now_s);
                u.last_task_refresh_s = now_s;
            }
            break;
        }

        case UnitState::FollowingOnFoot: {
            if (active_threat.valid()) {
                transition(u, UnitState::CombatOnFoot, now_s);
                return;
            }
            if (player.in_vehicle) {
                transition(u, UnitState::Escorting, now_s);
                return;
            }
            if (config_.acquire_car_enabled && u.distance_to_leader_m > config_.acquire_car_dist_m && !u.vehicle.valid()) {
                u.catchup_vehicle_requested = true;
                transition(u, UnitState::CatchupDrive, now_s);
                return;
            }
            if ((now_s - u.last_task_refresh_s) >= kTaskRefreshIntervalS) {
                refresh_follow_on_foot(u, player, now_s);
                u.last_task_refresh_s = now_s;
            }
            break;
        }

        case UnitState::Chauffeur: {
            if (!config_.chauffeur_enabled || !player.in_vehicle) {
                transition(u, player.in_vehicle ? UnitState::Escorting : UnitState::FollowingOnFoot, now_s);
                return;
            }
            if (player.has_waypoint && u.vehicle.valid() && u.crew[0].valid()) {
                const float d = distance_2d(unit_pos, player.waypoint_pos);
                if (d <= config_.chauffeur_arrival_radius_m) {
                    adapter_.clear_ped_tasks(u.crew[0]);
                    transition(u, UnitState::Escorting, now_s);
                } else if ((now_s - u.last_task_refresh_s) >= 0.5) {
                    adapter_.task_vehicle_drive_to_coord(
                        u.crew[0], u.vehicle, player.waypoint_pos,
                        config_.base_cruise_speed_mps, resolve_driving_style(),
                        config_.chauffeur_arrival_radius_m);
                    u.last_task_refresh_s = now_s;
                }
            }
            break;
        }

        case UnitState::HoldingPost: {
            if (!u.posted) {
                transition(u, player.in_vehicle ? UnitState::Escorting : UnitState::FollowingOnFoot, now_s);
                return;
            }
            if (active_threat.valid() && distance_3d(adapter_.get_entity_coords(active_threat), u.post_pos) <= u.post_radius_m) {
                transition(u, UnitState::CombatOnFoot, now_s);
                return;
            }
            if ((now_s - u.last_task_refresh_s) >= 1.0) {
                adapter_.task_guard_position(u.crew[0], u.post_radius_m, u.post_heading_rad);
                u.last_task_refresh_s = now_s;
            }
            break;
        }

        case UnitState::CombatInVehicle: {
            if (!active_threat.valid()) {
                transition(u, player.in_vehicle ? UnitState::Escorting : UnitState::FollowingOnFoot, now_s);
                return;
            }
            if (config_.disembark_policy == DisembarkPolicy::FullAssault) {
                transition(u, UnitState::CombatOnFoot, now_s);
                return;
            }
            if ((now_s - u.last_task_refresh_s) >= kTaskRefreshIntervalS) {
                refresh_combat(u, player, active_threat, true, now_s);
                if (config_.chase_hostile_vehicles && u.slot_index == 0 && u.crew[0].valid()) {
                    adapter_.task_vehicle_chase(u.crew[0], active_threat);
                }
                u.last_task_refresh_s = now_s;
            }
            break;
        }

        case UnitState::CombatOnFoot: {
            if (!active_threat.valid()) {
                if (u.posted) transition(u, UnitState::HoldingPost, now_s);
                else if (player.in_vehicle) transition(u, UnitState::Boarding, now_s);
                else transition(u, UnitState::FollowingOnFoot, now_s);
                return;
            }
            if ((now_s - u.last_task_refresh_s) >= kTaskRefreshIntervalS) {
                refresh_combat(u, player, active_threat, false, now_s);
                u.last_task_refresh_s = now_s;
            }
            break;
        }

        case UnitState::StuckRecovery: {
            ++u.stuck_attempts;
            if (u.crew[0].valid() && u.vehicle.valid()) {
                adapter_.task_vehicle_reverse_nudge(u.crew[0], u.vehicle);
            }
            if (u.stuck_attempts >= 2 && config_.warp_enabled) {
                u.stuck_attempts = 0;
                transition(u, UnitState::CatchupWarp, now_s);
            } else {
                transition(u, (u.prev_state == UnitState::StuckRecovery) ? UnitState::Escorting : u.prev_state, now_s);
            }
            break;
        }

        case UnitState::CatchupDrive: {
            if (config_.warp_enabled && u.distance_to_leader_m > config_.warp_distance_m) {
                transition(u, UnitState::CatchupWarp, now_s);
                return;
            }
            if (u.distance_to_leader_m <= config_.min_distance_m * 2.5f) {
                u.catchup_vehicle_requested = false;
                transition(u, player.in_vehicle ? UnitState::Escorting : UnitState::FollowingOnFoot, now_s);
                return;
            }
            if (u.vehicle.valid() && u.crew[0].valid()) {
                adapter_.set_vehicle_limit_speed_inactive(u.vehicle, false);
                adapter_.set_drive_cruise_speed(u.crew[0], config_.max_catchup_speed_mps);
                adapter_.task_vehicle_drive_to_coord(
                    u.crew[0], u.vehicle, player.position,
                    config_.max_catchup_speed_mps, resolve_driving_style(),
                    config_.min_distance_m);
            }
            break;
        }

        case UnitState::CatchupWarp: {
            const Vec3 local_off = compute_formation_offset_rad(
                config_.formation_preset, u.slot_index, clamp_val(config_.escort_vehicle_count, 1, kMaxEscortSlots),
                config_.spawn_distance_m, config_.lateral_offset_m,
                config_.dynamic_narrow_collapse, player.speed_mps, false);
            Vec3 dest = local_to_world_rad(player.position, player.heading_rad, local_off);
            float dest_heading = player.heading_rad;
            // Dry-ground/road search <= 150 m (ViceHook teleport lesson)
            adapter_.find_safe_ground_near(dest, 150.0f, dest, dest_heading);

            if (u.vehicle.valid()) {
                adapter_.set_entity_coords_heading(u.vehicle, dest, dest_heading);
                adapter_.set_entity_velocity_zero(u.vehicle);
                adapter_.set_vehicle_on_ground(u.vehicle);
            } else if (u.crew[0].valid()) {
                adapter_.set_entity_coords_heading(u.crew[0], dest, dest_heading);
                adapter_.set_entity_velocity_zero(u.crew[0]);
            }
            u.last_progress_pos = dest;
            u.stuck_timer_s = 0.0;
            u.stuck_attempts = 0;
            transition(u, player.in_vehicle ? UnitState::Escorting : UnitState::FollowingOnFoot, now_s);
            break;
        }

        default:
            break;
    }
}

int ConvoyBrain::active_unit_count() const noexcept {
    int n = 0;
    for (const auto& u : units_) {
        if (u.state != UnitState::Unspawned && u.state != UnitState::Dismissed) ++n;
    }
    return n;
}

int ConvoyBrain::active_guard_count() const noexcept {
    int n = 0;
    for (const auto& u : units_) {
        n += u.crew_alive_count;
    }
    return n;
}

} // namespace convoy
