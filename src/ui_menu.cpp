#include "ui_menu.h"
#include "config_store.h"
#include "kerosene_addon.h"

#include <cstdio>

namespace convoy {
namespace {

constexpr const char* kFormations[] = {
    "ColumnTrail", "ColumnLead", "WedgeV", "FlankLeft", "FlankRight",
    "DiamondBox", "ParallelEscort", "FreeFollow", "ParkAndHold"
};
constexpr const char* kOnFootModes[] = {
    "ParkWait", "FollowInVehicle", "DisembarkAndFollow", "ParkAndGuard", "CircleArea"
};
constexpr const char* kDriveStyles[] = {
    "LawfulTraffic", "EscortTactical", "RushedChase", "OffRoadDirect", "StealthFollow", "CustomFlags"
};
constexpr const char* kRoePostures[] = {
    "Passive", "Defensive", "Aggressive", "MarkedOnly"
};
constexpr const char* kDisembark[] = {
    "MountedOnly", "StayNearVehicle", "FullAssault", "NeverLeaveDriver"
};

} // namespace

UiMenu::UiMenu(ConvoyBrain& brain, ConvoyConfig& config, Diagnostics& diag, OrderInput& orders, HudWidgets& hud)
    : brain_(brain), config_(config), diag_(diag), orders_(orders), hud_(hud) {}

void UiMenu::save_presets_now() {
    if (data_dir_.empty()) return;
    NamedPreset p;
    p.id = "active";
    p.config = config_;
    save_presets_file(data_dir_ + "convoy_presets.ini", {p});
}

void UiMenu::build(const KeroseneApiV1* api, const std::string& data_dir) {
    api_ = api;
    data_dir_ = data_dir;
    if (!api) return;
    void* c = api->context;

    auto keep = [&](KeroItem item) {
        if (item && KEROSENE_API_HAS(api, item_set_saved)) {
            api->item_set_saved(c, item, 1);
        }
    };

    const KeroMenu root    = api->menu_create(c, localize("convoy.title"));
    const KeroMenu formPg  = api->menu_create(c, localize("convoy.formation"));
    const KeroMenu drivePg = api->menu_create(c, localize("convoy.driving"));
    const KeroMenu cmbPg   = api->menu_create(c, localize("convoy.combat"));
    const KeroMenu survPg  = api->menu_create(c, localize("convoy.survive"));
    const KeroMenu hudPg   = api->menu_create(c, localize("convoy.hud"));
    const KeroMenu keyPg   = api->menu_create(c, localize("convoy.hotkeys"));
    const KeroMenu dbgPg   = api->menu_create(c, localize("convoy.debug"));

    // ---- Root Page ----
    api->add_action(c, root, localize("convoy.deploy"), "Deploy configured convoy and bodyguard squad.",
        [](void* u) {
            auto* self = static_cast<UiMenu*>(u);
            self->ui_clock_s_ += 0.016;
            self->brain_.deploy_all(self->ui_clock_s_);
        }, this);
    api->add_action(c, root, localize("convoy.dismiss"), "Dismiss all units and cleanly revert flags.",
        [](void* u) {
            auto* self = static_cast<UiMenu*>(u);
            self->ui_clock_s_ += 0.016;
            self->brain_.dismiss_all(self->ui_clock_s_);
        }, this);
    api->add_action(c, root, localize("convoy.regroup"), "Force immediate regroup / warp catch-up.",
        [](void* u) {
            auto* self = static_cast<UiMenu*>(u);
            self->ui_clock_s_ += 0.016;
            self->brain_.emergency_regroup(self->ui_clock_s_);
        }, this);

    api->add_info(c, root, "Active Units", "Currently active convoy vehicles / guards.",
        [](void* u, char* out, uint32_t cap) {
            auto* self = static_cast<UiMenu*>(u);
            std::snprintf(out, cap, "%d veh / %d guards", self->brain_.active_unit_count(), self->brain_.active_guard_count());
        }, this);

    keep(api->add_int(c, root, "Escort Vehicles", "Number of escort vehicle slots (0 = foot squad only).",
        config_.escort_vehicle_count, 0, kMaxEscortSlots, 1, "%d",
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.escort_vehicle_count = v; }, this));
    keep(api->add_int(c, root, "Total Guard Cap", "Maximum active bodyguards across all slots.",
        config_.total_guard_cap, 1, kMaxGuardCap, 1, "%d",
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.total_guard_cap = v; }, this));

    api->add_link(c, root, localize("convoy.formation"), "Formation presets, spacing, and catch-up tuning.", formPg);
    api->add_link(c, root, localize("convoy.driving"),   "Speed matching, style presets, and chauffeur mode.", drivePg);
    api->add_link(c, root, localize("convoy.combat"),    "Rules of engagement, story protection, and drive-by.", cmbPg);
    api->add_link(c, root, localize("convoy.survive"),   "Godmode, auto-repair, indestructible, and speed boost.", survPg);
    api->add_link(c, root, localize("convoy.hud"),       "Status strip, world markers, blips, and radio cues.", hudPg);
    api->add_link(c, root, localize("convoy.hotkeys"),   "Rebindable keyboard & pad order hotkeys.", keyPg);
    api->add_link(c, root, localize("convoy.debug"),     "Raw drivingStyle override and live unit diagnostics.", dbgPg);
    api->add_action(c, root, "Save Active Preset", "Atomically write convoy_presets.ini.",
        [](void* u) {
            auto* self = static_cast<UiMenu*>(u);
            self->save_presets_now();
            if (self->api_) self->api_->notify(self->api_->context, "Saved convoy_presets.ini");
        }, this);

    // ---- Formation & Catch-Up Page ----
    keep(api->add_list(c, formPg, "Formation Preset", "Relative escort formation around the player.",
        kFormations, 9, static_cast<int>(config_.formation_preset),
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.formation_preset = static_cast<FormationPreset>(v); }, this));
    keep(api->add_list(c, formPg, "On-Foot Mode", "Behavior when player exits their vehicle.",
        kOnFootModes, 5, static_cast<int>(config_.on_foot_mode),
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.on_foot_mode = static_cast<OnFootMode>(v); }, this));
    keep(api->add_float(c, formPg, "Min Distance", "Target spacing in metres.",
        config_.min_distance_m, 3.0f, 80.0f, 1.0f, "%.0f m",
        [](void* u, float v) { static_cast<UiMenu*>(u)->config_.min_distance_m = v; }, this));
    keep(api->add_float(c, formPg, "Lateral Offset", "Flank bias rotated in radians.",
        config_.lateral_offset_m, -15.0f, 15.0f, 0.5f, "%.1f m",
        [](void* u, float v) { static_cast<UiMenu*>(u)->config_.lateral_offset_m = v; }, this));
    keep(api->add_toggle(c, formPg, "Narrow Collapse", "Collapse flanks to column at low speed.",
        config_.dynamic_narrow_collapse ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.dynamic_narrow_collapse = (v != 0); }, this));
    keep(api->add_float(c, formPg, "Ped Sprint Dist", "On-foot sprint threshold (default 8 m).",
        config_.ped_sprint_dist_m, 3.0f, 30.0f, 1.0f, "%.0f m",
        [](void* u, float v) { static_cast<UiMenu*>(u)->config_.ped_sprint_dist_m = v; }, this));
    keep(api->add_toggle(c, formPg, "Acquire Catch-Up Car", "Acquire vehicle if player car is full or guards fall far behind.",
        config_.acquire_car_enabled ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.acquire_car_enabled = (v != 0); }, this));
    keep(api->add_float(c, formPg, "Acquire Car Dist", "Distance triggering catch-up drive.",
        config_.acquire_car_dist_m, 25.0f, 200.0f, 5.0f, "%.0f m",
        [](void* u, float v) { static_cast<UiMenu*>(u)->config_.acquire_car_dist_m = v; }, this));
    keep(api->add_toggle(c, formPg, "Emergency Warp", "Optional rubber-band warp onto dry ground (<= 150 m).",
        config_.warp_enabled ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.warp_enabled = (v != 0); }, this));
    keep(api->add_float(c, formPg, "Warp Distance", "Distance threshold for emergency warp.",
        config_.warp_distance_m, 100.0f, 1000.0f, 25.0f, "%.0f m",
        [](void* u, float v) { static_cast<UiMenu*>(u)->config_.warp_distance_m = v; }, this));
    keep(api->add_float(c, formPg, "Stuck Timeout", "Seconds stalled before reverse nudge recovery.",
        config_.stuck_timeout_s, 3.0f, 30.0f, 1.0f, "%.0f s",
        [](void* u, float v) { static_cast<UiMenu*>(u)->config_.stuck_timeout_s = v; }, this));

    // ---- Driving AI Page ----
    keep(api->add_list(c, drivePg, "Driving Style", "AI driving preset (re-verify bits in Phase 1 trace).",
        kDriveStyles, 6, static_cast<int>(config_.drive_style_preset),
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.drive_style_preset = static_cast<DriveStylePreset>(v); }, this));
    keep(api->add_float(c, drivePg, "Base Cruise Speed", "Base escort cruise speed (m/s).",
        config_.base_cruise_speed_mps, 5.0f, 90.0f, 1.0f, "%.0f m/s",
        [](void* u, float v) { static_cast<UiMenu*>(u)->config_.base_cruise_speed_mps = v; }, this));
    keep(api->add_float(c, drivePg, "Max Catch-Up Speed", "Catch-up speed ceiling (m/s).",
        config_.max_catchup_speed_mps, 10.0f, 120.0f, 2.0f, "%.0f m/s",
        [](void* u, float v) { static_cast<UiMenu*>(u)->config_.max_catchup_speed_mps = v; }, this));
    keep(api->add_toggle(c, drivePg, "Match Leader Speed", "Scale escort speed toward player speed.",
        config_.match_leader_speed ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.match_leader_speed = (v != 0); }, this));
    keep(api->add_toggle(c, drivePg, "Chauffeur Mode", "Route player vehicle to GPS waypoint while passenger.",
        config_.chauffeur_enabled ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.chauffeur_enabled = (v != 0); }, this));

    // ---- Combat & ROE Page ----
    keep(api->add_list(c, cmbPg, "ROE Posture", "Engagement rules for all convoy units.",
        kRoePostures, 4, static_cast<int>(config_.roe_posture),
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.roe_posture = static_cast<RoePosture>(v); }, this));
    keep(api->add_list(c, cmbPg, "Disembark Policy", "When crew exit vehicles for combat.",
        kDisembark, 4, static_cast<int>(config_.disembark_policy),
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.disembark_policy = static_cast<DisembarkPolicy>(v); }, this));
    keep(api->add_toggle(c, cmbPg, "All Guards Engage", "Every guard joins active combat together.",
        config_.all_guards_engage ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.all_guards_engage = (v != 0); }, this));
    keep(api->add_toggle(c, cmbPg, "Protect Story Leads", "Always protect player, Jason, and Lucia.",
        config_.protect_story_leads ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.protect_story_leads = (v != 0); }, this));
    keep(api->add_toggle(c, cmbPg, "Target Protected NPCs", "Allow takedown orders on protected ambient NPCs.",
        config_.target_protected_npcs ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.target_protected_npcs = (v != 0); }, this));
    keep(api->add_toggle(c, cmbPg, "Vehicle Drive-By", "Allow mounted shooting from escort vehicles.",
        config_.vehicle_driveby ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.vehicle_driveby = (v != 0); }, this));
    keep(api->add_toggle(c, cmbPg, "Chase Hostile Vehicles", "Designate slot 0 to pursue fleeing enemy vehicles.",
        config_.chase_hostile_vehicles ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.chase_hostile_vehicles = (v != 0); }, this));
    keep(api->add_float(c, cmbPg, "Accuracy", "Guard shooting accuracy (0-100).",
        config_.accuracy, 0.0f, 100.0f, 5.0f, "%.0f",
        [](void* u, float v) { static_cast<UiMenu*>(u)->config_.accuracy = v; }, this));
    keep(api->add_float(c, cmbPg, "Engagement Range", "Combat leash radius before regrouping.",
        config_.engagement_range_m, 10.0f, 150.0f, 5.0f, "%.0f m",
        [](void* u, float v) { static_cast<UiMenu*>(u)->config_.engagement_range_m = v; }, this));

    // ---- Survivability & State Hygiene Page ----
    keep(api->add_toggle(c, survPg, "Ped Godmode", "Make convoy guards invincible.",
        config_.ped_godmode ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.ped_godmode = (v != 0); }, this));
    keep(api->add_toggle(c, survPg, "No Knockoff", "Keep riders mounted via ped.knock_off_vehicle.",
        config_.ped_no_knockoff ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.ped_no_knockoff = (v != 0); }, this));
    keep(api->add_toggle(c, survPg, "Vehicle Indestructible", "Retains parts; cleanly reverted on dismiss/disable.",
        config_.veh_indestructible ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.veh_indestructible = (v != 0); }, this));
    keep(api->add_toggle(c, survPg, "Auto Repair (Damage Only)", "Repairs only when real damage exists (no twitching).",
        config_.veh_auto_repair ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.veh_auto_repair = (v != 0); }, this));
    keep(api->add_toggle(c, survPg, "Bulletproof Tires", "Prevent escort tire bursts.",
        config_.veh_bulletproof_tires ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.veh_bulletproof_tires = (v != 0); }, this));
    keep(api->add_float(c, survPg, "Top Speed Modifier", "Escort top speed scale (always restored to 1.0 on exit).",
        config_.veh_top_speed_mod, 0.5f, 3.0f, 0.1f, "x%.1f",
        [](void* u, float v) { static_cast<UiMenu*>(u)->config_.veh_top_speed_mod = v; }, this));
    keep(api->add_toggle(c, survPg, "Auto Replace Wrecked", "Respawn destroyed escort slots after cooldown.",
        config_.veh_auto_replace_wrecked ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.veh_auto_replace_wrecked = (v != 0); }, this));

    // ---- HUD & Audio Page ----
    keep(api->add_toggle(c, hudPg, "Status Strip Widget", "Compact top-left escort status & HP bars.",
        config_.hud_status_strip_enabled ? 1 : 0,
        [](void* u, int32_t v) {
            auto* self = static_cast<UiMenu*>(u);
            self->config_.hud_status_strip_enabled = (v != 0);
            self->hud_.sync_visibility(self->api_);
        }, this));
    keep(api->add_toggle(c, hudPg, "World Markers", "On-screen escort chevrons and distance tags.",
        config_.hud_world_markers_enabled ? 1 : 0,
        [](void* u, int32_t v) {
            auto* self = static_cast<UiMenu*>(u);
            self->config_.hud_world_markers_enabled = (v != 0);
            self->hud_.sync_visibility(self->api_);
        }, this));
    keep(api->add_toggle(c, hudPg, "Map Blips", "Track escort vehicles on the map/minimap.",
        config_.hud_map_blips_enabled ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.hud_map_blips_enabled = (v != 0); }, this));
    keep(api->add_toggle(c, hudPg, "Radio Cues (Windows)", "Optional WAV/MP3 cues via ViceHook audioPlayAt.",
        config_.audio_radio_cues_enabled ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.audio_radio_cues_enabled = (v != 0); }, this));

    // ---- Hotkeys Page ----
    orders_.populate_hotkey_rows(api, keyPg);

    // ---- Advanced / Debug Page (Phase 1 Live A/B Testing) ----
    keep(api->add_int(c, dbgPg, "Raw Driving Style Int",
        "Non-zero overrides preset drivingStyle for Phase 1 live A/B testing.",
        config_.drive_style_raw_int, 0, 2147483647, 1, "%d",
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->config_.drive_style_raw_int = v; }, this));
    api->add_info(c, dbgPg, "Canceled Spawn Cleanups", "Late-arriving entities deleted cleanly.",
        [](void* u, char* out, uint32_t cap) {
            std::snprintf(out, cap, "%llu", static_cast<unsigned long long>(static_cast<UiMenu*>(u)->brain_.spawn_canceled_cleanups()));
        }, this);
    api->add_info(c, dbgPg, "Diag Log / Suppressed", "Rate-limited diagnostic counts.",
        [](void* u, char* out, uint32_t cap) {
            auto* self = static_cast<UiMenu*>(u);
            std::snprintf(out, cap, "%llu / %llu",
                static_cast<unsigned long long>(self->diag_.total_logged()),
                static_cast<unsigned long long>(self->diag_.total_suppressed()));
        }, this);
    api->add_action(c, dbgPg, localize("convoy.reset_all"), "Dismiss convoy and revert all modified flags/boosts.",
        [](void* u) {
            auto* self = static_cast<UiMenu*>(u);
            self->ui_clock_s_ += 0.016;
            self->brain_.reset_all(self->ui_clock_s_);
        }, this);
}

} // namespace convoy
