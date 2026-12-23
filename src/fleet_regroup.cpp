#include "fleet_regroup.h"
#include "convoy_math.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace convoy {

RegroupResult regroup_surviving_units_near(
    INativeAdapter& adapter,
    Diagnostics& diag,
    double now_s,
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

    auto candidates = adapter.find_parked_ambient_vehicles(anchor_hint, kMinPlayerStandoffM, 60.0f, exclude);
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
    adapter.find_safe_ground_near(anchor_hint, 60.0f, anchor_pos, anchor_heading_rad);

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
        if (!u.vehicle.valid() || !adapter.entity_exists(u.vehicle) ||
            adapter.entity_is_dead(u.vehicle) || !adapter.is_vehicle_driveable(u.vehicle)) {
            continue;
        }

        // First try replacing an ambient parked car in the clustered lot.
        bool placed = false;
        while (spot_cursor < clustered_spots.size() && res.skipped_delete_count < kMaxSkippedDeletes) {
            const ParkedSpotCandidate spot = clustered_spots[spot_cursor++];
            if (!adapter.delete_ambient_vehicle(spot.vehicle)) {
                ++res.skipped_delete_count;
                continue;
            }
            adapter.set_entity_coords_heading(u.vehicle, spot.position, spot.heading_rad);
            adapter.set_entity_velocity_zero(u.vehicle);
            adapter.set_vehicle_on_ground(u.vehicle);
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
        if (adapter.get_ground_z_at(candidate, gz)) {
            candidate.z = gz + 0.5f;
        }

        // Teleport in-place to preserve driver, crew, fitted parts, hygiene, and custom_name.
        adapter.set_entity_coords_heading(u.vehicle, candidate, anchor_heading_rad);
        adapter.set_entity_velocity_zero(u.vehicle);
        adapter.set_vehicle_on_ground(u.vehicle);
        placed_positions.push_back(candidate);
        cursor_back_m += spacing_m;
        ++res.fallback_count;
        ++res.moved_count;
    }

    char log_msg[128] = {};
    std::snprintf(log_msg, sizeof(log_msg),
        "Regroup: active=%d found=%d replaced=%d fallback=%d skipped_delete=%d",
        res.total_active_count, res.found_count, res.replaced_count, res.fallback_count, res.skipped_delete_count);
    diag.log(LogLevel::Info, now_s, log_msg);
    return res;
}

} // namespace convoy
