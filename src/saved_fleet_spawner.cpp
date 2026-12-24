#include "saved_fleet_spawner.h"
#include "convoy_math.h"

#include <algorithm>
#include <cstdio>
#include <vector>

namespace convoy {

SavedFleetSpawner::SavedFleetSpawner(
    INativeAdapter& adapter,
    Diagnostics& diag,
    ConvoyConfig& config,
    SpawnManager& spawner,
    DrivingController& driving)
    : adapter_(adapter)
    , diag_(diag)
    , config_(config)
    , spawner_(spawner)
    , driving_(driving) {}

void SavedFleetSpawner::clear() {
    batch_ = SavedSpawnBatch{};
    batch_car_by_slot_.clear();
    pending_part_restores_.clear();
}

void SavedFleetSpawner::cancel_slot(int slot_index) {
    batch_car_by_slot_.erase(slot_index);
    pending_part_restores_.erase(
        std::remove_if(pending_part_restores_.begin(), pending_part_restores_.end(),
                       [slot_index](const PendingPartRestore& pr) { return pr.slot_index == slot_index; }),
        pending_part_restores_.end());
}

void SavedFleetSpawner::on_vehicle_spawn_succeeded(
    ConvoyUnit& u,
    const SpawnResult& res,
    double now_s,
    const NotifyFn& notify_fn) {

    auto batch_it = batch_car_by_slot_.find(res.slot_index);
    if (batch_it == batch_car_by_slot_.end()) return;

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
    finalize_batch_if_done(now_s, notify_fn);
}

bool SavedFleetSpawner::on_vehicle_spawn_failed(
    ConvoyUnit& u,
    const SpawnResult& res,
    double now_s,
    double log_now_s,
    const TransitionFn& transition,
    const NotifyFn& notify_fn) {

    auto batch_it = batch_car_by_slot_.find(res.slot_index);
    if (batch_it == batch_car_by_slot_.end()) return false;

    if (res.limit_reached) batch_.hit_entity_limit = true;
    batch_car_by_slot_.erase(batch_it);
    ++batch_.resolved;
    spawner_.cancel_slot(res.slot_index);
    u.pending_crew_spawns = 0;
    u.custom_name.clear();
    transition(u, UnitState::Unspawned, now_s);
    finalize_batch_if_done(log_now_s, notify_fn);
    return true;
}

void SavedFleetSpawner::finalize_batch_if_done(double now_s, const NotifyFn& notify_fn) {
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
    diag_.log(LogLevel::Info, now_s, msg);
    if (notify_fn) notify_fn(msg);
    batch_ = SavedSpawnBatch{};
}

bool SavedFleetSpawner::capture_active_fleet(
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

void SavedFleetSpawner::spawn_saved_fleet(
    std::vector<ConvoyUnit>& units,
    const SavedFleetSlot& slot,
    bool replace_existing,
    double now_s,
    bool& deployed,
    const TransitionFn& transition,
    const std::function<int(int)>& expand_slots_fn,
    const std::function<void(int)>& remove_driver_fn,
    const std::function<void(ConvoyUnit&)>& cleanup_unit_fn,
    const std::function<ModelKey(int, int)>& resolve_ped_key_fn,
    const NotifyFn& notify_fn) {

    if (slot.empty()) {
        if (notify_fn) notify_fn("Saved fleet slot is empty.");
        return;
    }

    const PlayerSnapshot player = adapter_.query_player();
    if (!player.valid) {
        diag_.log_rate_limited("saved_spawn_no_player", LogLevel::Warning, now_s, "Cannot spawn saved fleet: no player ped yet.");
        if (notify_fn) notify_fn("Wait until your character is loaded.");
        return;
    }

    if (replace_existing) {
        spawner_.bump_generation_and_cancel_all();
        clear();
        for (int i = 0; i < static_cast<int>(units.size()); ++i) {
            ConvoyUnit& u = units[static_cast<size_t>(i)];
            if (!u.vehicle.valid() && !u.crew[0].valid() && u.pending_crew_spawns == 0) continue;
            if (u.vehicle_adopted) {
                if (remove_driver_fn) remove_driver_fn(i);
            } else {
                transition(u, UnitState::Dismissed, now_s);
                if (cleanup_unit_fn) cleanup_unit_fn(u);
                transition(u, UnitState::Unspawned, now_s);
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

    deployed = true;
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
        const int model_seats = adapter_.get_vehicle_model_seats(car.model_key);
        const int max_seats = (model_seats > 0) ? model_seats : kMaxCrewPerSlot;
        const int crew_to_spawn = std::max(1, std::min({sc.crew_count, max_seats, kMaxCrewPerSlot}));

        u.pending_vehicle_spawn = true;
        u.pending_crew_spawns = crew_to_spawn;

        spawner_.enqueue(slot_idx, -1, SpawnKind::Vehicle, car.model_key, spawn_pos, spawn_heading, now_s);
        for (int k = 0; k < crew_to_spawn; ++k) {
            const ModelKey pkey = resolve_ped_key_fn ? resolve_ped_key_fn(slot_idx, k) : 0;
            const Vec3 ped_pos{spawn_pos.x + 1.5f * float(k + 1), spawn_pos.y, spawn_pos.z};
            spawner_.enqueue(slot_idx, k, SpawnKind::Ped, pkey, ped_pos, spawn_heading, now_s);
        }

        batch_car_by_slot_[slot_idx] = car;
        transition(u, UnitState::Spawning, now_s);
        ++queued_idx;
    }

    finalize_batch_if_done(now_s, notify_fn);
}

void SavedFleetSpawner::tick_part_restores(double now_s) {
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
        diag_.log(LogLevel::Info, now_s, msg);
        pending_part_restores_.erase(pending_part_restores_.begin() + static_cast<ptrdiff_t>(i));
    }
}

} // namespace convoy
