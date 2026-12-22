#include "ui_menu.h"
#include "kerosene_addon.h"
#include "ui_strings.h"

#include <cstdio>

namespace convoy {
namespace {

constexpr const char* kFleetOrders[] = {"Follow Me", "Hold Position"};
constexpr const char* kDriveStyles[] = {"Normal", "Tactical", "Fast"};

DriveStylePreset drive_style_from_index(int idx) {
    switch (idx) {
        case 0:  return DriveStylePreset::LawfulTraffic;
        case 2:  return DriveStylePreset::RushedChase;
        case 1:
        default: return DriveStylePreset::EscortTactical;
    }
}

int drive_style_to_index(DriveStylePreset preset) {
    switch (preset) {
        case DriveStylePreset::LawfulTraffic: return 0;
        case DriveStylePreset::RushedChase:   return 2;
        default:                              return 1;
    }
}

} // namespace

UiMenu::UiMenu(ConvoyController& controller, OrderInput& orders)
    : controller_(controller), orders_(orders) {}

void UiMenu::dismiss_all_action() {
    const bool had_units = controller_.dismiss_and_reset();
    if (api_ && api_->notify) {
        api_->notify(api_->context,
            had_units ? "All drivers dismissed. Your cars stay intact."
                      : "No active drivers to dismiss.");
    }
    sync_fleet_labels();
}

void UiMenu::rebuild_fleet_page() {
    if (!api_ || !fleet_page_) return;
    void* c = api_->context;

    if (KEROSENE_API_HAS(api_, menu_clear)) {
        api_->menu_clear(c, fleet_page_);
    }

    const int cap = controller_.fleet_capacity();
    slot_ctxs_.clear();
    slot_items_.assign(static_cast<size_t>(cap), 0);
    last_slot_labels_.assign(static_cast<size_t>(cap), std::string());
    last_slot_occupied_.assign(static_cast<size_t>(cap), -1);

    if (KEROSENE_API_HAS(api_, add_header)) {
        api_->add_header(c, fleet_page_, "Active Fleet (Select a Car to Remove)");
    }

    for (int i = 0; i < cap; ++i) {
        slot_ctxs_.push_back(SlotUiCtx{this, i});
        char label[96] = {};
        std::snprintf(label, sizeof(label), "Slot %d: Empty", i + 1);
        slot_items_[i] = api_->add_action(
            c, fleet_page_, label,
            "Empty fleet slot. Aim at or sit near a car and choose Add Target Car to Fleet.",
            [](void* u) {
                auto* sc = static_cast<SlotUiCtx*>(u);
                const FleetSlotView before = sc->self->controller_.fleet_slot_view(sc->slot_index);
                const bool removed = sc->self->controller_.remove_driver(sc->slot_index);
                if (!sc->self->api_ || !sc->self->api_->notify) return;
                char msg[112] = {};
                if (removed) {
                    const std::string lbl = truncate_ui_label(
                        before.vehicle_label.empty() ? "car" : before.vehicle_label, 24);
                    std::snprintf(msg, sizeof(msg),
                        "Removed driver from Slot %d (%s). Car stays intact.",
                        sc->slot_index + 1, lbl.c_str());
                } else {
                    std::snprintf(msg, sizeof(msg), "Slot %d is empty.", sc->slot_index + 1);
                }
                sc->self->api_->notify(sc->self->api_->context, msg);
                sc->self->sync_fleet_labels();
            },
            &slot_ctxs_.back());
    }

    if (KEROSENE_API_HAS(api_, add_header)) {
        api_->add_header(c, fleet_page_, "Fleet Size & Actions");
    }

    api_->add_action(c, fleet_page_, "Add 5 Slots",
        "Add 5 more fleet slots to this menu.",
        [](void* u) {
            auto* self = static_cast<UiMenu*>(u);
            const int before = self->controller_.fleet_capacity();
            const int after = self->controller_.expand_fleet_slots(kFleetExpandStep);
            if (after > before) {
                self->rebuild_fleet_page();
                self->sync_fleet_labels();
                if (self->api_ && self->api_->notify) {
                    char msg[64] = {};
                    std::snprintf(msg, sizeof(msg), "Added %d slots (%d total).", after - before, after);
                    self->api_->notify(self->api_->context, msg);
                }
            } else if (self->api_ && self->api_->notify) {
                char msg[64] = {};
                std::snprintf(msg, sizeof(msg), "Max menu slots reached (%d).", after);
                self->api_->notify(self->api_->context, msg);
            }
        }, this);

    api_->add_action(c, fleet_page_, "Dismiss All Drivers",
        "Removes all convoy drivers. Your cars stay intact.",
        [](void* u) {
            static_cast<UiMenu*>(u)->dismiss_all_action();
        }, this);
}

void UiMenu::sync_fleet_labels() {
    if (!api_) return;
    const int cap = controller_.fleet_capacity();
    const int active = controller_.active_unit_count();

    if (KEROSENE_API_HAS(api_, item_set_label)) {
        if (fleet_link_) {
            char link_label[64] = {};
            std::snprintf(link_label, sizeof(link_label), "Manage Fleet (%d/%d)", active, cap);
            if (last_fleet_link_label_ != link_label) {
                last_fleet_link_label_ = link_label;
                api_->item_set_label(api_->context, fleet_link_, link_label);
            }
        }

        const int count = (cap < static_cast<int>(slot_items_.size())) ? cap : static_cast<int>(slot_items_.size());
        for (int i = 0; i < count; ++i) {
            if (!slot_items_[i]) continue;
            const FleetSlotView v = controller_.fleet_slot_view(i);
            char row[64] = {};
            format_fleet_slot_row(v.has_vehicle, v.vehicle_label, v.driver_label, v.driver_status, row, sizeof(row));
            char label[96] = {};
            std::snprintf(label, sizeof(label), "Slot %d: %s", i + 1, row);
            if (last_slot_labels_[i] != label) {
                last_slot_labels_[i] = label;
                api_->item_set_label(api_->context, slot_items_[i], label);
            }
            if (KEROSENE_API_HAS(api_, item_set_description) && i < static_cast<int>(last_slot_occupied_.size())) {
                const int occupied = (v.has_vehicle || v.driver_status != DriverStatus::None) ? 1 : 0;
                if (last_slot_occupied_[i] != occupied) {
                    last_slot_occupied_[i] = occupied;
                    api_->item_set_description(
                        api_->context, slot_items_[i],
                        occupied
                            ? "Click to remove this car from your active fleet (dismisses driver; keeps the car in the world)."
                            : "Empty fleet slot. Aim at or sit near a car and choose Add Target Car to Fleet.");
                }
            }
        }
    }

    if (fleet_order_item_ && KEROSENE_API_HAS(api_, item_set_list)) {
        const int order_idx = controller_.is_fleet_holding() ? 1 : 0;
        if (last_fleet_order_idx_ != order_idx) {
            last_fleet_order_idx_ = order_idx;
            api_->item_set_list(api_->context, fleet_order_item_, order_idx);
        }
    }
}

void UiMenu::build(const KeroseneApiV1* api) {
    api_ = api;
    fleet_page_ = 0;
    fleet_link_ = 0;
    fleet_order_item_ = 0;
    last_fleet_link_label_.clear();
    last_fleet_order_idx_ = -1;
    slot_ctxs_.clear();
    slot_items_.clear();
    last_slot_labels_.clear();
    last_slot_occupied_.clear();
    if (!api) return;
    void* c = api->context;
    const ConvoyConfig& cfg = controller_.config();
    const bool has_headers = KEROSENE_API_HAS(api, add_header);

    auto keep = [&](KeroItem item) {
        if (item && KEROSENE_API_HAS(api, item_set_saved)) {
            api->item_set_saved(c, item, 1);
        }
    };

    const KeroMenu root = api->menu_create(c, localize("convoy.title"));
    fleet_page_         = api->menu_create(c, "Manage Fleet");
    const KeroMenu adv  = api->menu_create(c, localize("convoy.debug"));

    // ---- Level 1: Main Menu ----
    if (has_headers) api->add_header(c, root, "Target");

    api->add_info(c, root, "Target Car", "The car that will be assigned next.",
        [](void* u, char* out, uint32_t cap) {
            auto* self = static_cast<UiMenu*>(u);
            format_target_preview(self->controller_.target_vehicle_view(false), out, cap);
        }, this);

    api->add_action(c, root, "Add Target Car to Fleet",
        "Assigns an AI driver to the targeted unlocked car.",
        [](void* u) {
            auto* self = static_cast<UiMenu*>(u);
            const AdoptActionResult ar = self->controller_.adopt_closest_vehicle();
            if (self->api_ && self->api_->notify) {
                char msg[112] = {};
                format_adopt_feedback(ar.result, ar.slot_index, self->controller_.fleet_capacity(),
                                      ar.vehicle_label, msg, sizeof(msg));
                self->api_->notify(self->api_->context, msg);
            }
            self->sync_fleet_labels();
        }, this);

    if (has_headers) api->add_header(c, root, "Fleet Orders");

    fleet_order_item_ = api->add_list(c, root, "Fleet Order",
        "Tell all fleet drivers to follow you or hold position.",
        kFleetOrders, 2, controller_.is_fleet_holding() ? 1 : 0,
        [](void* u, int32_t v) {
            auto* self = static_cast<UiMenu*>(u);
            self->last_fleet_order_idx_ = v;
            self->controller_.set_fleet_hold(v == 1);
        }, this);

    fleet_link_ = api->add_link(c, root, "Manage Fleet",
        "View slots, remove drivers, or add 5 more slots.", fleet_page_);

    api->add_action(c, root, "Dismiss All Drivers",
        "Removes all convoy drivers. Your cars stay intact.",
        [](void* u) {
            static_cast<UiMenu*>(u)->dismiss_all_action();
        }, this);

    if (has_headers) api->add_header(c, root, "Settings");

    api->add_link(c, root, localize("convoy.debug"),
        "Driving style, HUD, hotkeys, and debug tools.", adv);

    // ---- Level 2: Manage Fleet ----
    rebuild_fleet_page();

    // ---- Level 2: Advanced / Debug ----
    keep(api->add_list(c, adv, "Driving Style",
        "How aggressively escort drivers handle traffic.",
        kDriveStyles, 3, drive_style_to_index(cfg.drive_style_preset),
        [](void* u, int32_t v) {
            static_cast<UiMenu*>(u)->controller_.set_drive_style_preset(drive_style_from_index(v));
        }, this));

    api->add_action(c, adv, "Emergency Regroup",
        "Brings stuck or far-away escort cars back to you.",
        [](void* u) {
            auto* self = static_cast<UiMenu*>(u);
            self->controller_.emergency_regroup();
            if (self->api_ && self->api_->notify) {
                self->api_->notify(self->api_->context, "Regrouping fleet...");
            }
        }, this);

    keep(api->add_toggle(c, adv, "Auto-Warp Far Cars",
        "Teleports escort cars closer if they fall far behind.",
        cfg.warp_enabled ? 1 : 0,
        [](void* u, int32_t v) {
            static_cast<UiMenu*>(u)->controller_.set_warp_enabled(v != 0);
        }, this));

    keep(api->add_toggle(c, adv, "Bulletproof Tires",
        "Prevents escort tires from bursting.",
        cfg.veh_bulletproof_tires ? 1 : 0,
        [](void* u, int32_t v) {
            static_cast<UiMenu*>(u)->controller_.set_veh_bulletproof_tires(v != 0);
        }, this));

    keep(api->add_toggle(c, adv, "Auto-Repair",
        "Repairs escort cars when damaged (checks every 1.5 s).",
        cfg.veh_auto_repair ? 1 : 0,
        [](void* u, int32_t v) {
            static_cast<UiMenu*>(u)->controller_.set_veh_auto_repair(v != 0);
        }, this));

    keep(api->add_toggle(c, adv, "Indestructible",
        "Fixes existing dents and makes escort cars invincible.",
        cfg.veh_indestructible ? 1 : 0,
        [](void* u, int32_t v) {
            static_cast<UiMenu*>(u)->controller_.set_veh_indestructible(v != 0);
        }, this));

    keep(api->add_toggle(c, adv, "Show Target & Fleet HUD",
        "Shows target car tag, escort markers, and map blips.",
        controller_.hud_enabled() ? 1 : 0,
        [](void* u, int32_t v) {
            static_cast<UiMenu*>(u)->controller_.set_hud_enabled(v != 0);
        }, this));

    if (has_headers) api->add_header(c, adv, "Hotkeys");
    orders_.populate_hotkey_rows(api, adv);

    if (has_headers) api->add_header(c, adv, "Debug");

    api->add_action(c, adv, "Spawn Default Convoy (Debug)",
        "Debug only: spawns default escort cars near you.",
        [](void* u) {
            auto* self = static_cast<UiMenu*>(u);
            self->controller_.deploy();
            if (self->api_ && self->api_->notify) {
                self->api_->notify(self->api_->context, "Spawning debug convoy...");
            }
            self->sync_fleet_labels();
        }, this);

    keep(api->add_toggle(c, adv, "Driving Trace Log",
        "Writes AI driving debug logs to convoy_trace.log.",
        cfg.trace_driving_calls ? 1 : 0,
        [](void* u, int32_t v) {
            static_cast<UiMenu*>(u)->controller_.set_trace_driving_calls(v != 0);
        }, this));

    api->add_action(c, adv, localize("convoy.reset_all"),
        "Clears all drivers and restores every vehicle flag.",
        [](void* u) {
            auto* self = static_cast<UiMenu*>(u);
            self->controller_.dismiss_and_reset();
            if (self->api_ && self->api_->notify) {
                self->api_->notify(self->api_->context, "All drivers cleared and flags reverted.");
            }
            self->sync_fleet_labels();
        }, this);

    sync_fleet_labels();
}

} // namespace convoy
