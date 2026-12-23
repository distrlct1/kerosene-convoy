#pragma once

#include "convoy_types.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace convoy {

class ConvoyBrain;
class SavedFleetStore;

struct FleetSlotView {
    int slot_index = 0;
    UnitState state = UnitState::Unspawned;
    bool has_vehicle = false;
    std::string vehicle_label;
    std::string driver_label;
    DriverStatus driver_status = DriverStatus::None;
};

struct HudUnitView {
    int slot_index = 0;
    UnitState state = UnitState::Unspawned;
    float distance_to_leader_m = 0.0f;
    float health_ratio = 1.0f;
    bool has_world_pos = false;
    Vec3 world_pos;
};

struct HudStateView {
    bool deployed = false;
    int fleet_capacity = kDefaultFleetSlots;
    bool fleet_holding = false;
    FormationPreset formation_preset = FormationPreset::ColumnTrail;
    RoePosture roe_posture = RoePosture::Passive;
    bool status_strip_enabled = true;
    bool world_markers_enabled = true;
    TargetVehicleView target_vehicle;
    std::vector<HudUnitView> units;
};

struct AdoptActionResult {
    AdoptResult result = AdoptResult::NoVehicleInView;
    int slot_index = -1;
    std::string vehicle_label;
};

struct SavedFleetSlotView {
    int slot_index = 0;
    std::string slot_name;
    int car_count = 0;
    bool empty = true;
    std::string preview;
    std::vector<std::string> car_display_labels;
    std::vector<std::string> car_custom_names;
};

// Strict UI-to-domain facade.
// Exposes handle-free read-only snapshots, high-level actions, and config setters.
class ConvoyController {
public:
    using HudVisibilityFn = std::function<void()>;

    ConvoyController(ConvoyBrain& brain, ConvoyConfig& config);
    ~ConvoyController();

    void set_data_dir(const std::string& data_dir);
    void set_hud_visibility_callback(HudVisibilityFn fn);

    // Read-only state snapshots
    const ConvoyConfig& config() const noexcept { return config_; }
    bool is_deployed() const noexcept;
    int fleet_capacity() const noexcept;
    int active_unit_count() const noexcept;
    int active_guard_count() const noexcept;
    FleetSlotView fleet_slot_view(int slot_index) const;
    TargetVehicleView target_vehicle_view(bool include_world_pos = false) const;
    HudStateView hud_state_view(bool include_world_positions) const;

    // High-level user actions
    void deploy();
    bool dismiss_and_reset();
    void emergency_regroup();
    std::string test_regroup_nearby();
    int expand_fleet_slots(int add_count = kFleetExpandStep);
    AdoptActionResult adopt_closest_vehicle();
    bool remove_driver(int slot_index);
    void set_fleet_hold(bool hold);
    bool is_fleet_holding() const noexcept;
    void set_protect_escort_cars(bool enabled);
    bool protect_escort_cars() const noexcept;
    void set_hud_enabled(bool enabled);
    bool hud_enabled() const noexcept;
    FormationPreset cycle_formation();
    RoePosture cycle_roe();
    void order_stay_follow_toggle();
    void order_holster_toggle();
    void order_post_at_player();
    void order_takedown_aimed();
    bool save_active_preset();

    // Saved Fleets (10 fixed slots, handle-free views)
    static constexpr int kSavedFleetSlots = 10;
    SavedFleetSlotView saved_fleet_slot_view(int slot_index) const;
    int last_used_saved_fleet_slot() const noexcept;
    std::string save_current_fleet();
    std::string save_current_fleet_to_slot(int slot_index, const std::string& optional_name = "");
    std::string spawn_saved_fleet_replace(int slot_index);
    std::string spawn_saved_fleet_merge(int slot_index);
    bool rename_saved_fleet(int slot_index, const std::string& name);
    bool rename_saved_car(int slot_index, int car_index, const std::string& name);
    std::string delete_saved_fleet(int slot_index);

    // Config setters
    void set_escort_vehicle_count(int count);
    void set_total_guard_cap(int cap);
    void set_formation_preset(FormationPreset preset);
    void set_on_foot_mode(OnFootMode mode);
    void set_min_distance_m(float value);
    void set_lateral_offset_m(float value);
    void set_dynamic_narrow_collapse(bool enabled);
    void set_ped_sprint_dist_m(float value);
    void set_acquire_car_dist_m(float value);
    void set_warp_enabled(bool enabled);
    void set_warp_distance_m(float value);
    void set_stuck_timeout_s(float value);
    void set_drive_style_preset(DriveStylePreset preset);
    void set_base_cruise_speed_mps(float value);
    void set_max_catchup_speed_mps(float value);
    void set_match_leader_speed(bool enabled);
    void set_trace_driving_calls(bool enabled);
    void set_roe_posture(RoePosture posture);
    void set_weapons_holstered(bool holstered);
    void set_combat_loadout(CombatLoadout loadout);
    void set_disembark_policy(DisembarkPolicy policy);
    void set_all_guards_engage(bool enabled);
    void set_protect_story_leads(bool enabled);
    void set_vehicle_driveby(bool enabled);
    void set_chase_hostile_vehicles(bool enabled);
    void set_accuracy(float value);
    void set_engagement_range_m(float value);
    void set_ped_godmode(bool enabled);
    void set_ped_no_knockoff(bool enabled);
    void set_veh_indestructible(bool enabled);
    void set_veh_auto_repair(bool enabled);
    void set_veh_bulletproof_tires(bool enabled);
    void set_veh_top_speed_mod(float value);
    void set_veh_auto_replace_wrecked(bool enabled);
    void set_hud_status_strip_enabled(bool enabled);
    void set_hud_world_markers_enabled(bool enabled);
    void set_hud_map_blips_enabled(bool enabled);

private:
    ConvoyBrain& brain_;
    ConvoyConfig& config_;
    std::unique_ptr<SavedFleetStore> saved_fleets_;
    std::string data_dir_;
    HudVisibilityFn hud_visibility_cb_;
};

} // namespace convoy
