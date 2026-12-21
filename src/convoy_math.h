#pragma once

#include "convoy_types.h"

namespace convoy {

constexpr float kPi    = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

// Wraps an angle in radians to [-pi, +pi].
float normalize_rad(float rad) noexcept;

// Converts degrees <-> radians (only at UI/display boundaries).
inline float deg_to_rad(float deg) noexcept { return deg * (kPi / 180.0f); }
inline float rad_to_deg(float rad) noexcept { return rad * (180.0f / kPi); }

// 3D and horizontal (XY) Euclidean distance.
float distance_3d(const Vec3& a, const Vec3& b) noexcept;
float distance_2d(const Vec3& a, const Vec3& b) noexcept;

// Rotates a local offset (x = right, y = forward, z = up) by heading_rad.
// Per Kerosene/ViceHook GTA VI convention: ahead = (-sin(h), cos(h)), right = (cos(h), sin(h)).
Vec3 rotate_local_to_world_rad(const Vec3& local_offset, float heading_rad) noexcept;

// Returns world position offset from leader given local offset and heading in radians.
Vec3 local_to_world_rad(const Vec3& leader_pos, float leader_heading_rad, const Vec3& local_offset) noexcept;

// Computes local (right, forward, up) formation slot offset for slot_index in [0, slot_count).
// When narrow_collapse is true and leader_speed_mps is low (or road is narrow), flanks collapse to column.
Vec3 compute_formation_offset_rad(
    FormationPreset preset,
    int slot_index,
    int slot_count,
    float min_distance_m,
    float lateral_offset_m,
    bool dynamic_narrow_collapse,
    float leader_speed_mps,
    bool is_narrow_road = false) noexcept;

// Computes dynamic speed-matched cruise target (m/s) so trailing units catch up without brake-checking.
float compute_speed_match_mps(
    float leader_speed_mps,
    float dist_to_slot_m,
    float base_cruise_mps,
    float max_catchup_mps,
    bool match_leader_speed) noexcept;

// Clamps value to [lo, hi].
template <typename T>
inline T clamp_val(T v, T lo, T hi) noexcept {
    return (v < lo) ? lo : (v > hi ? hi : v);
}

} // namespace convoy
