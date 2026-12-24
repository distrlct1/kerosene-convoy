#include "convoy_brain.h"
#include "convoy_math.h"

#include <algorithm>
#include <cstdio>

namespace convoy {
namespace {

constexpr double kTaskRefreshIntervalS   = 0.20; // ~5 Hz round-robin per unit (non-driving tasks)
constexpr double kLoadStabilizeDelayS    = 2.0;  // Avoid save-load crash regression
constexpr double kPostFadeSettleDelayS   = 1.5;  // Let GTA VI finish respawn placement after fade-in
constexpr float  kFadeRelocateThresholdM = 50.0f; // Min displacement across fade to treat as Busted/respawn

} // namespace

ConvoyBrain::ConvoyBrain(INativeAdapter& adapter, Diagnostics& diag, ConvoyConfig& config)
    : adapter_(adapter)
    , diag_(diag)
    , config_(config)
    , spawner_(2, 12.0)
    , trace_()
    , driving_(adapter_, config_, trace_)
    , combat_(adapter_, diag_, config_, trace_, driving_)
    , fleet_(adapter_, diag_, config_, spawner_, trace_, driving_) {
    const int initial_slots = std::max(kDefaultFleetSlots, static_cast<int>(config_.slots.size()));
    if (static_cast<int>(config_.slots.size()) < initial_slots) {
        config_.slots.resize(static_cast<size_t>(initial_slots));
    }
    units_.resize(static_cast<size_t>(initial_slots));
    for (int i = 0; i < initial_slots; ++i) {
        units_[i].slot_index = i;
    }
}

void ConvoyBrain::transition(ConvoyUnit& u, UnitState next, double now_s) {
    if (u.state == next) return;
    const UnitState prev = u.state;
    u.prev_state = prev;
    u.state = next;
    u.last_task_refresh_s = now_s - 10.0; // Force immediate task issue on entry
    const bool keep_escort_drive =
        (prev == UnitState::Escorting && next == UnitState::CombatInVehicle) ||
        (prev == UnitState::CombatInVehicle && next == UnitState::Escorting);
    if (!keep_escort_drive) {
        driving_.reset_drive_tracking(u, now_s);
    }
}

void ConvoyBrain::deploy_all(double now_s) {
    fleet_.deploy_all(units_, now_s, [this](ConvoyUnit& u, UnitState next, double t) {
        transition(u, next, t);
    });
}

void ConvoyBrain::dismiss_all(double now_s) {
    player_down_stopped_ = false;
    player_down_had_active_units_ = false;
    respawn_parked_hold_ = false;
    fade_stopped_ = false;
    has_last_valid_player_pos_ = false;
    has_pre_fade_pos_ = false;
    post_fade_settle_after_s_ = 0.0;
    pending_fade_regroup_check_ = false;
    driving_.clear_pack_order();
    driving_.reset_traffic_mood();
    combat_.clear_marked_target();
    fleet_.dismiss_all(units_, now_s, [this](ConvoyUnit& u, UnitState next, double t) {
        transition(u, next, t);
    });
}

void ConvoyBrain::reset_all(double now_s) {
    fleet_holding_ = false;
    player_down_stopped_ = false;
    player_down_had_active_units_ = false;
    respawn_parked_hold_ = false;
    fade_stopped_ = false;
    has_last_valid_player_pos_ = false;
    has_pre_fade_pos_ = false;
    post_fade_settle_after_s_ = 0.0;
    pending_fade_regroup_check_ = false;
    driving_.clear_pack_order();
    driving_.reset_traffic_mood();
    combat_.clear_marked_target();
    fleet_.reset_all(units_, now_s, [this](ConvoyUnit& u, UnitState next, double t) {
        transition(u, next, t);
    });
}

void ConvoyBrain::emergency_regroup(double now_s) {
    respawn_parked_hold_ = false;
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

bool ConvoyBrain::execute_grouped_regroup(
    const PlayerSnapshot& player,
    double now_s,
    FleetManager::RegroupResult* out_result) {

    if (!fleet_.is_deployed() || active_unit_count() <= 0) {
        return false;
    }

    for (auto& u : units_) {
        if (u.state == UnitState::Unspawned || u.state == UnitState::Dismissed || u.state == UnitState::Faulted) {
            continue;
        }
        driving_.stop_companion_chase(u, now_s);
    }
    driving_.clear_pack_order();
    driving_.reset_traffic_mood();

    const FleetManager::RegroupResult r =
        fleet_.regroup_surviving_units_near(units_, player.position, player.heading_rad, 7.5f);
    if (out_result) *out_result = r;

    if (r.moved_count > 0) {
        fleet_holding_ = true;
        for (auto& u : units_) {
            if (u.state == UnitState::Unspawned || u.state == UnitState::Dismissed || u.state == UnitState::Faulted) {
                continue;
            }
            u.is_holding_stay = true;
        }
        respawn_parked_hold_ = true;
    }
    return true;
}

std::string ConvoyBrain::trigger_regroup_now() {
    const PlayerSnapshot player = adapter_.query_player();
    if (!player.valid) {
        return "Player unavailable.";
    }
    FleetManager::RegroupResult r{};
    if (!execute_grouped_regroup(player, last_now_s_, &r)) {
        return "No active fleet cars to regroup.";
    }
    char msg[128] = {};
    std::snprintf(
        msg, sizeof(msg),
        "Test regroup: replaced %d/%d (found %d, fallback %d, skipped %d).",
        r.replaced_count, r.total_active_count, r.found_count, r.fallback_count, r.skipped_delete_count);
    return std::string(msg);
}

int ConvoyBrain::expand_fleet_slots(int add_count) {
    if (add_count <= 0) return fleet_capacity();
    const int cur = static_cast<int>(units_.size());
    const int next = std::min(kMaxMenuFleetSlots, cur + add_count);
    if (next <= cur) return cur;

    config_.slots.resize(static_cast<size_t>(next));
    units_.resize(static_cast<size_t>(next));
    for (int i = cur; i < next; ++i) {
        units_[i].slot_index = i;
        config_.slots[i].crew_count = 2;
    }
    return next;
}

TargetVehicleView ConvoyBrain::inspect_target_vehicle(bool include_world_pos) const {
    return fleet_.inspect_target_vehicle(units_, include_world_pos);
}

AdoptResult ConvoyBrain::adopt_closest_vehicle(double now_s, int* out_slot_index, std::string* out_vehicle_label) {
    return fleet_.adopt_closest_vehicle(units_, now_s, [this](ConvoyUnit& u, UnitState next, double t) {
        transition(u, next, t);
    }, out_slot_index, out_vehicle_label);
}

void ConvoyBrain::set_fleet_hold(bool hold) {
    respawn_parked_hold_ = false;
    fleet_holding_ = hold;
    if (hold) {
        driving_.reset_traffic_mood();
    }
    for (auto& u : units_) {
        if (u.state == UnitState::Unspawned || u.state == UnitState::Faulted) continue;
        u.is_holding_stay = hold;
        if (hold) {
            driving_.stop_companion_chase(u, last_now_s_);
        }
    }
}

void ConvoyBrain::apply_follow_distance() {
    driving_.update_companion_chase_distance(units_);
}

DriverStatus ConvoyBrain::get_driver_status(int slot_index) const {
    return fleet_.get_driver_status(units_, slot_index);
}

bool ConvoyBrain::remove_driver(int slot_index, double now_s) {
    return fleet_.remove_driver(units_, slot_index, now_s, [this](ConvoyUnit& u, UnitState next, double t) {
        transition(u, next, t);
    });
}

bool ConvoyBrain::capture_active_fleet(std::vector<SavedCarRecord>& out_cars) const {
    return fleet_.capture_active_fleet(units_, out_cars);
}

void ConvoyBrain::spawn_saved_fleet(const SavedFleetSlot& slot, bool replace_existing, double now_s) {
    fleet_.spawn_saved_fleet(
        units_, slot, replace_existing, now_s,
        [this](ConvoyUnit& u, UnitState next, double t) {
            transition(u, next, t);
        },
        [this](int add_count) {
            return expand_fleet_slots(add_count);
        });
}

FormationPreset ConvoyBrain::cycle_formation() {
    const int next = (static_cast<int>(config_.formation_preset) + 1) % static_cast<int>(FormationPreset::Count);
    config_.formation_preset = static_cast<FormationPreset>(next);
    return config_.formation_preset;
}

RoePosture ConvoyBrain::cycle_roe() {
    const int next = (static_cast<int>(config_.roe_posture) + 1) % static_cast<int>(RoePosture::Count);
    config_.roe_posture = static_cast<RoePosture>(next);
    return config_.roe_posture;
}

void ConvoyBrain::order_stay_follow_toggle() {
    respawn_parked_hold_ = false;
    combat_.order_stay_follow_toggle(units_);
}

void ConvoyBrain::order_holster_toggle() {
    combat_.order_holster_toggle(units_);
}

void ConvoyBrain::set_weapons_holstered(bool holstered) {
    combat_.set_weapons_holstered(units_, holstered);
}

void ConvoyBrain::rearm_active_crew() {
    fleet_.rearm_active_crew(units_);
}

void ConvoyBrain::order_post_at_player() {
    combat_.order_post_at_player(units_);
}

void ConvoyBrain::order_takedown_aimed() {
    combat_.order_takedown_aimed(units_);
}

void ConvoyBrain::set_notify_callback(NotifyFn fn) {
    fleet_.set_notify_callback(std::move(fn));
}

void ConvoyBrain::sync_live_config() {
    fleet_.sync_live_config(units_);
}

void ConvoyBrain::configure_trace(const std::string& path, bool enabled) {
    trace_.set_path(path);
    trace_.set_enabled(enabled);
}

void ConvoyBrain::set_trace_enabled(bool enabled) {
    trace_.set_enabled(enabled);
}

void ConvoyBrain::on_load_or_respawn(double now_s) {
    last_save_or_load_s_ = now_s;
    stabilized_after_s_ = now_s + kLoadStabilizeDelayS;
    driving_.reset_traffic_mood();
}

bool ConvoyBrain::try_get_unit_marker_pos(int slot_index, Vec3& out_pos) const {
    if (slot_index < 0 || slot_index >= static_cast<int>(units_.size())) return false;
    const ConvoyUnit& u = units_[slot_index];
    if (u.state == UnitState::Unspawned || u.state == UnitState::Spawning || u.state == UnitState::Faulted) {
        return false;
    }
    const EntityRef target = u.vehicle.valid() ? u.vehicle : u.crew[0];
    if (!target.valid() || !adapter_.entity_exists(target)) {
        return false;
    }
    out_pos = adapter_.get_entity_coords(target);
    return true;
}

void ConvoyBrain::tick(double dt_s, double now_s) {
    if (now_s > last_now_s_) last_now_s_ = now_s;
    fleet_.advance_clock(now_s);

    const PlayerSnapshot player = adapter_.query_player();
    const bool fading = adapter_.is_screen_faded_or_switching();

    if (fading) {
        if (!fade_stopped_) {
            fade_stopped_ = true;
            pending_fade_regroup_check_ = true;
            if (has_last_valid_player_pos_) {
                pre_fade_pos_ = last_valid_player_pos_;
                has_pre_fade_pos_ = true;
            } else if (player.valid) {
                pre_fade_pos_ = player.position;
                has_pre_fade_pos_ = true;
            }
            for (auto& u : units_) {
                if (u.state == UnitState::Unspawned || u.state == UnitState::Dismissed || u.state == UnitState::Faulted) {
                    continue;
                }
                driving_.stop_companion_chase(u, now_s);
            }
            driving_.clear_pack_order();
            driving_.reset_traffic_mood();
        }
        if (player.valid && !player.alive && !player_down_stopped_) {
            player_down_had_active_units_ = (active_unit_count() > 0);
            respawn_parked_hold_ = false;
            player_down_stopped_ = true;
        }
        return;
    }

    if (fade_stopped_) {
        fade_stopped_ = false;
        post_fade_settle_after_s_ = now_s + kPostFadeSettleDelayS;
    }

    if (!player.valid || !player.alive) {
        if (!player_down_stopped_) {
            int active_cnt = 0;
            for (auto& u : units_) {
                if (u.state == UnitState::Unspawned || u.state == UnitState::Dismissed || u.state == UnitState::Faulted) {
                    continue;
                }
                ++active_cnt;
                driving_.stop_companion_chase(u, now_s);
            }
            driving_.clear_pack_order();
            driving_.reset_traffic_mood();
            player_down_had_active_units_ = (active_cnt > 0);
            respawn_parked_hold_ = false;
            player_down_stopped_ = true;
        }
        return;
    }

    if (now_s < stabilized_after_s_ || now_s < post_fade_settle_after_s_) return;

    last_valid_player_pos_ = player.position;
    has_last_valid_player_pos_ = true;

    const bool wasted_regroup = player_down_stopped_;
    const bool fade_relocated =
        pending_fade_regroup_check_ && has_pre_fade_pos_ &&
        distance_2d(player.position, pre_fade_pos_) >= kFadeRelocateThresholdM;
    const bool had_active_on_down = player_down_had_active_units_;

    if (player_down_stopped_ || pending_fade_regroup_check_) {
        player_down_stopped_ = false;
        player_down_had_active_units_ = false;
        pending_fade_regroup_check_ = false;
        has_pre_fade_pos_ = false;
    }

    if (wasted_regroup || fade_relocated) {
        const bool should_regroup = fleet_.is_deployed() &&
            (wasted_regroup ? had_active_on_down : (active_unit_count() > 0));
        if (should_regroup) {
            FleetManager::RegroupResult r{};
            if (execute_grouped_regroup(player, now_s, &r) && r.moved_count > 0) {
                char msg[96] = {};
                if (r.moved_count == r.total_active_count) {
                    std::snprintf(msg, sizeof(msg),
                        "Regrouped %d car%s nearby. Drive off to roll (or press Follow).",
                        r.moved_count, r.moved_count == 1 ? "" : "s");
                } else {
                    std::snprintf(msg, sizeof(msg),
                        "Fleet regrouped nearby (%d/%d). Drive off to roll (or press Follow).",
                        r.moved_count, r.total_active_count);
                }
                fleet_.notify_user(msg);
            }
        }
    } else if (respawn_parked_hold_ && player.in_vehicle && player.is_driver && player.speed_mps >= 1.5f) {
        set_fleet_hold(false);
    }

    // 1. Advance async spawn queue (frame-sliced, max 2/frame)
    spawner_.tick(adapter_, now_s, [this, now_s](const SpawnResult& res) {
        fleet_.handle_spawn_result(units_, res, now_s, [this](ConvoyUnit& u, UnitState next, double t) {
            transition(u, next, t);
        });
    });

    fleet_.tick_part_restores();

    if (!fleet_.is_deployed()) return;

    driving_.update_pack_order(player, units_, now_s);
    driving_.update_traffic_mood(player, units_, dt_s, now_s, &diag_);

    // 2. Round-robin tick one active unit per frame to stay well inside 5 ms Kerosene callback budget
    const int cap = static_cast<int>(units_.size());
    if (cap <= 0) return;
    if (rr_cursor_ >= cap) rr_cursor_ = 0;
    for (int attempt = 0; attempt < cap; ++attempt) {
        const int idx = (rr_cursor_ + attempt) % cap;
        ConvoyUnit& u = units_[idx];
        if (u.state == UnitState::Unspawned || u.state == UnitState::Faulted) continue;
        tick_unit(u, player, dt_s, now_s);
        rr_cursor_ = (idx + 1) % cap;
        break;
    }
}

void ConvoyBrain::tick_unit(ConvoyUnit& u, const PlayerSnapshot& player, double dt_s, double now_s) {
    if (u.state == UnitState::Spawning || u.state == UnitState::Dismissed) return;

    // Dead-driver detection: promote surviving passenger or clear so slot respawns/relinks cleanly.
    if (u.crew[0].valid() && (!adapter_.entity_exists(u.crew[0]) || adapter_.entity_is_dead(u.crew[0]))) {
        int surviving_crew = 0;
        int promote_idx = -1;
        for (int k = 1; k < kMaxCrewPerSlot; ++k) {
            if (u.crew[k].valid() && adapter_.entity_exists(u.crew[k]) && !adapter_.entity_is_dead(u.crew[k])) {
                ++surviving_crew;
                if (promote_idx < 0) promote_idx = k;
            }
        }
        char dmsg[96];
        std::snprintf(dmsg, sizeof(dmsg),
                      "Phase5: GUARD_DEAD slot=%d crew=0 surviving_crew=%d",
                      u.slot_index + 1, surviving_crew);
        diag_.log(LogLevel::Info, now_s, dmsg);
        if (promote_idx >= 1) {
            u.crew[0] = u.crew[promote_idx];
            u.crew_armed[0] = u.crew_armed[promote_idx];
            u.crew_on_foot_style[0] = u.crew_on_foot_style[promote_idx];
            u.crew[promote_idx] = EntityRef{};
            u.crew_armed[promote_idx] = false;
            u.crew_on_foot_style[promote_idx] = false;
            const bool can_warp_driver =
                u.vehicle.valid() &&
                adapter_.entity_exists(u.vehicle) &&
                (!player.in_vehicle || player.vehicle != u.vehicle) &&
                adapter_.is_vehicle_seat_free(u.vehicle, adapter_.constants().seat_driver);
            if (can_warp_driver) {
                adapter_.task_warp_into_vehicle(u.crew[0], u.vehicle, adapter_.constants().seat_driver);
                adapter_.give_and_select_weapon(
                    u.crew[0], kWeaponDriverPistolHash, config_.weapons_holstered, u.slot_index + 1, 0);
                adapter_.set_ped_infinite_ammo_clip(u.crew[0], true);
                u.crew_armed[0] = true;
            }
            driving_.reset_drive_tracking(u, now_s);
        } else {
            u.crew[0] = EntityRef{};
            u.crew_armed[0] = false;
            u.crew_on_foot_style[0] = false;
        }
    }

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
                fleet_.cleanup_unit_entities(u);
                transition(u, UnitState::Unspawned, now_s);
                driving_.relink_downstream_slots(u.slot_index, units_, now_s);
                deploy_all(now_s);
            }
        } else if (!u.vehicle_adopted) {
            transition(u, UnitState::Unspawned, now_s);
            driving_.relink_downstream_slots(u.slot_index, units_, now_s);
        }
        return;
    }

    const EntityRef lead_entity = u.vehicle.valid() ? u.vehicle : u.crew[0];
    const Vec3 unit_pos = adapter_.get_entity_coords(lead_entity);
    u.distance_to_leader_m = distance_3d(unit_pos, player.position);
    u.health_ratio = adapter_.get_entity_health_ratio(u.crew[0]);

    // Auto-repair throttled per unit to at most once every 1.5 s.
    if (config_.veh_auto_repair && u.vehicle.valid() && adapter_.entity_exists(u.vehicle) &&
        (now_s - u.last_auto_repair_s) >= 1.5) {
        adapter_.auto_repair_if_damaged(u.vehicle);
        u.last_auto_repair_s = now_s;
    }

    // Hold Stay order
    if (u.is_holding_stay) {
        return;
    }

    // Player riding passenger in an escort car: hold/park car (Phase 6 owns chauffeur driving).
    const bool player_in_unit_car =
        (player.in_vehicle && player.vehicle.valid() && u.vehicle.valid() && player.vehicle == u.vehicle);
    if (player_in_unit_car && !player.is_driver) {
        if (u.active_drive_kind != ActiveDriveKind::None || u.veh_racing_applied) {
            driving_.stop_companion_chase(u, now_s);
        }
        if (!u.passenger_hold_logged) {
            char pmsg[96];
            std::snprintf(pmsg, sizeof(pmsg),
                          "Phase5: PASSENGER_HOLD slot=%d seat_role=passenger",
                          u.slot_index + 1);
            diag_.log(LogLevel::Info, now_s, pmsg);
            u.passenger_hold_logged = true;
        }
        return;
    }
    u.passenger_hold_logged = false;

    // Threat evaluation (respects ROE & story-lead protection)
    const EntityRef active_threat = combat_.evaluate_threat(u, unit_pos, units_, player, now_s);

    auto tr = [this](ConvoyUnit& unit, UnitState next, double t) {
        transition(unit, next, t);
    };

    // Detect displaced driver (player took u.vehicle driver seat or guard exited vehicle) and detach vehicle.
    if (u.state == UnitState::Escorting || u.state == UnitState::CombatInVehicle) {
        const bool player_took_car = player_in_unit_car && player.is_driver;
        const EntityRef drv_veh = u.crew[0].valid() ? adapter_.get_vehicle_ped_is_in(u.crew[0]) : EntityRef{};
        const bool driver_displaced = (u.vehicle.valid() && u.crew[0].valid() && drv_veh != u.vehicle);
        if (player_took_car || driver_displaced) {
            const EntityRef taken_veh = u.vehicle;
            const char* reason = player_took_car ? "player_took_vehicle" : "driver_exited_vehicle";
            char dmsg[96];
            std::snprintf(dmsg, sizeof(dmsg),
                          "Phase5: GUARD_DISPLACED slot=%d crew=0 reason=%s",
                          u.slot_index + 1, reason);
            diag_.log(LogLevel::Info, now_s, dmsg);
            if (player_took_car &&
                u.crew[1].valid() &&
                adapter_.entity_exists(u.crew[1]) &&
                !adapter_.entity_is_dead(u.crew[1]) &&
                adapter_.get_vehicle_ped_is_in(u.crew[1]) == taken_veh) {
                const int max_pass = adapter_.get_vehicle_max_passengers(taken_veh);
                const float veh_spd = adapter_.get_entity_speed_mps(taken_veh);
                std::vector<EntityRef> exclude_fleet;
                for (const auto& other : units_) {
                    for (const auto& p : other.crew) {
                        if (p.valid()) exclude_fleet.push_back(p);
                    }
                }
                if (max_pass >= 0 && max_pass <= 1 && veh_spd < 3.0f &&
                    adapter_.has_nearby_on_foot_duo_partner(taken_veh, player.ped, exclude_fleet, 12.0f)) {
                    adapter_.task_leave_any_vehicle(u.crew[1], 0, 0);
                    char bmsg[96];
                    std::snprintf(bmsg, sizeof(bmsg),
                                  "Phase5: DUO_BAILOUT slot=%d crew=1 max_passengers=%d",
                                  u.slot_index + 1, max_pass);
                    diag_.log(LogLevel::Info, now_s, bmsg);
                }
            }
            if (u.veh_racing_applied && u.vehicle.valid()) {
                adapter_.set_vehicle_is_racing(u.vehicle, false);
                u.veh_racing_applied = false;
            }
            u.vehicle = EntityRef{};
            u.vehicle_adopted = false;
            driving_.reset_drive_tracking(u, now_s);
            driving_.relink_downstream_slots(u.slot_index, units_, now_s);
            transition(u, active_threat.valid() ? UnitState::CombatOnFoot : UnitState::FollowingOnFoot, now_s);
            return;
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

        case UnitState::Escorting:
            driving_.tick_escorting(u, player, units_, unit_pos, active_threat.valid(), dt_s, now_s, tr);
            break;

        case UnitState::FollowingOnFoot: {
            if (active_threat.valid()) {
                transition(u, UnitState::CombatOnFoot, now_s);
                return;
            }
            if (player.in_vehicle && u.vehicle.valid()) {
                transition(u, UnitState::Escorting, now_s);
                return;
            }
            if ((now_s - u.last_task_refresh_s) >= kTaskRefreshIntervalS) {
                combat_.refresh_follow_on_foot(u, player, units_, now_s);
                u.last_task_refresh_s = now_s;
            }
            break;
        }

        case UnitState::Chauffeur:
            driving_.tick_chauffeur(u, player, unit_pos, now_s, tr);
            break;

        case UnitState::HoldingPost:
            combat_.tick_holding_post(u, player, active_threat, now_s, tr);
            break;

        case UnitState::CombatInVehicle:
            combat_.tick_combat_in_vehicle(u, player, units_, active_threat, now_s, tr);
            break;

        case UnitState::CombatOnFoot:
            combat_.tick_combat_on_foot(u, player, active_threat, now_s, tr);
            break;

        case UnitState::StuckRecovery:
            driving_.tick_stuck_recovery(u, now_s, tr);
            break;

        case UnitState::CatchupWarp:
            driving_.tick_catchup_warp(u, player, now_s, tr);
            break;

        default:
            break;
    }
}

int ConvoyBrain::active_unit_count() const noexcept {
    return fleet_.active_unit_count(units_);
}

int ConvoyBrain::active_guard_count() const noexcept {
    return fleet_.active_guard_count(units_);
}

} // namespace convoy
