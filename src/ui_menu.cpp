#include "ui_menu.h"
#include "kerosene_addon.h"
#include "ui_strings.h"

#include <cstdio>

namespace convoy {
namespace {

constexpr const char* kFleetOrders[] = {"Follow Me", "Hold Position"};
constexpr const char* kDriveStyles[] = {"Normal", "Tactical", "Fast"};
constexpr const char* kRoeLabels[] = {"Passive", "Defensive", "Aggressive", "Marked Only"};
constexpr const char* kLoadoutLabels[] = {
    "Klose K17 (Pistol)",
    "Kozlov KZ-59 (Assault)",
    "Duke 556 (Rifle)",
    "Girardi AZ1200 (Shotgun)",
    "Vom Feuer VF5 (SMG)",
    "Fairview FF-50 (Marksman)",
    "Hillinger M306 (Carbine)",
    "AdB M350 (Heavy MG)",
    "Hauners H-AT (RPG)",
};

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

    for (int i = 0; i < kSavedSlots; ++i) {
        if (saved_slot_dirty_[i]) {
            saved_slot_dirty_[i] = false;
            rebuild_saved_slot_page(i, false);
        }
    }
}

void UiMenu::sync_saved_fleet_labels() {
    if (!api_) return;
    void* c = api_->context;
    const bool has_label = KEROSENE_API_HAS(api_, item_set_label);
    const bool has_desc = KEROSENE_API_HAS(api_, item_set_description);
    const bool has_text = KEROSENE_API_HAS(api_, item_set_text);

    for (int i = 0; i < kSavedSlots; ++i) {
        const SavedFleetSlotView v = controller_.saved_fleet_slot_view(i);
        char label[96] = {};
        char default_name[32] = {};
        std::snprintf(default_name, sizeof(default_name), "Fleet %d", i + 1);
        const char* prefill = v.slot_name.empty() ? default_name : v.slot_name.c_str();
        if (v.empty) {
            std::snprintf(label, sizeof(label), "Slot %d: Empty", i + 1);
        } else {
            const std::string name = truncate_ui_label(v.slot_name.empty() ? "Fleet" : v.slot_name, 20);
            std::snprintf(label, sizeof(label), "Slot %d: %s (%d car%s)",
                          i + 1, name.c_str(), v.car_count, v.car_count == 1 ? "" : "s");
        }
        if (has_label) {
            if (saved_slot_links_[i]) api_->item_set_label(c, saved_slot_links_[i], label);
            if (save_as_items_[i]) api_->item_set_label(c, save_as_items_[i], label);
        }
        if (has_text && save_as_items_[i] && KEROSENE_API_HAS(api_, add_text_input)) {
            api_->item_set_text(c, save_as_items_[i], prefill);
        }
        if (has_desc) {
            if (saved_slot_links_[i]) api_->item_set_description(c, saved_slot_links_[i], v.preview.c_str());
            if (save_as_items_[i]) api_->item_set_description(c, save_as_items_[i], v.preview.c_str());
        }
    }
}

void UiMenu::rebuild_saved_slot_page(int slot_index, bool just_deleted) {
    if (!api_ || slot_index < 0 || slot_index >= kSavedSlots) return;
    KeroMenu page = saved_slot_pages_[slot_index];
    if (!page) return;
    void* c = api_->context;

    if (KEROSENE_API_HAS(api_, menu_clear)) {
        api_->menu_clear(c, page);
    }
    saved_car_ctxs_[slot_index].clear();
    saved_slot_ctxs_[slot_index] = SlotUiCtx{this, slot_index};
    SlotUiCtx* sctx = &saved_slot_ctxs_[slot_index];
    const SavedFleetSlotView v = controller_.saved_fleet_slot_view(slot_index);
    const char* deleted_hint = "Slot deleted. Press Back to return to Saved Fleets.";

    api_->add_action(c, page, "Spawn (Replace Current)",
        just_deleted ? deleted_hint : "Replaces active fleet with this slot. Adopted street cars stay in the world.",
        [](void* u) {
            auto* sc = static_cast<SlotUiCtx*>(u);
            const std::string msg = sc->self->controller_.spawn_saved_fleet_replace(sc->slot_index);
            if (!msg.empty() && sc->self->api_ && sc->self->api_->notify) {
                sc->self->api_->notify(sc->self->api_->context, msg.c_str());
            }
            sc->self->sync_fleet_labels();
        }, sctx);

    api_->add_action(c, page, "Add to Current Fleet",
        just_deleted ? deleted_hint : "Spawns this saved slot alongside your current active fleet.",
        [](void* u) {
            auto* sc = static_cast<SlotUiCtx*>(u);
            const std::string msg = sc->self->controller_.spawn_saved_fleet_merge(sc->slot_index);
            if (!msg.empty() && sc->self->api_ && sc->self->api_->notify) {
                sc->self->api_->notify(sc->self->api_->context, msg.c_str());
            }
            sc->self->sync_fleet_labels();
        }, sctx);

    api_->add_action(c, page, "Overwrite with Current Fleet",
        "Saves your current active cars and mods into this slot.",
        [](void* u) {
            auto* sc = static_cast<SlotUiCtx*>(u);
            const std::string msg = sc->self->controller_.save_current_fleet_to_slot(sc->slot_index);
            if (sc->self->api_ && sc->self->api_->notify) {
                sc->self->api_->notify(sc->self->api_->context, msg.c_str());
            }
            sc->self->sync_saved_fleet_labels();
            sc->self->rebuild_saved_slot_page(sc->slot_index, false);
        }, sctx);

    if (KEROSENE_API_HAS(api_, add_text_input)) {
        api_->add_text_input(c, page, "Rename Fleet",
            "Give this saved fleet slot a custom name.",
            "Fleet name:",
            v.slot_name.c_str(),
            [](void* u, const char* text) {
                auto* sc = static_cast<SlotUiCtx*>(u);
                if (sc->self->controller_.rename_saved_fleet(sc->slot_index, text ? text : "")) {
                    sc->self->sync_saved_fleet_labels();
                }
            }, sctx);
    }

    api_->add_action(c, page, "Delete Fleet",
        "Deletes all saved cars in this slot.",
        [](void* u) {
            auto* sc = static_cast<SlotUiCtx*>(u);
            const std::string msg = sc->self->controller_.delete_saved_fleet(sc->slot_index);
            if (sc->self->api_ && sc->self->api_->notify) {
                sc->self->api_->notify(sc->self->api_->context, msg.c_str());
            }
            sc->self->sync_saved_fleet_labels();
            sc->self->rebuild_saved_slot_page(sc->slot_index, true);
        }, sctx);

    if (KEROSENE_API_HAS(api_, add_header)) {
        api_->add_header(c, page, "Cars (Select to Rename)");
    }

    if (v.empty) {
        api_->add_info(c, page, "(Empty Slot)",
            just_deleted ? deleted_hint : "Save your active fleet into this slot first.",
            [](void*, char* out, uint32_t cap) {
                if (out && cap > 0) std::snprintf(out, cap, "Empty");
            }, nullptr);
        return;
    }

    for (int i = 0; i < v.car_count; ++i) {
        char label[96] = {};
        std::snprintf(label, sizeof(label), "%d. %s", i + 1, v.car_display_labels[static_cast<size_t>(i)].c_str());
        if (KEROSENE_API_HAS(api_, add_text_input)) {
            saved_car_ctxs_[slot_index].push_back(SavedCarUiCtx{this, slot_index, i, 0});
            SavedCarUiCtx* cctx = &saved_car_ctxs_[slot_index].back();
            cctx->item = api_->add_text_input(
                c, page, label,
                "Select to set a custom nickname for this car.",
                "Car nickname:",
                v.car_custom_names[static_cast<size_t>(i)].c_str(),
                [](void* u, const char* text) {
                    auto* cc = static_cast<SavedCarUiCtx*>(u);
                    if (cc->self->controller_.rename_saved_car(cc->slot_index, cc->car_index, text ? text : "")) {
                        const SavedFleetSlotView updated = cc->self->controller_.saved_fleet_slot_view(cc->slot_index);
                        if (cc->car_index >= 0 && cc->car_index < updated.car_count) {
                            char new_label[96] = {};
                            std::snprintf(new_label, sizeof(new_label), "%d. %s",
                                          cc->car_index + 1,
                                          updated.car_display_labels[static_cast<size_t>(cc->car_index)].c_str());
                            if (cc->item && KEROSENE_API_HAS(cc->self->api_, item_set_label)) {
                                cc->self->api_->item_set_label(cc->self->api_->context, cc->item, new_label);
                            }
                            if (cc->item && KEROSENE_API_HAS(cc->self->api_, item_set_text)) {
                                cc->self->api_->item_set_text(
                                    cc->self->api_->context, cc->item,
                                    updated.car_custom_names[static_cast<size_t>(cc->car_index)].c_str());
                            }
                        }
                        cc->self->sync_saved_fleet_labels();
                    }
                }, cctx);
        }
    }
}

void UiMenu::build(const KeroseneApiV1* api) {
    api_ = api;
    fleet_page_ = 0;
    fleet_link_ = 0;
    fleet_order_item_ = 0;
    saved_fleets_page_ = 0;
    save_as_page_ = 0;
    for (int i = 0; i < kSavedSlots; ++i) {
        saved_slot_pages_[i] = 0;
        saved_slot_links_[i] = 0;
        save_as_items_[i] = 0;
        saved_slot_dirty_[i] = false;
        saved_car_ctxs_[i].clear();
    }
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

    // Total static menus: 15 (< KEROSENE_MAX_MENUS = 32).
    const KeroMenu root = api->menu_create(c, localize("convoy.title"));
    fleet_page_         = api->menu_create(c, "Manage Fleet");
    const KeroMenu adv  = api->menu_create(c, localize("convoy.debug"));
    saved_fleets_page_  = api->menu_create(c, "Saved Fleets");
    save_as_page_       = api->menu_create(c, "Save Current Fleet As...");
    for (int i = 0; i < kSavedSlots; ++i) {
        char title[32] = {};
        std::snprintf(title, sizeof(title), "Saved Slot %d", i + 1);
        saved_slot_pages_[i] = api->menu_create(c, title);
    }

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

    api->add_link(c, root, "Saved Fleets",
        "Save, load, rename, or merge up to 10 fleets with 1:1 car mods.", saved_fleets_page_);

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

    // ---- Level 2: Saved Fleets ----
    api->add_action(c, saved_fleets_page_, "Save Current Fleet",
        "Quick-saves active cars and mods to your last used slot (or first empty slot).",
        [](void* u) {
            auto* self = static_cast<UiMenu*>(u);
            const std::string msg = self->controller_.save_current_fleet();
            if (self->api_ && self->api_->notify) {
                self->api_->notify(self->api_->context, msg.c_str());
            }
            const int last = self->controller_.last_used_saved_fleet_slot();
            self->sync_saved_fleet_labels();
            if (last >= 0 && last < kSavedSlots) {
                self->rebuild_saved_slot_page(last);
            }
        }, this);

    api->add_link(c, saved_fleets_page_, "Save Current Fleet As...",
        "Pick which slot (1-10) to save or overwrite.", save_as_page_);

    if (has_headers) api->add_header(c, saved_fleets_page_, "Saved Slots");
    for (int i = 0; i < kSavedSlots; ++i) {
        saved_slot_ctxs_[i] = SlotUiCtx{this, i};
        char label[32] = {};
        std::snprintf(label, sizeof(label), "Slot %d: Empty", i + 1);
        char default_name[32] = {};
        std::snprintf(default_name, sizeof(default_name), "Fleet %d", i + 1);
        saved_slot_links_[i] = api->add_link(c, saved_fleets_page_, label, "Empty slot", saved_slot_pages_[i]);
        if (KEROSENE_API_HAS(api, add_text_input)) {
            save_as_items_[i] = api->add_text_input(
                c, save_as_page_, label, "Empty slot",
                "Fleet name (leave blank to keep default):",
                default_name,
                [](void* u, const char* text) {
                    auto* sc = static_cast<SlotUiCtx*>(u);
                    const std::string msg = sc->self->controller_.save_current_fleet_to_slot(
                        sc->slot_index, text ? text : "");
                    if (sc->self->api_ && sc->self->api_->notify) {
                        sc->self->api_->notify(sc->self->api_->context, msg.c_str());
                    }
                    sc->self->sync_saved_fleet_labels();
                    sc->self->saved_slot_dirty_[sc->slot_index] = true; // Rebuild outside KeroStringFn callback.
                }, &saved_slot_ctxs_[i]);
        } else {
            save_as_items_[i] = api->add_action(
                c, save_as_page_, label, "Empty slot",
                [](void* u) {
                    auto* sc = static_cast<SlotUiCtx*>(u);
                    const std::string msg = sc->self->controller_.save_current_fleet_to_slot(sc->slot_index);
                    if (sc->self->api_ && sc->self->api_->notify) {
                        sc->self->api_->notify(sc->self->api_->context, msg.c_str());
                    }
                    sc->self->sync_saved_fleet_labels();
                    sc->self->rebuild_saved_slot_page(sc->slot_index, false);
                }, &saved_slot_ctxs_[i]);
        }
        rebuild_saved_slot_page(i, false);
    }
    sync_saved_fleet_labels();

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

    if (has_headers) api->add_header(c, adv, "Combat & ROE");

    keep(api->add_list(c, adv, "ROE",
        "When escort guards engage threats (Passive, Defensive, Aggressive, or Marked Only).",
        kRoeLabels, 4, static_cast<int32_t>(cfg.roe_posture),
        [](void* u, int32_t v) {
            if (v >= 0 && v < static_cast<int32_t>(RoePosture::Count)) {
                static_cast<UiMenu*>(u)->controller_.set_roe_posture(static_cast<RoePosture>(v));
            }
        }, this));

    keep(api->add_list(c, adv, "Escort Loadout",
        "Verified weapon given to hired escort guards.",
        kLoadoutLabels, static_cast<int32_t>(CombatLoadout::Count),
        static_cast<int32_t>(cfg.combat_loadout),
        [](void* u, int32_t v) {
            if (v >= 0 && v < static_cast<int32_t>(CombatLoadout::Count)) {
                static_cast<UiMenu*>(u)->controller_.set_combat_loadout(static_cast<CombatLoadout>(v));
            }
        }, this));

    keep(api->add_toggle(c, adv, "Weapons Holstered",
        "Switches escort guards between unarmed holster and their loadout weapon.",
        cfg.weapons_holstered ? 1 : 0,
        [](void* u, int32_t v) {
            static_cast<UiMenu*>(u)->controller_.set_weapons_holstered(v != 0);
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

    api->add_action(c, adv, "Test Parked-Car Swap",
        "Runs the Wasted/Busted regroup right here to test replacing nearby parked cars.",
        [](void* u) {
            static_cast<UiMenu*>(u)->controller_.test_regroup_nearby();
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
