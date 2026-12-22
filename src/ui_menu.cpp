#include "ui_menu.h"
#include "kerosene_addon.h"
#include "ui_strings.h"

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

UiMenu::UiMenu(ConvoyController& controller, OrderInput& orders)
    : controller_(controller), orders_(orders) {}

void UiMenu::sync_fleet_labels() {
    if (!api_ || !KEROSENE_API_HAS(api_, item_set_label)) return;
    for (int i = 0; i < kMaxEscortSlots; ++i) {
        if (!slot_links_[i]) continue;
        const FleetSlotView v = controller_.fleet_slot_view(i);
        char row[64] = {};
        format_fleet_slot_row(v.has_vehicle, v.vehicle_label, v.driver_label, v.driver_status, row, sizeof(row));
        char label[96] = {};
        std::snprintf(label, sizeof(label), "Slot %d: %s", i + 1, row);
        if (last_slot_labels_[i] != label) {
            last_slot_labels_[i] = label;
            api_->item_set_label(api_->context, slot_links_[i], label);
        }
    }
}

void UiMenu::build(const KeroseneApiV1* api) {
    api_ = api;
    slot_links_.fill(0);
    for (auto& s : last_slot_labels_) s.clear();
    if (!api) return;
    void* c = api->context;
    const ConvoyConfig& cfg = controller_.config();

    auto keep = [&](KeroItem item) {
        if (item && KEROSENE_API_HAS(api, item_set_saved)) {
            api->item_set_saved(c, item, 1);
        }
    };

    const KeroMenu root    = api->menu_create(c, localize("convoy.title"));
    const KeroMenu fleetPg = api->menu_create(c, "Manage Fleet");
    const KeroMenu formPg  = api->menu_create(c, localize("convoy.formation"));
    const KeroMenu drivePg = api->menu_create(c, localize("convoy.driving"));
    const KeroMenu cmbPg   = api->menu_create(c, localize("convoy.combat"));
    const KeroMenu survPg  = api->menu_create(c, localize("convoy.survive"));
    const KeroMenu hudPg   = api->menu_create(c, localize("convoy.hud"));
    const KeroMenu keyPg   = api->menu_create(c, localize("convoy.hotkeys"));

    // ---- Root Page ----
    api->add_action(c, root, localize("convoy.deploy"), "Deploy configured convoy and bodyguard squad.",
        [](void* u) {
            static_cast<UiMenu*>(u)->controller_.deploy();
        }, this);
    api->add_action(c, root, localize("convoy.dismiss"), "Dismiss convoy, release adopted cars, and revert flags.",
        [](void* u) {
            auto* self = static_cast<UiMenu*>(u);
            const bool had_units = self->controller_.dismiss_and_reset();
            if (self->api_ && self->api_->notify) {
                self->api_->notify(self->api_->context, had_units ? "Convoy dismissed." : "No active convoy units.");
            }
        }, this);
    api->add_action(c, root, localize("convoy.regroup"), "Force immediate regroup / warp catch-up.",
        [](void* u) {
            static_cast<UiMenu*>(u)->controller_.emergency_regroup();
        }, this);
    api->add_action(c, root, "Adopt Closest Vehicle", "Add the closest vehicle to you into the convoy.",
        [](void* u) {
            auto* self = static_cast<UiMenu*>(u);
            const AdoptActionResult ar = self->controller_.adopt_closest_vehicle();
            if (!self->api_ || !self->api_->notify) return;
            char msg[96];
            format_adopt_feedback(ar.result, ar.slot_index, ar.vehicle_label, msg, sizeof(msg));
            self->api_->notify(self->api_->context, msg);
        }, this);
    api->add_link(c, root, "Manage Fleet", "View convoy slots and remove drivers (cars stay intact).", fleetPg);

    api->add_info(c, root, "Active Units", "Currently active convoy vehicles / guards.",
        [](void* u, char* out, uint32_t cap) {
            auto* self = static_cast<UiMenu*>(u);
            std::snprintf(out, cap, "%d veh / %d guards", self->controller_.active_unit_count(), self->controller_.active_guard_count());
        }, this);

    keep(api->add_int(c, root, "Escort Vehicles", "Number of escort vehicle slots (1-6).",
        cfg.escort_vehicle_count, 1, kMaxEscortSlots, 1, "%d",
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_escort_vehicle_count(v); }, this));
    keep(api->add_int(c, root, "Total Guard Cap", "Maximum active bodyguards across all slots.",
        cfg.total_guard_cap, 1, kMaxGuardCap, 1, "%d",
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_total_guard_cap(v); }, this));

    api->add_link(c, root, localize("convoy.formation"), "Formation presets, spacing, and catch-up tuning.", formPg);
    api->add_link(c, root, localize("convoy.driving"),   "Speed matching and AI driving presets.", drivePg);
    api->add_link(c, root, localize("convoy.combat"),    "Rules of engagement, story protection, and drive-by.", cmbPg);
    api->add_link(c, root, localize("convoy.survive"),   "Godmode, auto-repair, indestructible, and speed boost.", survPg);
    api->add_link(c, root, localize("convoy.hud"),       "Status strip, world markers, and map blips.", hudPg);
    api->add_link(c, root, localize("convoy.hotkeys"),   "Rebindable keyboard & pad order hotkeys.", keyPg);
    api->add_action(c, root, "Save Active Preset", "Atomically write convoy_presets.ini.",
        [](void* u) {
            auto* self = static_cast<UiMenu*>(u);
            const bool ok = self->controller_.save_active_preset();
            if (self->api_ && self->api_->notify) {
                self->api_->notify(self->api_->context, ok ? "Saved convoy_presets.ini" : "Failed to save convoy_presets.ini");
            }
        }, this);

    // ---- Manage Fleet Page (hot-reload safe: created fresh each build, 1 row per slot) ----
    for (int i = 0; i < kMaxEscortSlots; ++i) {
        slot_ctxs_[i].self = this;
        slot_ctxs_[i].slot_index = i;
        char title[32];
        char initial_label[96];
        std::snprintf(title, sizeof(title), "Slot %d", i + 1);
        std::snprintf(initial_label, sizeof(initial_label), "Slot %d: Empty", i + 1);

        const KeroMenu slotPg = api->menu_create(c, title);
        slot_links_[i] = api->add_link(c, fleetPg, initial_label, "Inspect slot or remove driver (car stays intact).", slotPg);

        api->add_info(c, slotPg, "Slot", "Fleet slot index and state.",
            [](void* u, char* out, uint32_t cap) {
                auto* sc = static_cast<SlotUiCtx*>(u);
                const FleetSlotView v = sc->self->controller_.fleet_slot_view(sc->slot_index);
                std::snprintf(out, cap, "#%d (%s)", sc->slot_index + 1, unit_state_tag(v.state));
            }, &slot_ctxs_[i]);
        api->add_info(c, slotPg, "Vehicle", "Assigned vehicle identifier.",
            [](void* u, char* out, uint32_t cap) {
                auto* sc = static_cast<SlotUiCtx*>(u);
                const FleetSlotView v = sc->self->controller_.fleet_slot_view(sc->slot_index);
                if (!v.has_vehicle) {
                    std::snprintf(out, cap, "Empty");
                    return;
                }
                const std::string lbl = truncate_ui_label(v.vehicle_label.empty() ? "Unknown Veh" : v.vehicle_label, 28);
                std::snprintf(out, cap, "%s", lbl.c_str());
            }, &slot_ctxs_[i]);
        api->add_info(c, slotPg, "Driver", "Assigned driver and live status.",
            [](void* u, char* out, uint32_t cap) {
                auto* sc = static_cast<SlotUiCtx*>(u);
                const FleetSlotView v = sc->self->controller_.fleet_slot_view(sc->slot_index);
                if (v.driver_status == DriverStatus::None) {
                    std::snprintf(out, cap, "None");
                    return;
                }
                const std::string dl = truncate_ui_label(v.driver_label.empty() ? "Driver" : v.driver_label, 18);
                std::snprintf(out, cap, "%s (%s)", dl.c_str(), driver_status_text(v.driver_status));
            }, &slot_ctxs_[i]);
        api->add_action(c, slotPg, "Remove Driver", "Removes addon driver ped only. The car stays intact.",
            [](void* u) {
                auto* sc = static_cast<SlotUiCtx*>(u);
                const bool removed = sc->self->controller_.remove_driver(sc->slot_index);
                if (!sc->self->api_ || !sc->self->api_->notify) return;
                char msg[80];
                if (removed) {
                    std::snprintf(msg, sizeof(msg), "Removed driver from Slot %d (car intact).", sc->slot_index + 1);
                } else {
                    std::snprintf(msg, sizeof(msg), "Slot %d is already empty.", sc->slot_index + 1);
                }
                sc->self->api_->notify(sc->self->api_->context, msg);
            }, &slot_ctxs_[i]);
    }

    // ---- Formation & Catch-Up Page ----
    keep(api->add_list(c, formPg, "Formation Preset", "Relative escort formation around the player.",
        kFormations, 9, static_cast<int>(cfg.formation_preset),
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_formation_preset(static_cast<FormationPreset>(v)); }, this));
    keep(api->add_list(c, formPg, "On-Foot Mode", "Behavior when player exits their vehicle.",
        kOnFootModes, 5, static_cast<int>(cfg.on_foot_mode),
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_on_foot_mode(static_cast<OnFootMode>(v)); }, this));
    keep(api->add_float(c, formPg, "Min Distance", "Target spacing in metres.",
        cfg.min_distance_m, 3.0f, 80.0f, 1.0f, "%.0f m",
        [](void* u, float v) { static_cast<UiMenu*>(u)->controller_.set_min_distance_m(v); }, this));
    keep(api->add_float(c, formPg, "Lateral Offset", "Sideways offset for flank formations.",
        cfg.lateral_offset_m, -15.0f, 15.0f, 0.5f, "%.1f m",
        [](void* u, float v) { static_cast<UiMenu*>(u)->controller_.set_lateral_offset_m(v); }, this));
    keep(api->add_toggle(c, formPg, "Narrow Collapse", "Collapse flanks to column at low speed.",
        cfg.dynamic_narrow_collapse ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_dynamic_narrow_collapse(v != 0); }, this));
    keep(api->add_float(c, formPg, "Ped Sprint Dist", "On-foot sprint threshold (default 8 m).",
        cfg.ped_sprint_dist_m, 3.0f, 30.0f, 1.0f, "%.0f m",
        [](void* u, float v) { static_cast<UiMenu*>(u)->controller_.set_ped_sprint_dist_m(v); }, this));
    keep(api->add_float(c, formPg, "Catch-Up Drive Dist", "Distance before escorts speed up to catch you.",
        cfg.acquire_car_dist_m, 25.0f, 200.0f, 5.0f, "%.0f m",
        [](void* u, float v) { static_cast<UiMenu*>(u)->controller_.set_acquire_car_dist_m(v); }, this));
    keep(api->add_toggle(c, formPg, "Emergency Warp", "Optional rubber-band warp onto dry ground (<= 150 m).",
        cfg.warp_enabled ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_warp_enabled(v != 0); }, this));
    keep(api->add_float(c, formPg, "Warp Distance", "Distance threshold for emergency warp.",
        cfg.warp_distance_m, 100.0f, 1000.0f, 25.0f, "%.0f m",
        [](void* u, float v) { static_cast<UiMenu*>(u)->controller_.set_warp_distance_m(v); }, this));
    keep(api->add_float(c, formPg, "Stuck Timeout", "Seconds stalled before reverse nudge recovery.",
        cfg.stuck_timeout_s, 3.0f, 30.0f, 1.0f, "%.0f s",
        [](void* u, float v) { static_cast<UiMenu*>(u)->controller_.set_stuck_timeout_s(v); }, this));

    // ---- Driving AI Page ----
    keep(api->add_list(c, drivePg, "Driving Style", "AI driving preset for escort drivers.",
        kDriveStyles, 6, static_cast<int>(cfg.drive_style_preset),
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_drive_style_preset(static_cast<DriveStylePreset>(v)); }, this));
    keep(api->add_float(c, drivePg, "Base Cruise Speed", "Base escort cruise speed (m/s).",
        cfg.base_cruise_speed_mps, 5.0f, 90.0f, 1.0f, "%.0f m/s",
        [](void* u, float v) { static_cast<UiMenu*>(u)->controller_.set_base_cruise_speed_mps(v); }, this));
    keep(api->add_float(c, drivePg, "Max Catch-Up Speed", "Catch-up speed ceiling (m/s).",
        cfg.max_catchup_speed_mps, 10.0f, 120.0f, 2.0f, "%.0f m/s",
        [](void* u, float v) { static_cast<UiMenu*>(u)->controller_.set_max_catchup_speed_mps(v); }, this));
    keep(api->add_toggle(c, drivePg, "Match Leader Speed", "Scale escort speed toward player speed.",
        cfg.match_leader_speed ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_match_leader_speed(v != 0); }, this));
    keep(api->add_toggle(c, drivePg, "Driving Call Trace", "Write driving AI calls and 1 Hz heartbeats to convoy_trace.log.",
        cfg.trace_driving_calls ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_trace_driving_calls(v != 0); }, this));

    // ---- Combat & ROE Page ----
    keep(api->add_list(c, cmbPg, "ROE Posture", "Engagement rules for all convoy units.",
        kRoePostures, 4, static_cast<int>(cfg.roe_posture),
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_roe_posture(static_cast<RoePosture>(v)); }, this));
    keep(api->add_list(c, cmbPg, "Disembark Policy", "When crew exit vehicles for combat.",
        kDisembark, 4, static_cast<int>(cfg.disembark_policy),
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_disembark_policy(static_cast<DisembarkPolicy>(v)); }, this));
    keep(api->add_toggle(c, cmbPg, "All Guards Engage", "Every guard joins active combat together.",
        cfg.all_guards_engage ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_all_guards_engage(v != 0); }, this));
    keep(api->add_toggle(c, cmbPg, "Protect Story Leads", "Always protect player, Jason, and Lucia.",
        cfg.protect_story_leads ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_protect_story_leads(v != 0); }, this));
    keep(api->add_toggle(c, cmbPg, "Vehicle Drive-By", "Allow mounted shooting from escort vehicles.",
        cfg.vehicle_driveby ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_vehicle_driveby(v != 0); }, this));
    keep(api->add_toggle(c, cmbPg, "Chase Hostile Vehicles", "Designate slot 0 to pursue fleeing enemy vehicles.",
        cfg.chase_hostile_vehicles ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_chase_hostile_vehicles(v != 0); }, this));
    keep(api->add_float(c, cmbPg, "Accuracy", "Guard shooting accuracy (0-100).",
        cfg.accuracy, 0.0f, 100.0f, 5.0f, "%.0f",
        [](void* u, float v) { static_cast<UiMenu*>(u)->controller_.set_accuracy(v); }, this));
    keep(api->add_float(c, cmbPg, "Engagement Range", "Combat leash radius before regrouping.",
        cfg.engagement_range_m, 10.0f, 150.0f, 5.0f, "%.0f m",
        [](void* u, float v) { static_cast<UiMenu*>(u)->controller_.set_engagement_range_m(v); }, this));

    // ---- Survivability Page ----
    keep(api->add_toggle(c, survPg, "Ped Godmode", "Make convoy guards invincible.",
        cfg.ped_godmode ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_ped_godmode(v != 0); }, this));
    keep(api->add_toggle(c, survPg, "No Knockoff", "Prevent convoy guards from being knocked off vehicles.",
        cfg.ped_no_knockoff ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_ped_no_knockoff(v != 0); }, this));
    keep(api->add_toggle(c, survPg, "Vehicle Indestructible", "Retains parts; cleanly reverted on dismiss/disable.",
        cfg.veh_indestructible ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_veh_indestructible(v != 0); }, this));
    keep(api->add_toggle(c, survPg, "Auto Repair", "Repairs escort vehicles when damaged.",
        cfg.veh_auto_repair ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_veh_auto_repair(v != 0); }, this));
    keep(api->add_toggle(c, survPg, "Bulletproof Tires", "Prevent escort tire bursts.",
        cfg.veh_bulletproof_tires ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_veh_bulletproof_tires(v != 0); }, this));
    keep(api->add_float(c, survPg, "Top Speed Modifier", "Escort top speed scale (always restored to 1.0 on exit).",
        cfg.veh_top_speed_mod, 0.5f, 3.0f, 0.1f, "x%.1f",
        [](void* u, float v) { static_cast<UiMenu*>(u)->controller_.set_veh_top_speed_mod(v); }, this));
    keep(api->add_toggle(c, survPg, "Auto Replace Wrecked", "Respawn convoy slot after crew is lost.",
        cfg.veh_auto_replace_wrecked ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_veh_auto_replace_wrecked(v != 0); }, this));

    // ---- HUD Page ----
    keep(api->add_toggle(c, hudPg, "Status Strip Widget", "Compact top-left escort status & HP bars.",
        cfg.hud_status_strip_enabled ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_hud_status_strip_enabled(v != 0); }, this));
    keep(api->add_toggle(c, hudPg, "World Markers", "On-screen escort chevrons and distance tags.",
        cfg.hud_world_markers_enabled ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_hud_world_markers_enabled(v != 0); }, this));
    keep(api->add_toggle(c, hudPg, "Map Blips", "Track escort vehicles on the map/minimap.",
        cfg.hud_map_blips_enabled ? 1 : 0,
        [](void* u, int32_t v) { static_cast<UiMenu*>(u)->controller_.set_hud_map_blips_enabled(v != 0); }, this));

    // ---- Hotkeys Page ----
    orders_.populate_hotkey_rows(api, keyPg);

    sync_fleet_labels();
}

} // namespace convoy
