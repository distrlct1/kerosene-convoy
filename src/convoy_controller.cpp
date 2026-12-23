#include "convoy_controller.h"
#include "convoy_brain.h"
#include "preset_store.h"
#include "saved_fleet_store.h"

#include <cstdio>

namespace convoy {

ConvoyController::ConvoyController(ConvoyBrain& brain, ConvoyConfig& config)
    : brain_(brain)
    , config_(config)
    , saved_fleets_(std::make_unique<SavedFleetStore>()) {}

ConvoyController::~ConvoyController() = default;

void ConvoyController::set_data_dir(const std::string& data_dir) {
    data_dir_ = data_dir;
    if (!data_dir_.empty() && saved_fleets_) {
        saved_fleets_->load_file(data_dir_ + "saved_fleets.ini");
    }
}

void ConvoyController::set_hud_visibility_callback(HudVisibilityFn fn) {
    hud_visibility_cb_ = std::move(fn);
}

bool ConvoyController::is_deployed() const noexcept {
    return brain_.is_deployed();
}

int ConvoyController::fleet_capacity() const noexcept {
    return brain_.fleet_capacity();
}

int ConvoyController::active_unit_count() const noexcept {
    return brain_.active_unit_count();
}

int ConvoyController::active_guard_count() const noexcept {
    return brain_.active_guard_count();
}

FleetSlotView ConvoyController::fleet_slot_view(int slot_index) const {
    FleetSlotView view;
    view.slot_index = slot_index;
    if (slot_index < 0 || slot_index >= brain_.fleet_capacity()) return view;
    const ConvoyUnit& u = brain_.unit(slot_index);
    view.state = u.state;
    view.has_vehicle = u.vehicle.valid();
    view.vehicle_label = u.vehicle_label;
    view.driver_label = u.driver_label;
    view.driver_status = brain_.get_driver_status(slot_index);
    return view;
}

TargetVehicleView ConvoyController::target_vehicle_view(bool include_world_pos) const {
    return brain_.inspect_target_vehicle(include_world_pos);
}

HudStateView ConvoyController::hud_state_view(bool include_world_positions) const {
    HudStateView view;
    const int cap = brain_.fleet_capacity();
    view.deployed = brain_.is_deployed();
    view.fleet_capacity = cap;
    view.fleet_holding = brain_.is_fleet_holding();
    view.formation_preset = config_.formation_preset;
    view.roe_posture = config_.roe_posture;
    view.status_strip_enabled = config_.hud_status_strip_enabled;
    view.world_markers_enabled = config_.hud_world_markers_enabled;
    if (include_world_positions && view.world_markers_enabled) {
        view.target_vehicle = brain_.inspect_target_vehicle(true);
    }

    view.units.resize(static_cast<size_t>(cap));
    for (int i = 0; i < cap; ++i) {
        const ConvoyUnit& u = brain_.unit(i);
        HudUnitView& hv = view.units[i];
        hv.slot_index = i;
        hv.state = u.state;
        hv.distance_to_leader_m = u.distance_to_leader_m;
        hv.health_ratio = u.health_ratio;
        if (include_world_positions && view.deployed) {
            Vec3 pos;
            if (brain_.try_get_unit_marker_pos(i, pos)) {
                hv.has_world_pos = true;
                hv.world_pos = pos;
            }
        }
    }
    return view;
}

void ConvoyController::deploy() {
    brain_.deploy_all(0.0);
}

bool ConvoyController::dismiss_and_reset() {
    const bool had_units = (brain_.active_unit_count() > 0 || brain_.is_deployed());
    brain_.reset_all(0.0);
    return had_units;
}

void ConvoyController::emergency_regroup() {
    brain_.emergency_regroup(0.0);
}

std::string ConvoyController::test_regroup_nearby() {
    const std::string msg = brain_.trigger_regroup_now();
    brain_.notify_user(msg.c_str());
    return msg;
}

int ConvoyController::expand_fleet_slots(int add_count) {
    return brain_.expand_fleet_slots(add_count);
}

AdoptActionResult ConvoyController::adopt_closest_vehicle() {
    AdoptActionResult out;
    int slot = -1;
    out.result = brain_.adopt_closest_vehicle(0.0, &slot, &out.vehicle_label);
    out.slot_index = slot;
    if (out.vehicle_label.empty() && out.result == AdoptResult::Adopted &&
        slot >= 0 && slot < brain_.fleet_capacity()) {
        out.vehicle_label = brain_.unit(slot).vehicle_label;
    }
    return out;
}

bool ConvoyController::remove_driver(int slot_index) {
    return brain_.remove_driver(slot_index, 0.0);
}

void ConvoyController::set_fleet_hold(bool hold) {
    brain_.set_fleet_hold(hold);
}

bool ConvoyController::is_fleet_holding() const noexcept {
    return brain_.is_fleet_holding();
}

void ConvoyController::set_protect_escort_cars(bool enabled) {
    config_.veh_bulletproof_tires = enabled;
    config_.veh_auto_repair = enabled;
    config_.ped_no_knockoff = enabled;
    brain_.sync_live_config();
}

bool ConvoyController::protect_escort_cars() const noexcept {
    return config_.veh_bulletproof_tires || config_.veh_auto_repair || config_.ped_no_knockoff;
}

void ConvoyController::set_hud_enabled(bool enabled) {
    config_.hud_status_strip_enabled = enabled;
    config_.hud_world_markers_enabled = enabled;
    config_.hud_map_blips_enabled = enabled;
    brain_.sync_live_config();
    if (hud_visibility_cb_) hud_visibility_cb_();
}

bool ConvoyController::hud_enabled() const noexcept {
    return config_.hud_status_strip_enabled || config_.hud_world_markers_enabled || config_.hud_map_blips_enabled;
}

FormationPreset ConvoyController::cycle_formation() {
    return brain_.cycle_formation();
}

RoePosture ConvoyController::cycle_roe() {
    return brain_.cycle_roe();
}

void ConvoyController::order_stay_follow_toggle() {
    brain_.order_stay_follow_toggle();
}

void ConvoyController::order_holster_toggle() {
    brain_.order_holster_toggle();
}

void ConvoyController::order_post_at_player() {
    brain_.order_post_at_player();
}

void ConvoyController::order_takedown_aimed() {
    brain_.order_takedown_aimed();
}

bool ConvoyController::save_active_preset() {
    if (data_dir_.empty()) return false;
    NamedPreset p;
    p.id = "active";
    p.config = config_;
    return save_presets_file(data_dir_ + "convoy_presets.ini", {p});
}

SavedFleetSlotView ConvoyController::saved_fleet_slot_view(int slot_index) const {
    SavedFleetSlotView view;
    view.slot_index = slot_index;
    if (!saved_fleets_ || slot_index < 0 || slot_index >= kSavedFleetSlotCount) return view;
    const SavedFleetSlot& sl = saved_fleets_->slot(slot_index);
    view.slot_name = sl.slot_name;
    view.car_count = static_cast<int>(sl.cars.size());
    view.empty = sl.empty();
    view.preview = SavedFleetStore::format_slot_preview(sl);
    view.car_display_labels.reserve(sl.cars.size());
    view.car_custom_names.reserve(sl.cars.size());
    for (const auto& car : sl.cars) {
        view.car_display_labels.push_back(SavedFleetStore::format_car_display(car));
        view.car_custom_names.push_back(car.custom_name);
    }
    return view;
}

int ConvoyController::last_used_saved_fleet_slot() const noexcept {
    return saved_fleets_ ? saved_fleets_->last_used_slot() : -1;
}

std::string ConvoyController::save_current_fleet_to_slot(int slot_index, const std::string& optional_name) {
    if (!saved_fleets_ || slot_index < 0 || slot_index >= kSavedFleetSlotCount) {
        return "Invalid saved fleet slot.";
    }
    std::vector<SavedCarRecord> cars;
    if (!brain_.capture_active_fleet(cars) || cars.empty()) {
        return "No active fleet cars to save.";
    }
    SavedFleetSlot sl;
    const std::string clean_name = SavedFleetStore::sanitize_field(optional_name);
    if (!clean_name.empty()) {
        sl.slot_name = clean_name;
    } else {
        sl.slot_name = saved_fleets_->slot(slot_index).slot_name;
        if (sl.slot_name.empty()) {
            char buf[32] = {};
            std::snprintf(buf, sizeof(buf), "Fleet %d", slot_index + 1);
            sl.slot_name = buf;
        }
    }
    sl.cars = std::move(cars);
    saved_fleets_->set_slot(slot_index, std::move(sl));
    if (!data_dir_.empty()) {
        saved_fleets_->save_file(data_dir_ + "saved_fleets.ini");
    }
    const int count = static_cast<int>(saved_fleets_->slot(slot_index).cars.size());
    char msg[96] = {};
    std::snprintf(msg, sizeof(msg), "Saved %d car%s to Slot %d",
                  count, count == 1 ? "" : "s", slot_index + 1);
    return std::string(msg);
}

std::string ConvoyController::save_current_fleet() {
    if (!saved_fleets_) return "Saved fleets unavailable.";
    std::vector<SavedCarRecord> probe;
    if (!brain_.capture_active_fleet(probe) || probe.empty()) {
        return "No active fleet cars to save.";
    }
    const int target_slot = saved_fleets_->first_empty_slot();
    if (target_slot < 0) {
        return "All 10 slots full. Use Save Current Fleet As... to overwrite.";
    }
    return save_current_fleet_to_slot(target_slot);
}

std::string ConvoyController::spawn_saved_fleet_replace(int slot_index) {
    if (!saved_fleets_ || slot_index < 0 || slot_index >= kSavedFleetSlotCount) {
        return "Invalid saved fleet slot.";
    }
    const SavedFleetSlot& sl = saved_fleets_->slot(slot_index);
    if (sl.empty()) return "Saved fleet slot is empty.";
    saved_fleets_->set_last_used_slot(slot_index);
    if (!data_dir_.empty()) {
        saved_fleets_->save_file(data_dir_ + "saved_fleets.ini");
    }
    brain_.spawn_saved_fleet(sl, true, 0.0);
    return {};
}

std::string ConvoyController::spawn_saved_fleet_merge(int slot_index) {
    if (!saved_fleets_ || slot_index < 0 || slot_index >= kSavedFleetSlotCount) {
        return "Invalid saved fleet slot.";
    }
    const SavedFleetSlot& sl = saved_fleets_->slot(slot_index);
    if (sl.empty()) return "Saved fleet slot is empty.";
    saved_fleets_->set_last_used_slot(slot_index);
    if (!data_dir_.empty()) {
        saved_fleets_->save_file(data_dir_ + "saved_fleets.ini");
    }
    brain_.spawn_saved_fleet(sl, false, 0.0);
    return {};
}

bool ConvoyController::rename_saved_fleet(int slot_index, const std::string& name) {
    if (!saved_fleets_ || !saved_fleets_->rename_slot(slot_index, name)) return false;
    if (!data_dir_.empty()) {
        saved_fleets_->save_file(data_dir_ + "saved_fleets.ini");
    }
    return true;
}

bool ConvoyController::rename_saved_car(int slot_index, int car_index, const std::string& name) {
    if (!saved_fleets_ || !saved_fleets_->rename_car(slot_index, car_index, name)) return false;
    if (!data_dir_.empty()) {
        saved_fleets_->save_file(data_dir_ + "saved_fleets.ini");
    }
    return true;
}

std::string ConvoyController::delete_saved_fleet(int slot_index) {
    if (!saved_fleets_ || slot_index < 0 || slot_index >= kSavedFleetSlotCount) {
        return "Invalid saved fleet slot.";
    }
    char msg[64] = {};
    if (saved_fleets_->slot(slot_index).empty()) {
        std::snprintf(msg, sizeof(msg), "Slot %d is already empty.", slot_index + 1);
        return std::string(msg);
    }
    saved_fleets_->clear_slot(slot_index);
    if (!data_dir_.empty()) {
        saved_fleets_->save_file(data_dir_ + "saved_fleets.ini");
    }
    std::snprintf(msg, sizeof(msg), "Deleted Slot %d", slot_index + 1);
    return std::string(msg);
}

void ConvoyController::set_escort_vehicle_count(int count) { config_.escort_vehicle_count = count; }
void ConvoyController::set_total_guard_cap(int cap) { config_.total_guard_cap = cap; }
void ConvoyController::set_formation_preset(FormationPreset preset) { config_.formation_preset = preset; }
void ConvoyController::set_on_foot_mode(OnFootMode mode) { config_.on_foot_mode = mode; }
void ConvoyController::set_min_distance_m(float value) {
    config_.min_distance_m = value;
    brain_.apply_follow_distance();
}
void ConvoyController::set_lateral_offset_m(float value) { config_.lateral_offset_m = value; }
void ConvoyController::set_dynamic_narrow_collapse(bool enabled) { config_.dynamic_narrow_collapse = enabled; }
void ConvoyController::set_ped_sprint_dist_m(float value) { config_.ped_sprint_dist_m = value; }
void ConvoyController::set_acquire_car_dist_m(float value) { config_.acquire_car_dist_m = value; }
void ConvoyController::set_warp_enabled(bool enabled) { config_.warp_enabled = enabled; }
void ConvoyController::set_warp_distance_m(float value) { config_.warp_distance_m = value; }
void ConvoyController::set_stuck_timeout_s(float value) { config_.stuck_timeout_s = value; }
void ConvoyController::set_drive_style_preset(DriveStylePreset preset) { config_.drive_style_preset = preset; }
void ConvoyController::set_base_cruise_speed_mps(float value) { config_.base_cruise_speed_mps = value; }
void ConvoyController::set_max_catchup_speed_mps(float value) { config_.max_catchup_speed_mps = value; }
void ConvoyController::set_match_leader_speed(bool enabled) { config_.match_leader_speed = enabled; }

void ConvoyController::set_trace_driving_calls(bool enabled) {
    config_.trace_driving_calls = enabled;
    brain_.set_trace_enabled(enabled);
}

void ConvoyController::set_roe_posture(RoePosture posture) { config_.roe_posture = posture; }

void ConvoyController::set_weapons_holstered(bool holstered) {
    brain_.set_weapons_holstered(holstered);
}

void ConvoyController::set_combat_loadout(CombatLoadout loadout) {
    config_.combat_loadout = loadout;
    brain_.rearm_active_crew();
}
void ConvoyController::set_disembark_policy(DisembarkPolicy policy) { config_.disembark_policy = policy; }
void ConvoyController::set_all_guards_engage(bool enabled) { config_.all_guards_engage = enabled; }
void ConvoyController::set_protect_story_leads(bool enabled) { config_.protect_story_leads = enabled; }
void ConvoyController::set_vehicle_driveby(bool enabled) { config_.vehicle_driveby = enabled; }
void ConvoyController::set_chase_hostile_vehicles(bool enabled) { config_.chase_hostile_vehicles = enabled; }

void ConvoyController::set_accuracy(float value) {
    config_.accuracy = value;
    brain_.sync_live_config();
}

void ConvoyController::set_engagement_range_m(float value) { config_.engagement_range_m = value; }

void ConvoyController::set_ped_godmode(bool enabled) {
    config_.ped_godmode = enabled;
    brain_.sync_live_config();
}

void ConvoyController::set_ped_no_knockoff(bool enabled) {
    config_.ped_no_knockoff = enabled;
    brain_.sync_live_config();
}

void ConvoyController::set_veh_indestructible(bool enabled) {
    config_.veh_indestructible = enabled;
    brain_.sync_live_config();
    save_active_preset();
}

void ConvoyController::set_veh_auto_repair(bool enabled) {
    config_.veh_auto_repair = enabled;
    brain_.sync_live_config();
    save_active_preset();
}

void ConvoyController::set_veh_bulletproof_tires(bool enabled) {
    config_.veh_bulletproof_tires = enabled;
    brain_.sync_live_config();
    save_active_preset();
}

void ConvoyController::set_veh_top_speed_mod(float value) {
    config_.veh_top_speed_mod = value;
    brain_.sync_live_config();
}

void ConvoyController::set_veh_auto_replace_wrecked(bool enabled) { config_.veh_auto_replace_wrecked = enabled; }

void ConvoyController::set_hud_status_strip_enabled(bool enabled) {
    config_.hud_status_strip_enabled = enabled;
    if (hud_visibility_cb_) hud_visibility_cb_();
}

void ConvoyController::set_hud_world_markers_enabled(bool enabled) {
    config_.hud_world_markers_enabled = enabled;
    if (hud_visibility_cb_) hud_visibility_cb_();
}

void ConvoyController::set_hud_map_blips_enabled(bool enabled) {
    config_.hud_map_blips_enabled = enabled;
    brain_.sync_live_config();
}

} // namespace convoy
