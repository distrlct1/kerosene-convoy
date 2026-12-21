#include "convoy_math.h"

#include <cmath>

namespace convoy {

float normalize_rad(float rad) noexcept {
    while (rad > kPi)  rad -= kTwoPi;
    while (rad < -kPi) rad += kTwoPi;
    return rad;
}

float distance_3d(const Vec3& a, const Vec3& b) noexcept {
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

float distance_2d(const Vec3& a, const Vec3& b) noexcept {
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

Vec3 rotate_local_to_world_rad(const Vec3& local_offset, float heading_rad) noexcept {
    const float s = std::sin(heading_rad);
    const float c = std::cos(heading_rad);
    // Right = (cos h, sin h), Forward = (-sin h, cos h)
    Vec3 out;
    out.x = local_offset.x * c - local_offset.y * s;
    out.y = local_offset.x * s + local_offset.y * c;
    out.z = local_offset.z;
    return out;
}

Vec3 local_to_world_rad(const Vec3& leader_pos, float leader_heading_rad, const Vec3& local_offset) noexcept {
    const Vec3 delta = rotate_local_to_world_rad(local_offset, leader_heading_rad);
    return Vec3{leader_pos.x + delta.x, leader_pos.y + delta.y, leader_pos.z + delta.z};
}

Vec3 compute_formation_offset_rad(
    FormationPreset preset,
    int slot_index,
    int slot_count,
    float min_distance_m,
    float lateral_offset_m,
    bool dynamic_narrow_collapse,
    float leader_speed_mps,
    bool is_narrow_road) noexcept {

    const float spacing = clamp_val(min_distance_m, 3.0f, 80.0f);
    const float lat_bias = clamp_val(lateral_offset_m, -15.0f, 15.0f);
    const float lane_w = clamp_val(spacing * 0.65f, 3.5f, 10.0f);

    if (slot_count <= 0 || slot_index < 0) {
        return Vec3{lat_bias, -spacing, 0.0f};
    }

    // Dynamic narrow-road / low-speed collapse to single trail column
    const bool collapse = dynamic_narrow_collapse && (is_narrow_road || leader_speed_mps < 4.0f) &&
        (preset == FormationPreset::WedgeV ||
         preset == FormationPreset::DiamondBox ||
         preset == FormationPreset::ParallelEscort ||
         preset == FormationPreset::FlankLeft ||
         preset == FormationPreset::FlankRight);

    if (collapse) {
        return Vec3{lat_bias, -spacing * float(slot_index + 1), 0.0f};
    }

    const int rank = (slot_index / 2) + 1;
    const float side = (slot_index % 2 == 0) ? -1.0f : 1.0f;

    switch (preset) {
        case FormationPreset::ColumnTrail:
            return Vec3{lat_bias, -spacing * float(slot_index + 1), 0.0f};

        case FormationPreset::ColumnLead:
            return Vec3{lat_bias, spacing * float(slot_index + 1), 0.0f};

        case FormationPreset::WedgeV:
            return Vec3{lat_bias + side * lane_w * float(rank), -spacing * float(rank), 0.0f};

        case FormationPreset::FlankLeft:
            return Vec3{lat_bias - lane_w, -spacing * float(slot_index), 0.0f};

        case FormationPreset::FlankRight:
            return Vec3{lat_bias + lane_w, -spacing * float(slot_index), 0.0f};

        case FormationPreset::DiamondBox:
            if (slot_index == 0) return Vec3{lat_bias,  spacing, 0.0f};          // Point lead
            if (slot_index == 1) return Vec3{lat_bias, -spacing, 0.0f};          // Tail guard
            if (slot_index == 2) return Vec3{lat_bias - lane_w, 0.0f, 0.0f};     // Left flank
            if (slot_index == 3) return Vec3{lat_bias + lane_w, 0.0f, 0.0f};     // Right flank
            return Vec3{lat_bias + side * lane_w, -spacing * float(rank), 0.0f}; // Rear box wings

        case FormationPreset::ParallelEscort:
            return Vec3{lat_bias + side * lane_w, -spacing * float(slot_index / 2), 0.0f};

        case FormationPreset::FreeFollow:
            return Vec3{lat_bias + side * (lane_w * 0.5f), -spacing * float(slot_index + 1), 0.0f};

        case FormationPreset::ParkAndHold:
            return Vec3{lat_bias + side * lane_w * float(rank), -spacing * float(rank), 0.0f};

        default:
            return Vec3{lat_bias, -spacing * float(slot_index + 1), 0.0f};
    }
}

float compute_speed_match_mps(
    float leader_speed_mps,
    float dist_to_slot_m,
    float base_cruise_mps,
    float max_catchup_mps,
    bool match_leader_speed) noexcept {

    const float base = clamp_val(base_cruise_mps, 5.0f, 90.0f);
    const float cap  = clamp_val(max_catchup_mps, base, 120.0f);

    if (!match_leader_speed) {
        return base;
    }

    const float lead = (leader_speed_mps > 0.0f) ? leader_speed_mps : 0.0f;
    // Smooth proportional catch-up ramp: hold leader pace in band, add margin when lagging.
    if (dist_to_slot_m <= 6.0f) {
        return clamp_val(lead, 5.0f, cap);
    }
    const float catchup_bonus = clamp_val((dist_to_slot_m - 6.0f) * 0.45f, 0.0f, cap - lead);
    return clamp_val(lead + catchup_bonus, base * 0.5f, cap);
}

} // namespace convoy
