#include "driving_controller.h"
#include "convoy_math.h"

#include <algorithm>
#include <cmath>

namespace convoy {
namespace {

constexpr double kSpeedUpdateIntervalS   = 0.75; // Safe interval for minor cruise-speed updates (fallback modes only)
constexpr float  kSpeedImmediateDeltaMps = 2.0f; // Update speed immediately on large delta
constexpr float  kSpeedMinorDeltaMps     = 0.25f;
constexpr float  kStuckDispThresholdM    = 1.5f;
constexpr float  kPackSwapMinSpeedMps    = 5.0f;
constexpr float  kPackSwapLeadMarginM    = 6.0f;
constexpr double kPackSwapCooldownS      = 1.5;

// Phase 4: Standstill gap and auto-switching Calm / Cut-Up traffic mood constants.
constexpr double kMaxClampedDtS               = 0.25;
constexpr float  kStandstillEnterSpeedMps     = 1.0f;
constexpr double kStandstillEnterDelayS       = 0.5;
constexpr float  kStandstillExitSpeedMps      = 1.5f;
constexpr float  kStandstillPursuitDistM      = 2.0f;
constexpr float  kStandstillPullupMinDistM    = 7.0f;
constexpr float  kStandstillPullupMaxDistM    = 45.0f;
constexpr float  kStandstillPullupMaxUnitSpd  = 4.0f;
constexpr float  kStandstillPullupTargetGapM  = 6.0f;
constexpr float  kStandstillPullupCruiseMps   = 6.0f;
constexpr float  kStandstillPullupStopRadiusM = 0.5f;
constexpr uint32_t kStandstillPullupDriveStyle = 0x104087u;
constexpr float  kStandstillPullupLeaderShiftM = 2.5f;
constexpr double kStandstillPullupCooldownS   = 1.5;
constexpr int    kStandstillPullupMaxPerStop  = 3;
constexpr float  kCutUpTightenM               = 2.0f;
constexpr float  kCutUpMinPursuitDistM        = 4.0f;
constexpr float  kCutUpHighSpeedMps           = 20.0f;
constexpr float  kCutUpWeaveMinSpeedMps       = 10.0f;
constexpr float  kCutUpWeaveYawRateRadS       = 0.25f;
constexpr double kCutUpWeaveWindowS           = 2.5;
constexpr float  kCalmReturnMaxSpeedMps       = 14.0f;
constexpr double kCalmReturnDwellS            = 3.0;

} // namespace

DrivingController::DrivingController(INativeAdapter& adapter, ConvoyConfig& config, DrivingCallRecorder& trace)
    : adapter_(adapter)
    , config_(config)
    , trace_(trace) {}

void DrivingController::reset_drive_tracking(ConvoyUnit& u, double now_s) noexcept {
    u.active_drive_kind = ActiveDriveKind::None;
    u.active_drive_target = EntityRef{};
    u.active_drive_style = 0u;
    u.active_drive_mode = -999;
    u.active_waypoint_dest = Vec3{};
    u.active_waypoint_pace = 0;
    u.last_sent_speed_mps = -1.0f;
    u.last_sent_pursuit_dist_m = -1.0f;
    u.standstill_pullup_active = false;
    u.standstill_pullup_count = 0;
    u.last_standstill_pullup_s = -100.0;
    u.last_pullup_leader_pos = Vec3{};
    u.last_speed_update_s = now_s - 10.0;
    u.driver_profile_dirty = true;
}

void DrivingController::reset_traffic_mood() noexcept {
    traffic_mood_ = TrafficMood::Calm;
    standstill_active_ = false;
    standstill_timer_s_ = 0.0;
    calm_dwell_timer_s_ = 0.0;
    has_prev_player_heading_ = false;
    prev_player_heading_rad_ = 0.0f;
    last_weave_yaw_sign_ = 0;
    last_weave_yaw_time_s_ = -100.0;
    last_weave_reversal_s_ = -100.0;
}

float DrivingController::active_extra_gap_m() const noexcept {
    if (config_.min_distance_m <= 0.0f) return 0.0f;
    return effective_companion_chase_distance_m() - config_.min_distance_m;
}

float DrivingController::effective_companion_chase_distance_m() const noexcept {
    if (config_.min_distance_m <= 0.0f) return 0.0f;
    if (standstill_active_) {
        return std::min(config_.min_distance_m, kStandstillPursuitDistM);
    }
    if (traffic_mood_ == TrafficMood::CutUp) {
        return std::min(config_.min_distance_m, std::max(kCutUpMinPursuitDistM, config_.min_distance_m - kCutUpTightenM));
    }
    return config_.min_distance_m;
}

void DrivingController::update_traffic_mood(
    const PlayerSnapshot& player,
    std::vector<ConvoyUnit>& units,
    double dt_s,
    double now_s,
    Diagnostics* /*diag*/) {

    if (!player.valid || !player.alive || !player.in_vehicle) {
        for (auto& u : units) {
            u.standstill_pullup_active = false;
            u.standstill_pullup_count = 0;
            u.last_standstill_pullup_s = -100.0;
            u.last_pullup_leader_pos = Vec3{};
        }
        reset_traffic_mood();
        return;
    }
    if (dt_s <= 0.0) {
        return;
    }
    const double clamped_dt = std::min(dt_s, kMaxClampedDtS);

    const TrafficMood prev_mood = traffic_mood_;
    const bool prev_standstill = standstill_active_;

    // Heading-delta weaving detector using wrapped deltas across +-pi.
    if (has_prev_player_heading_) {
        const float d_heading = normalize_rad(player.heading_rad - prev_player_heading_rad_);
        const float yaw_rate = d_heading / static_cast<float>(clamped_dt);
        if (player.speed_mps >= kCutUpWeaveMinSpeedMps && std::fabs(yaw_rate) >= kCutUpWeaveYawRateRadS) {
            const int sign = (yaw_rate > 0.0f) ? 1 : -1;
            if (last_weave_yaw_sign_ != 0 &&
                sign != last_weave_yaw_sign_ &&
                (now_s - last_weave_yaw_time_s_) <= kCutUpWeaveWindowS) {
                last_weave_reversal_s_ = now_s;
            }
            last_weave_yaw_sign_ = sign;
            last_weave_yaw_time_s_ = now_s;
        }
    }
    prev_player_heading_rad_ = player.heading_rad;
    has_prev_player_heading_ = true;

    // Standstill-gap FSM with hysteresis.
    if (!standstill_active_) {
        if (player.speed_mps < kStandstillEnterSpeedMps) {
            standstill_timer_s_ += clamped_dt;
            if (standstill_timer_s_ >= kStandstillEnterDelayS) {
                standstill_active_ = true;
            }
        } else {
            standstill_timer_s_ = 0.0;
        }
    } else if (player.speed_mps >= kStandstillExitSpeedMps) {
        standstill_active_ = false;
        standstill_timer_s_ = 0.0;
    }

    // Auto Calm / Cut-Up mood FSM.
    const bool recent_weave = (now_s - last_weave_reversal_s_) <= kCutUpWeaveWindowS;
    if (traffic_mood_ == TrafficMood::Calm) {
        if (!standstill_active_ &&
            (player.speed_mps >= kCutUpHighSpeedMps ||
             (player.speed_mps >= kCutUpWeaveMinSpeedMps && recent_weave))) {
            traffic_mood_ = TrafficMood::CutUp;
            calm_dwell_timer_s_ = 0.0;
        }
    } else {
        if (player.speed_mps <= kCalmReturnMaxSpeedMps && !recent_weave) {
            calm_dwell_timer_s_ += clamped_dt;
            if (calm_dwell_timer_s_ >= kCalmReturnDwellS) {
                traffic_mood_ = TrafficMood::Calm;
                calm_dwell_timer_s_ = 0.0;
            }
        } else {
            calm_dwell_timer_s_ = 0.0;
        }
    }

    if (traffic_mood_ != prev_mood || standstill_active_ != prev_standstill) {
        if (standstill_active_ != prev_standstill) {
            if (standstill_active_) {
                for (auto& u : units) {
                    u.standstill_pullup_active = false;
                    u.standstill_pullup_count = 0;
                    u.last_standstill_pullup_s = -100.0;
                    u.last_pullup_leader_pos = Vec3{};
                }
            } else {
                for (auto& u : units) {
                    const bool had_pullup = u.standstill_pullup_active;
                    u.standstill_pullup_active = false;
                    u.standstill_pullup_count = 0;
                    u.last_standstill_pullup_s = -100.0;
                    u.last_pullup_leader_pos = Vec3{};
                    if (had_pullup && u.state == UnitState::Escorting && !u.is_holding_stay &&
                        u.vehicle.valid() && u.crew[0].valid()) {
                        u.last_sent_pursuit_dist_m = -1.0f;
                        refresh_vehicle_escort(u, player, units, now_s);
                    }
                }
            }
        }
        update_companion_chase_distance(units);
        const bool want_racing = (!standstill_active_ && traffic_mood_ == TrafficMood::CutUp);
        for (auto& u : units) {
            if (u.state == UnitState::Escorting && !u.is_holding_stay &&
                u.active_drive_kind == ActiveDriveKind::CompanionChase &&
                u.vehicle.valid() && u.veh_racing_applied != want_racing) {
                adapter_.set_vehicle_is_racing(u.vehicle, want_racing);
                u.veh_racing_applied = want_racing;
            }
        }
    }

    // Standstill pull-up via verified TASK_VEHICLE_DRIVE_TO_COORD (0x104087u) to bypass Clip A ~13 m floor.
    if (standstill_active_) {
        const int cap = static_cast<int>(units.size());
        Vec3 prev_pos = player.position;
        for (size_t rank = 0; rank < pack_order_.size(); ++rank) {
            const int slot = pack_order_[rank];
            if (slot < 0 || slot >= cap) continue;
            ConvoyUnit& u = units[slot];
            if (u.state != UnitState::Escorting || u.is_holding_stay || !u.vehicle.valid() || !u.crew[0].valid() ||
                (u.active_drive_kind != ActiveDriveKind::CompanionChase && !u.standstill_pullup_active)) {
                continue;
            }
            const Vec3 u_pos = adapter_.get_entity_coords(u.vehicle);
            const float u_spd = adapter_.get_entity_speed_mps(u.vehicle);
            const float dist_3d = distance_3d(u_pos, prev_pos);
            if (dist_3d > kStandstillPullupMinDistM &&
                dist_3d < kStandstillPullupMaxDistM &&
                u_spd < kStandstillPullupMaxUnitSpd &&
                u.standstill_pullup_count < kStandstillPullupMaxPerStop) {
                const bool need_first = !u.standstill_pullup_active;
                const bool need_refresh =
                    u.standstill_pullup_active &&
                    (now_s - u.last_standstill_pullup_s) >= kStandstillPullupCooldownS &&
                    distance_3d(prev_pos, u.last_pullup_leader_pos) >= kStandstillPullupLeaderShiftM;
                if (need_first || need_refresh) {
                    const float dx = prev_pos.x - u_pos.x;
                    const float dy = prev_pos.y - u_pos.y;
                    const float d2d = std::sqrt(dx * dx + dy * dy);
                    if (d2d > kStandstillPullupTargetGapM) {
                        const Vec3 target{
                            prev_pos.x - (dx / d2d) * kStandstillPullupTargetGapM,
                            prev_pos.y - (dy / d2d) * kStandstillPullupTargetGapM,
                            prev_pos.z};
                        adapter_.task_vehicle_drive_to_coord(
                            u.crew[0], u.vehicle, target,
                            kStandstillPullupCruiseMps, kStandstillPullupDriveStyle, kStandstillPullupStopRadiusM);
                        if (u.veh_racing_applied) {
                            adapter_.set_vehicle_is_racing(u.vehicle, false);
                            u.veh_racing_applied = false;
                        }
                        u.active_drive_kind = ActiveDriveKind::DriveToCoord;
                        u.standstill_pullup_active = true;
                        ++u.standstill_pullup_count;
                        u.last_standstill_pullup_s = now_s;
                        u.last_pullup_leader_pos = prev_pos;
                        u.last_sent_pursuit_dist_m = -1.0f;
                    }
                }
            }
            prev_pos = u_pos;
        }
    }
}

void DrivingController::clear_pack_order() noexcept {
    pack_order_.clear();
    last_pack_swap_s_ = -10.0;
}

void DrivingController::update_pack_order(
    const PlayerSnapshot& player,
    const std::vector<ConvoyUnit>& units,
    double now_s) {

    if (!player.valid || !player.alive || !player.in_vehicle || !player.vehicle.valid()) {
        return;
    }

    const int cap = static_cast<int>(units.size());
    auto is_eligible = [&](int idx) -> bool {
        if (idx < 0 || idx >= cap) return false;
        const ConvoyUnit& u = units[idx];
        if (u.state != UnitState::Escorting || u.is_holding_stay) return false;
        return u.vehicle.valid() && adapter_.entity_exists(u.vehicle) && !adapter_.entity_is_dead(u.vehicle) &&
               u.crew[0].valid() && adapter_.entity_exists(u.crew[0]) && !adapter_.entity_is_dead(u.crew[0]);
    };

    const float fwd_x = -std::sin(player.heading_rad);
    const float fwd_y = std::cos(player.heading_rad);
    auto proj_of = [&](int idx) -> float {
        const Vec3 p = adapter_.get_entity_coords(units[idx].vehicle);
        return (p.x - player.position.x) * fwd_x + (p.y - player.position.y) * fwd_y;
    };

    // Prune inactive, dead, or holding slots immediately (no cooldown).
    pack_order_.erase(
        std::remove_if(pack_order_.begin(), pack_order_.end(), [&](int slot) {
            return !is_eligible(slot);
        }),
        pack_order_.end());

    // Insert newly active slots sorted by projection along the player forward axis.
    std::vector<int> newly_active;
    for (int i = 0; i < cap; ++i) {
        if (!is_eligible(i)) continue;
        if (std::find(pack_order_.begin(), pack_order_.end(), i) == pack_order_.end()) {
            newly_active.push_back(i);
        }
    }
    if (!newly_active.empty()) {
        std::sort(newly_active.begin(), newly_active.end(), [&](int a, int b) {
            const float pa = proj_of(a);
            const float pb = proj_of(b);
            if (pa != pb) return pa > pb;
            return a < b;
        });
        for (int new_slot : newly_active) {
            const float new_proj = proj_of(new_slot);
            auto pos = pack_order_.end();
            for (auto it = pack_order_.begin(); it != pack_order_.end(); ++it) {
                if (new_proj > proj_of(*it)) {
                    pos = it;
                    break;
                }
            }
            pack_order_.insert(pos, new_slot);
        }
    }

    // Swap adjacent slots only when player moves fast enough, cooldown elapsed, and lead margin holds.
    if (player.speed_mps >= kPackSwapMinSpeedMps &&
        (now_s - last_pack_swap_s_) >= kPackSwapCooldownS &&
        pack_order_.size() >= 2) {
        for (size_t k = 1; k < pack_order_.size(); ++k) {
            if (proj_of(pack_order_[k]) > proj_of(pack_order_[k - 1]) + kPackSwapLeadMarginM) {
                std::swap(pack_order_[k - 1], pack_order_[k]);
                last_pack_swap_s_ = now_s;
                break;
            }
        }
    }
}

uint32_t DrivingController::resolve_driving_style() const noexcept {
    // Raw override lets Phase 1 live testers A/B test GTA VI bitmasks without recompiling.
    if (config_.drive_style_raw_int != 0) {
        return static_cast<uint32_t>(config_.drive_style_raw_int);
    }
    // GTA VI 1.0.2.1 (DRIVING.md): 0x104087 is verified traffic style; 0x1/0x4 wait ~9 s behind cars, 0x2 stops for peds.
    // Upper GTA V bits (0xC0000, 0x100, 0x200) are unconfirmed on GTA VI 1.0.2.1 and are omitted by default.
    switch (config_.drive_style_preset) {
        case DriveStylePreset::LawfulTraffic:
        case DriveStylePreset::StealthFollow:
            return 0x104087u;
        case DriveStylePreset::EscortTactical:
        case DriveStylePreset::RushedChase:
        case DriveStylePreset::OffRoadDirect:
        case DriveStylePreset::CustomFlags:
            return config_.driving_style;
    }
    return config_.driving_style;
}

int DrivingController::resolve_escort_mode(int slot_index) const noexcept {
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

EntityRef DrivingController::resolve_escort_target(
    int slot_index,
    const PlayerSnapshot& player,
    const std::vector<ConvoyUnit>& units) const {

    if (!player.in_vehicle || !player.vehicle.valid()) {
        return player.ped;
    }
    if (slot_index > 0 &&
        (config_.formation_preset == FormationPreset::ColumnTrail ||
         config_.formation_preset == FormationPreset::FreeFollow)) {
        for (int j = slot_index - 1; j >= 0; --j) {
            const ConvoyUnit& lead = units[j];
            if (lead.state == UnitState::Unspawned || lead.state == UnitState::Dismissed ||
                lead.state == UnitState::Faulted || lead.state == UnitState::Spawning) {
                continue;
            }
            if (lead.vehicle.valid() && adapter_.entity_exists(lead.vehicle) && !adapter_.entity_is_dead(lead.vehicle)) {
                return lead.vehicle;
            }
        }
    }
    return player.vehicle;
}

EntityRef DrivingController::resolve_follow_target_ped(
    int slot_index,
    const PlayerSnapshot& player,
    const std::vector<ConvoyUnit>& units) const {

    const int cap = static_cast<int>(units.size());
    auto it = std::find(pack_order_.begin(), pack_order_.end(), slot_index);
    if (it != pack_order_.end()) {
        const size_t rank = static_cast<size_t>(it - pack_order_.begin());
        if (rank == 0) {
            return player.ped;
        }
        for (size_t j = rank; j > 0; --j) {
            const int lead_idx = pack_order_[j - 1];
            if (lead_idx < 0 || lead_idx >= cap) continue;
            const ConvoyUnit& lead = units[lead_idx];
            if (lead.state != UnitState::Escorting || lead.is_holding_stay) continue;
            if (lead.vehicle.valid() && adapter_.entity_exists(lead.vehicle) && !adapter_.entity_is_dead(lead.vehicle) &&
                lead.crew[0].valid() && adapter_.entity_exists(lead.crew[0]) && !adapter_.entity_is_dead(lead.crew[0])) {
                return lead.crew[0];
            }
        }
    }
    return player.ped;
}

void DrivingController::stop_companion_chase(ConvoyUnit& u, double now_s) {
    if (u.crew[0].valid()) {
        adapter_.clear_ped_tasks(u.crew[0]);
    }
    if (u.vehicle.valid()) {
        adapter_.clear_vehicle_tasks(u.vehicle);
    }
    if (u.veh_racing_applied && u.vehicle.valid()) {
        adapter_.set_vehicle_is_racing(u.vehicle, false);
        u.veh_racing_applied = false;
    }
    reset_drive_tracking(u, now_s);
}

void DrivingController::update_companion_chase_distance(std::vector<ConvoyUnit>& units) {
    const float target_dist = effective_companion_chase_distance_m();
    if (target_dist <= 0.0f) return;
    for (auto& u : units) {
        if (u.state == UnitState::Escorting && !u.is_holding_stay &&
            u.active_drive_kind == ActiveDriveKind::CompanionChase && u.crew[0].valid() &&
            std::fabs(target_dist - u.last_sent_pursuit_dist_m) > 0.01f) {
            adapter_.set_chase_ideal_pursuit_distance(u.crew[0], target_dist);
            u.last_sent_pursuit_dist_m = target_dist;
        }
    }
}

bool DrivingController::is_drive_task_ended(const ConvoyUnit& u) const {
    const auto& c = adapter_.constants();
    uint32_t task_hash = 0u;
    if (u.active_drive_kind == ActiveDriveKind::Escort) task_hash = c.task_hash_vehicle_escort;
    else if (u.active_drive_kind == ActiveDriveKind::Follow) task_hash = c.task_hash_vehicle_follow;
    if (task_hash == 0u || !u.crew[0].valid()) return false;
    const int st = adapter_.get_script_task_status(u.crew[0], task_hash);
    return (st == 7 || st < 0);
}

void DrivingController::refresh_vehicle_escort(
    ConvoyUnit& u,
    const PlayerSnapshot& player,
    const std::vector<ConvoyUnit>& units,
    double now_s) {

    const EntityRef driver = u.crew[0];
    if (!driver.valid() || !u.vehicle.valid()) return;

    const bool use_companion_chase =
        player.in_vehicle && player.vehicle.valid() &&
        (config_.formation_preset == FormationPreset::ColumnTrail ||
         config_.formation_preset == FormationPreset::FreeFollow);

    // Clip A Rockstar companion follow (single-file ped chaining; no cruise-speed polling).
    if (use_companion_chase) {
        if (standstill_active_ && u.standstill_pullup_active) {
            return;
        }
        const EntityRef target_ped = resolve_follow_target_ped(u.slot_index, player, units);
        const uint32_t chase_flags = config_.chase_follow_flags;
        const float dist_to_target = (target_ped.valid() && target_ped != player.ped)
            ? distance_3d(adapter_.get_entity_coords(u.vehicle), adapter_.get_entity_coords(target_ped))
            : u.distance_to_leader_m;

        const bool need_dispatch =
            (u.active_drive_kind != ActiveDriveKind::CompanionChase) ||
            (u.active_drive_target != target_ped) ||
            (u.active_drive_style != chase_flags) ||
            ((u.active_drive_kind == ActiveDriveKind::CompanionChase) && is_drive_task_ended(u));

        const float target_dist = effective_companion_chase_distance_m();
        if (need_dispatch) {
            adapter_.task_vehicle_companion_follow(
                driver, u.vehicle, target_ped, chase_flags, target_dist);
            u.last_sent_pursuit_dist_m = target_dist;
            u.veh_racing_applied = true;
            u.active_drive_kind = ActiveDriveKind::CompanionChase;
            u.active_drive_target = target_ped;
            u.active_drive_style = chase_flags;
            u.active_drive_mode = -999;
            u.last_task_refresh_s = now_s;
            if (trace_.enabled()) {
                const float actual_speed = adapter_.get_entity_speed_mps(u.vehicle);
                trace_.record_call(now_s, u.slot_index, "TASK_VEHICLE_CHASE",
                                   target_ped.a, 0.0f, chase_flags, actual_speed, dist_to_target,
                                   "dispatch_companion_chase");
            }
        }
        const bool want_racing = (!standstill_active_ && traffic_mood_ == TrafficMood::CutUp);
        if (u.veh_racing_applied != want_racing) {
            adapter_.set_vehicle_is_racing(u.vehicle, want_racing);
            u.veh_racing_applied = want_racing;
        }
        if (target_dist > 0.0f && std::fabs(target_dist - u.last_sent_pursuit_dist_m) > 0.01f) {
            adapter_.set_chase_ideal_pursuit_distance(driver, target_dist);
            u.last_sent_pursuit_dist_m = target_dist;
        }
        return;
    }

    // Revert racing flag when leaving Clip A companion chase (on-foot safety or non-single-file mode).
    if (u.veh_racing_applied) {
        adapter_.set_vehicle_is_racing(u.vehicle, false);
        u.veh_racing_applied = false;
    }

    const bool use_escort = (player.in_vehicle && player.vehicle.valid());
    const EntityRef target = resolve_escort_target(u.slot_index, player, units);
    const ActiveDriveKind kind = use_escort ? ActiveDriveKind::Escort : ActiveDriveKind::Follow;
    const int mode = use_escort ? resolve_escort_mode(u.slot_index) : -999;
    const uint32_t style = resolve_driving_style();

    const float dist_to_target = (target.valid() && target != player.vehicle && target != player.ped)
        ? distance_3d(adapter_.get_entity_coords(u.vehicle), adapter_.get_entity_coords(target))
        : u.distance_to_leader_m;

    const float speed = compute_speed_match_mps(
        player.speed_mps, dist_to_target,
        config_.base_cruise_speed_mps, config_.max_catchup_speed_mps,
        config_.match_leader_speed);

    const bool need_dispatch =
        (u.active_drive_kind != kind) ||
        (u.active_drive_target != target) ||
        (u.active_drive_style != style) ||
        (use_escort && u.active_drive_mode != mode) ||
        ((u.active_drive_kind == kind) && is_drive_task_ended(u));

    if (need_dispatch || u.driver_profile_dirty) {
        adapter_.set_driver_ability(driver, config_.driver_ability);
        adapter_.set_driver_aggressiveness(driver, clamp_val(config_.driver_aggressiveness, 0.0f, 1.0f));
        adapter_.set_vehicle_limit_speed_inactive(u.vehicle, config_.limit_when_inactive);
        u.driver_profile_dirty = false;
    }

    if (need_dispatch) {
        if (use_escort) {
            adapter_.task_vehicle_escort(
                driver, u.vehicle, target,
                mode, speed, style, config_.min_distance_m);
        } else {
            adapter_.task_vehicle_follow(
                driver, u.vehicle, target,
                speed, style, static_cast<int>(config_.min_distance_m));
        }
        // Apply cruise and max cruise speeds after task dispatch so the new task does not overwrite them.
        adapter_.set_drive_cruise_speed(driver, speed);
        adapter_.set_drive_task_max_cruise_speed(driver, config_.max_catchup_speed_mps);

        u.active_drive_kind = kind;
        u.active_drive_target = target;
        u.active_drive_style = style;
        u.active_drive_mode = mode;
        u.last_sent_speed_mps = speed;
        u.last_speed_update_s = now_s;
        u.last_task_refresh_s = now_s;

        if (trace_.enabled()) {
            const float actual_speed = adapter_.get_entity_speed_mps(u.vehicle);
            trace_.record_call(now_s, u.slot_index,
                               use_escort ? "TASK_VEHICLE_ESCORT" : "TASK_VEHICLE_FOLLOW",
                               target.a, speed, style, actual_speed, dist_to_target,
                               use_escort ? "dispatch_escort" : "dispatch_follow");
        }
        return;
    }

    const float speed_delta = std::fabs(speed - u.last_sent_speed_mps);
    if (speed_delta > kSpeedImmediateDeltaMps ||
        (speed_delta > kSpeedMinorDeltaMps && (now_s - u.last_speed_update_s) >= kSpeedUpdateIntervalS)) {
        adapter_.set_drive_cruise_speed(driver, speed);
        adapter_.set_drive_task_max_cruise_speed(driver, config_.max_catchup_speed_mps);
        u.last_sent_speed_mps = speed;
        u.last_speed_update_s = now_s;
        if (trace_.enabled()) {
            const float actual_speed = adapter_.get_entity_speed_mps(u.vehicle);
            trace_.record_call(now_s, u.slot_index, "SET_DRIVE_TASK_CRUISE_SPEED",
                               target.a, speed, style, actual_speed, dist_to_target, "speed_update");
        }
    }
}

void DrivingController::relink_downstream_slots(
    int removed_slot,
    std::vector<ConvoyUnit>& units,
    double now_s) {

    pack_order_.erase(
        std::remove(pack_order_.begin(), pack_order_.end(), removed_slot),
        pack_order_.end());

    const PlayerSnapshot player = adapter_.query_player();
    if (!player.valid || !player.alive) return;
    const int cap = static_cast<int>(units.size());
    for (int i = 0; i < cap; ++i) {
        if (i == removed_slot) continue;
        if (units[i].state == UnitState::Escorting && !units[i].is_holding_stay &&
            units[i].crew[0].valid() && units[i].vehicle.valid()) {
            refresh_vehicle_escort(units[i], player, units, now_s);
        }
    }
}

void DrivingController::tick_escorting(
    ConvoyUnit& u,
    const PlayerSnapshot& player,
    const std::vector<ConvoyUnit>& units,
    const Vec3& unit_pos,
    bool has_threat,
    double dt_s,
    double now_s,
    const TransitionFn& transition) {

    if (has_threat) {
        transition(u, UnitState::CombatInVehicle, now_s);
        return;
    }
    if (!player.in_vehicle) {
        stop_companion_chase(u, now_s);
        transition(u, UnitState::FollowingOnFoot, now_s);
        return;
    }
    if (config_.warp_enabled && u.distance_to_leader_m > config_.warp_distance_m) {
        transition(u, UnitState::CatchupWarp, now_s);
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
    refresh_vehicle_escort(u, player, units, now_s);
    if (trace_.enabled() && u.vehicle.valid()) {
        const EntityRef hb_target = u.active_drive_target.valid() ? u.active_drive_target : player.ped;
        const float hb_dist = (hb_target.valid() && hb_target != player.vehicle && hb_target != player.ped)
            ? distance_3d(adapter_.get_entity_coords(u.vehicle), adapter_.get_entity_coords(hb_target))
            : u.distance_to_leader_m;
        const uint32_t hb_style = (u.active_drive_kind == ActiveDriveKind::CompanionChase)
            ? u.active_drive_style
            : resolve_driving_style();
        trace_.maybe_heartbeat(now_s, u.slot_index, hb_target.a, 0.0f, hb_style,
                               adapter_.get_entity_speed_mps(u.vehicle), hb_dist, "escorting_hb");
    }
}

void DrivingController::tick_chauffeur(
    ConvoyUnit& u,
    const PlayerSnapshot& player,
    const Vec3& unit_pos,
    double now_s,
    const TransitionFn& transition) {

    if (!config_.chauffeur_enabled || !player.in_vehicle) {
        transition(u, player.in_vehicle ? UnitState::Escorting : UnitState::FollowingOnFoot, now_s);
        return;
    }
    if (player.has_waypoint && u.vehicle.valid() && u.crew[0].valid()) {
        const float d = distance_2d(unit_pos, player.waypoint_pos);
        if (d <= config_.chauffeur_arrival_radius_m) {
            adapter_.clear_ped_tasks(u.crew[0]);
            transition(u, UnitState::Escorting, now_s);
            return;
        }
        // Clip B RydeMe waypoint drive: pace_mode 2=normal, 3=hurry (exact enum unconfirmed).
        const int pace_mode = (config_.drive_style_preset == DriveStylePreset::RushedChase) ? 3 : 2;
        const uint32_t style = resolve_driving_style();
        const bool need_dispatch =
            (u.active_drive_kind != ActiveDriveKind::WaypointDrive) ||
            (distance_2d(player.waypoint_pos, u.active_waypoint_dest) > 5.0f) ||
            (u.active_waypoint_pace != pace_mode) ||
            (u.active_drive_style != style);
        if (need_dispatch) {
            adapter_.task_vehicle_drive_waypoint(u.vehicle, pace_mode, player.waypoint_pos, 120.0f, style);
            u.active_drive_kind = ActiveDriveKind::WaypointDrive;
            u.active_waypoint_dest = player.waypoint_pos;
            u.active_waypoint_pace = pace_mode;
            u.active_drive_style = style;
            u.last_task_refresh_s = now_s;
            if (trace_.enabled()) {
                trace_.record_call(now_s, u.slot_index, "_0xB79C24D385DE0363", 0,
                                   120.0f, style, adapter_.get_entity_speed_mps(u.vehicle), d, "chauffeur_waypoint");
            }
        }
        if (trace_.enabled()) {
            trace_.maybe_heartbeat(now_s, u.slot_index, 0, 120.0f, style,
                                   adapter_.get_entity_speed_mps(u.vehicle), d, "chauffeur_hb");
        }
    }
}

void DrivingController::tick_stuck_recovery(
    ConvoyUnit& u,
    double now_s,
    const TransitionFn& transition) {

    ++u.stuck_attempts;
    if (u.crew[0].valid() && u.vehicle.valid()) {
        adapter_.task_vehicle_reverse_nudge(u.crew[0], u.vehicle);
        if (trace_.enabled()) {
            trace_.record_call(now_s, u.slot_index, "TASK_VEHICLE_TEMP_ACTION", 0, 0.0f, 0u,
                               adapter_.get_entity_speed_mps(u.vehicle), u.distance_to_leader_m, "stuck_reverse_nudge");
        }
    }
    if (u.stuck_attempts >= 2 && config_.warp_enabled) {
        u.stuck_attempts = 0;
        transition(u, UnitState::CatchupWarp, now_s);
    } else {
        transition(u, (u.prev_state == UnitState::StuckRecovery) ? UnitState::Escorting : u.prev_state, now_s);
    }
}

void DrivingController::tick_catchup_warp(
    ConvoyUnit& u,
    const PlayerSnapshot& player,
    double now_s,
    const TransitionFn& transition) {

    const Vec3 local_off = compute_formation_offset_rad(
        config_.formation_preset, u.slot_index, clamp_val(config_.escort_vehicle_count, 1, kMaxMenuFleetSlots),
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
    if (trace_.enabled()) {
        const uint64_t target_id = player.vehicle.valid() ? player.vehicle.a : player.ped.a;
        trace_.record_call(now_s, u.slot_index, "CATCHUP_WARP", target_id, 0.0f, 0u,
                           0.0f, u.distance_to_leader_m, "catchup_warp");
    }
    transition(u, player.in_vehicle ? UnitState::Escorting : UnitState::FollowingOnFoot, now_s);
}

} // namespace convoy
