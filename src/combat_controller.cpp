#include "combat_controller.h"
#include "convoy_math.h"

namespace convoy {
namespace {

constexpr double kTaskRefreshIntervalS = 0.20; // ~5 Hz round-robin per unit (non-driving tasks)
constexpr double kCombatChaseIntervalS = 1.0;  // Guard TASK_VEHICLE_CHASE in CombatInVehicle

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

void CombatController::refresh_follow_on_foot(
    ConvoyUnit& u,
    const PlayerSnapshot& player,
    const std::array<ConvoyUnit, kMaxEscortSlots>& units,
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
    double /*now_s*/) {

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
    if ((now_s - u.last_task_refresh_s) >= kTaskRefreshIntervalS) {
        refresh_combat(u, player, active_threat, true, now_s);
        if (config_.chase_hostile_vehicles && u.slot_index == 0 && u.crew[0].valid()) {
            const bool need_chase =
                (u.active_drive_kind != ActiveDriveKind::Chase) ||
                (u.active_drive_target != active_threat) ||
                ((now_s - u.last_task_refresh_s) >= kCombatChaseIntervalS);
            if (need_chase) {
                adapter_.task_vehicle_chase(u.crew[0], active_threat);
                u.active_drive_kind = ActiveDriveKind::Chase;
                u.active_drive_target = active_threat;
                if (trace_.enabled() && u.vehicle.valid()) {
                    trace_.record_call(now_s, u.slot_index, "TASK_VEHICLE_CHASE", active_threat.a, 0.0f, 0u,
                                       adapter_.get_entity_speed_mps(u.vehicle), u.distance_to_leader_m, "combat_chase");
                }
            }
        }
        u.last_task_refresh_s = now_s;
    }
}

void CombatController::tick_combat_on_foot(
    ConvoyUnit& u,
    const PlayerSnapshot& player,
    const EntityRef& active_threat,
    double now_s,
    const TransitionFn& transition) {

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
}

void CombatController::order_stay_follow_toggle(std::array<ConvoyUnit, kMaxEscortSlots>& units) {
    for (auto& u : units) {
        if (u.state == UnitState::Unspawned || u.state == UnitState::Faulted) continue;
        u.is_holding_stay = !u.is_holding_stay;
        if (u.is_holding_stay && u.crew[0].valid()) {
            adapter_.clear_ped_tasks(u.crew[0]);
            adapter_.task_guard_position(u.crew[0], 3.0f, adapter_.get_entity_heading_rad(u.crew[0]));
        }
    }
}

void CombatController::order_holster_toggle(std::array<ConvoyUnit, kMaxEscortSlots>& units) {
    config_.weapons_holstered = !config_.weapons_holstered;
    for (auto& u : units) {
        for (const auto& p : u.crew) {
            if (p.valid()) adapter_.set_ped_holstered(p, config_.weapons_holstered);
        }
    }
}

void CombatController::order_post_at_player(std::array<ConvoyUnit, kMaxEscortSlots>& units) {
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

void CombatController::order_takedown_aimed(std::array<ConvoyUnit, kMaxEscortSlots>& units) {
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
