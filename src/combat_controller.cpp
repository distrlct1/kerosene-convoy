#include "combat_controller.h"
#include "convoy_math.h"

#include <algorithm>
#include <cstdio>

namespace convoy {
namespace {

constexpr double kStickyTargetHoldS        = 2.0;  // Hold live target to suppress A->B flip churn
constexpr double kCombatTaskCooldownS      = 2.5;  // Min re-task interval on steady threat
constexpr double kCombatChaseIntervalS     = 1.0;  // Independent TASK_VEHICLE_CHASE timer
constexpr double kFollowCombatLogIntervalS = 15.0; // Throttle FOLLOW_COMBAT telemetry per slot
constexpr double kShootCheckIntervalS      = 5.0;  // Steady-state SHOOT_CHECK flush per slot
constexpr double kShootEdgeMinIntervalS    = 2.0;  // Min gap for rising-edge shooting=1 flush

void poll_and_log_shoot_check(
    INativeAdapter& adapter,
    Diagnostics& diag,
    ConvoyUnit& u,
    double now_s) {

    bool any_latched = false;
    for (int k = 0; k < kMaxCrewPerSlot; ++k) {
        const EntityRef p = u.crew[k];
        if (!p.valid() || adapter.entity_is_dead(p)) continue;

        const bool is_shooting = adapter.is_ped_shooting(p);
        const bool is_driveby = adapter.is_ped_doing_driveby(p);
        if (is_shooting) {
            u.crew_fired_in_window[k] = true;
        }

        const int shooting = is_shooting ? 1 : 0;
        const int driveby = is_driveby ? 1 : 0;
        const double elapsed = now_s - u.crew_last_shoot_check_s[k];
        const bool interval_due = elapsed >= kShootCheckIntervalS;
        const bool rising_edge_due = (shooting == 1 && u.crew_last_shooting_state[k] != 1 && elapsed >= kShootEdgeMinIntervalS);
        if (interval_due || rising_edge_due) {
            char smsg[112];
            std::snprintf(smsg, sizeof(smsg),
                          "Phase5: SHOOT_CHECK slot=%d crew=%d shooting=%d latched=%d driveby=%d",
                          u.slot_index + 1, k, shooting, u.crew_fired_in_window[k] ? 1 : 0, driveby);
            diag.log(LogLevel::Info, now_s, smsg);
            u.crew_last_shooting_state[k] = shooting;
            u.crew_last_shoot_check_s[k] = now_s;
            if (interval_due) {
                u.crew_fired_in_window[k] = false;
            }
        } else if (shooting == 0 && u.crew_last_shooting_state[k] == 1) {
            u.crew_last_shooting_state[k] = 0;
        }
        if (u.crew_fired_in_window[k]) {
            any_latched = true;
        }
    }
    u.fired_in_window = any_latched;
}

} // namespace

CombatController::CombatController(
    INativeAdapter& adapter,
    Diagnostics& diag,
    ConvoyConfig& config,
    DrivingCallRecorder& trace,
    DrivingController& driving)
    : adapter_(adapter)
    , diag_(diag)
    , config_(config)
    , trace_(trace)
    , driving_(driving) {}

EntityRef CombatController::evaluate_threat(const Vec3& unit_pos) const {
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
    return active_threat;
}

EntityRef CombatController::evaluate_threat(
    ConvoyUnit& u,
    const Vec3& unit_pos,
    const std::vector<ConvoyUnit>& units,
    const PlayerSnapshot& player,
    double now_s) {

    const int wanted = adapter_.get_player_wanted_level();
    if (wanted != last_wanted_level_) {
        last_wanted_level_ = wanted;
        char wmsg[64];
        std::snprintf(wmsg, sizeof(wmsg), "Phase5: WANTED level=%d", wanted);
        diag_.log(LogLevel::Info, now_s, wmsg);
    }

    EntityRef active_threat{};
    if (config_.roe_posture != RoePosture::Passive) {
        if (marked_target_.valid() && adapter_.entity_exists(marked_target_) && !adapter_.entity_is_dead(marked_target_)) {
            active_threat = marked_target_;
        } else if (config_.roe_posture == RoePosture::Defensive || config_.roe_posture == RoePosture::Aggressive) {
            std::vector<EntityRef> exclude;
            if (player.ped.valid()) exclude.push_back(player.ped);
            for (const auto& unit : units) {
                for (const auto& p : unit.crew) {
                    if (p.valid()) exclude.push_back(p);
                }
            }
            auto threats = adapter_.find_hostile_threats_excluding(unit_pos, config_.engagement_range_m, exclude);
            std::vector<EntityRef> valid_threats;
            for (const auto& t : threats) {
                if (!t.valid() || !adapter_.entity_exists(t) || adapter_.entity_is_dead(t)) continue;
                if (std::find(exclude.begin(), exclude.end(), t) != exclude.end()) continue;
                if (config_.protect_story_leads && adapter_.is_story_lead(t)) continue;
                if (!config_.target_protected_npcs && adapter_.is_protected_npc(t)) continue;
                if (distance_3d(adapter_.get_entity_coords(t), unit_pos) > config_.engagement_range_m) continue;
                valid_threats.push_back(t);
            }
            if (!valid_threats.empty()) {
                const bool hold_sticky =
                    u.last_engaged_threat.valid() &&
                    ((now_s - u.threat_acquired_s) < kStickyTargetHoldS) &&
                    (std::find(valid_threats.begin(), valid_threats.end(), u.last_engaged_threat) != valid_threats.end());
                active_threat = hold_sticky ? u.last_engaged_threat : valid_threats.front();
            }
        }
    }

    if (!active_threat.valid()) {
        u.last_engaged_threat = EntityRef{};
        u.threat_acquired_s = -10.0;
        u.fired_in_window = false;
        u.last_shooting_state = -1;
        u.crew_fired_in_window.fill(false);
        u.crew_last_shooting_state.fill(-1);
    }
    return active_threat;
}

void CombatController::refresh_follow_on_foot(
    ConvoyUnit& u,
    const PlayerSnapshot& player,
    const std::vector<ConvoyUnit>& units,
    double now_s) {

    if (config_.on_foot_mode == OnFootMode::FollowInVehicle && u.vehicle.valid() &&
        adapter_.get_vehicle_ped_is_in(u.crew[0]) == u.vehicle) {
        driving_.refresh_vehicle_escort(u, player, units, now_s);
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

void CombatController::refresh_combat(
    ConvoyUnit& u,
    const PlayerSnapshot& /*player*/,
    const EntityRef& threat,
    bool in_vehicle,
    double now_s) {

    if (!threat.valid()) return;
    if (config_.protect_story_leads && adapter_.is_story_lead(threat)) return;

    const bool target_changed = (threat != u.last_engaged_threat);
    if (!target_changed && (now_s - u.last_combat_task_s) < kCombatTaskCooldownS) {
        return;
    }

    const bool use_drive_by = (config_.driveby_native != "shoot_at_ped");
    const uint64_t raw_id = (threat.b != 0) ? threat.b : threat.a;
    const int wanted = (last_wanted_level_ >= 0) ? last_wanted_level_ : adapter_.get_player_wanted_level();
    bool issued_any = false;

    for (int k = 0; k < kMaxCrewPerSlot; ++k) {
        const EntityRef p = u.crew[k];
        if (!p.valid() || adapter_.entity_is_dead(p)) continue;
        const bool ped_in_veh = (in_vehicle || !u.vehicle.valid()) && adapter_.get_vehicle_ped_is_in(p).valid();
        if (!ped_in_veh && !u.crew_on_foot_style[k]) {
            adapter_.set_ped_on_foot_combat_style(p, true);
            u.crew_on_foot_style[k] = true;
        } else if (ped_in_veh && u.crew_on_foot_style[k]) {
            adapter_.set_ped_on_foot_combat_style(p, false);
            u.crew_on_foot_style[k] = false;
        }
        if (k == 0 && config_.disembark_policy == DisembarkPolicy::NeverLeaveDriver && ped_in_veh) {
            continue;
        }
        // Keep active drive-by running on the same sticky target without resetting aim/lean-out animation.
        if (ped_in_veh && config_.vehicle_driveby && !target_changed && adapter_.is_ped_doing_driveby(p)) {
            continue;
        }
        adapter_.register_target(p, threat);
        const char* native_name = "TASK_COMBAT_PED";
        if (ped_in_veh && config_.vehicle_driveby) {
            if (use_drive_by) {
                adapter_.task_drive_by(p, threat, config_.engagement_range_m);
                native_name = "TASK_DRIVE_BY";
            } else {
                adapter_.task_driveby_target(p, threat);
                native_name = "TASK_VEHICLE_SHOOT_AT_PED";
            }
        } else {
            adapter_.task_combat_ped(p, threat);
        }
        issued_any = true;
        char tmsg[160];
        std::snprintf(tmsg, sizeof(tmsg),
                      "Phase5: THREAT_ENGAGE slot=%d crew=%d target=0x%016llX roe=%s wanted=%d native=%s",
                      u.slot_index + 1, k, static_cast<unsigned long long>(raw_id),
                      to_string(config_.roe_posture), wanted, native_name);
        diag_.log(LogLevel::Info, now_s, tmsg);
        if (!config_.all_guards_engage) break;
    }

    if (target_changed) {
        u.threat_acquired_s = now_s;
    }
    if (issued_any || target_changed) {
        u.last_engaged_threat = threat;
        u.last_combat_task_s = now_s;
    }
}

void CombatController::tick_holding_post(
    ConvoyUnit& u,
    const PlayerSnapshot& player,
    const EntityRef& active_threat,
    double now_s,
    const TransitionFn& transition) {

    if (!u.posted) {
        if (trace_.enabled()) {
            const uint64_t target_id = player.vehicle.valid() ? player.vehicle.a : player.ped.a;
            trace_.record_call(now_s, u.slot_index, "CATCHUP_WARP", target_id, 0.0f, 0u,
                               0.0f, u.distance_to_leader_m, "catchup_warp");
        }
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
}

void CombatController::tick_combat_in_vehicle(
    ConvoyUnit& u,
    const PlayerSnapshot& player,
    const std::vector<ConvoyUnit>& units,
    const EntityRef& active_threat,
    double now_s,
    const TransitionFn& transition) {

    if (!active_threat.valid()) {
        if (trace_.enabled()) {
            const uint64_t target_id = player.vehicle.valid() ? player.vehicle.a : player.ped.a;
            trace_.record_call(now_s, u.slot_index, "CATCHUP_WARP", target_id, 0.0f, 0u,
                               0.0f, u.distance_to_leader_m, "catchup_warp");
        }
        transition(u, player.in_vehicle ? UnitState::Escorting : UnitState::FollowingOnFoot, now_s);
        return;
    }
    if (config_.disembark_policy == DisembarkPolicy::FullAssault) {
        transition(u, UnitState::CombatOnFoot, now_s);
        return;
    }

    refresh_combat(u, player, active_threat, true, now_s);

    // Preserve vehicle escort driving during combat (or run independent chase timer).
    if (config_.chase_hostile_vehicles && u.slot_index == 0 && u.crew[0].valid()) {
        const bool need_chase =
            (u.active_drive_kind != ActiveDriveKind::Chase) ||
            (u.active_drive_target != active_threat) ||
            ((now_s - u.last_chase_refresh_s) >= kCombatChaseIntervalS);
        if (need_chase) {
            adapter_.task_vehicle_chase(u.crew[0], active_threat);
            u.active_drive_kind = ActiveDriveKind::Chase;
            u.active_drive_target = active_threat;
            u.last_chase_refresh_s = now_s;
            if (trace_.enabled() && u.vehicle.valid()) {
                trace_.record_call(now_s, u.slot_index, "TASK_VEHICLE_CHASE", active_threat.a, 0.0f, 0u,
                                   adapter_.get_entity_speed_mps(u.vehicle), u.distance_to_leader_m, "combat_chase");
            }
        }
    } else if (player.in_vehicle && u.vehicle.valid() && u.crew[0].valid()) {
        driving_.refresh_vehicle_escort(u, player, units, now_s);
        if ((now_s - u.last_follow_combat_log_s) >= kFollowCombatLogIntervalS) {
            char fmsg[64];
            std::snprintf(fmsg, sizeof(fmsg), "Phase5: FOLLOW_COMBAT slot=%d", u.slot_index + 1);
            diag_.log(LogLevel::Info, now_s, fmsg);
            u.last_follow_combat_log_s = now_s;
        }
    }

    poll_and_log_shoot_check(adapter_, diag_, u, now_s);
}

void CombatController::tick_combat_on_foot(
    ConvoyUnit& u,
    const PlayerSnapshot& player,
    const EntityRef& active_threat,
    double now_s,
    const TransitionFn& transition) {

    if (!active_threat.valid()) {
        if (u.posted) transition(u, UnitState::HoldingPost, now_s);
        else if (player.in_vehicle && u.vehicle.valid()) transition(u, UnitState::Boarding, now_s);
        else transition(u, UnitState::FollowingOnFoot, now_s);
        return;
    }

    refresh_combat(u, player, active_threat, false, now_s);
    poll_and_log_shoot_check(adapter_, diag_, u, now_s);
}

void CombatController::order_stay_follow_toggle(std::vector<ConvoyUnit>& units) {
    for (auto& u : units) {
        if (u.state == UnitState::Unspawned || u.state == UnitState::Faulted) continue;
        u.is_holding_stay = !u.is_holding_stay;
        if (u.is_holding_stay && u.crew[0].valid()) {
            adapter_.clear_ped_tasks(u.crew[0]);
            adapter_.task_guard_position(u.crew[0], 3.0f, adapter_.get_entity_heading_rad(u.crew[0]));
        }
    }
}

void CombatController::order_holster_toggle(std::vector<ConvoyUnit>& units) {
    set_weapons_holstered(units, !config_.weapons_holstered);
}

void CombatController::set_weapons_holstered(std::vector<ConvoyUnit>& units, bool holstered) {
    config_.weapons_holstered = holstered;
    for (auto& u : units) {
        for (const auto& p : u.crew) {
            if (p.valid()) adapter_.set_ped_holstered(p, config_.weapons_holstered);
        }
    }
}

void CombatController::order_post_at_player(std::vector<ConvoyUnit>& units) {
    const PlayerSnapshot player = adapter_.query_player();
    if (!player.valid) return;
    for (auto& u : units) {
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

void CombatController::order_takedown_aimed(std::vector<ConvoyUnit>& units) {
    EntityRef target{};
    if (!adapter_.get_aimed_entity(target) || !target.valid()) return;
    // Never target player, Jason, or Lucia when protect_story_leads is enabled.
    if (config_.protect_story_leads && adapter_.is_story_lead(target)) return;
    if (!config_.target_protected_npcs && adapter_.is_protected_npc(target)) return;

    marked_target_ = target;
    for (auto& u : units) {
        if (u.state == UnitState::Unspawned || u.state == UnitState::Faulted) continue;
        for (const auto& p : u.crew) {
            if (!p.valid() || adapter_.entity_is_dead(p)) continue;
            adapter_.task_combat_ped(p, target);
            if (!config_.all_guards_engage) break;
        }
    }
}

} // namespace convoy
