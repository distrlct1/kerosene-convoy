#include "order_input.h"
#include "kerosene_addon.h"
#include "ui_strings.h"

#include <cstdio>

namespace convoy {

OrderInput::OrderInput(ConvoyController& controller, Diagnostics& diag)
    : controller_(controller), diag_(diag) {}

void KEROSENE_CALL OrderInput::on_hotkey_cb(void* user, KeroHotkey hotkey, uint32_t event) {
    if (event != KEROSENE_HOTKEY_DOWN || !user) return;
    static_cast<OrderInput*>(user)->dispatch(hotkey);
}

void OrderInput::dispatch(KeroHotkey hk) {
    if (hk == hk_deploy_recall) {
        if (controller_.is_deployed()) controller_.dismiss_and_reset();
        else controller_.deploy();
    } else if (hk == hk_cycle_formation) {
        const FormationPreset p = controller_.cycle_formation();
        if (api_ && api_->notify) {
            char msg[64];
            std::snprintf(msg, sizeof(msg), "Formation: %s", to_string(p));
            api_->notify(api_->context, msg);
        }
    } else if (hk == hk_cycle_roe) {
        const RoePosture r = controller_.cycle_roe();
        if (api_ && api_->notify) {
            char msg[64];
            std::snprintf(msg, sizeof(msg), "ROE: %s", to_string(r));
            api_->notify(api_->context, msg);
        }
    } else if (hk == hk_order_stay_follow) {
        controller_.order_stay_follow_toggle();
    } else if (hk == hk_order_holster) {
        controller_.order_holster_toggle();
    } else if (hk == hk_order_post) {
        controller_.order_post_at_player();
    } else if (hk == hk_order_takedown) {
        controller_.order_takedown_aimed();
    } else if (hk == hk_emergency_regroup) {
        controller_.emergency_regroup();
    } else if (hk == hk_adopt_vehicle) {
        const AdoptActionResult ar = controller_.adopt_closest_vehicle();
        if (api_ && api_->notify) {
            char msg[96];
            format_adopt_feedback(ar.result, ar.slot_index, ar.vehicle_label, msg, sizeof(msg));
            api_->notify(api_->context, msg);
        }
    }
}

void OrderInput::register_hotkeys(const KeroseneApiV1* api) {
    api_ = api;
    if (!api || !KEROSENE_API_HAS(api, register_hotkey)) return;
    void* c = api->context;

    auto reg = [&](const char* id, const char* name, const char* desc, uint32_t key, uint32_t flags) -> KeroHotkey {
        KeroHotkeyDescV1 d = {sizeof(d)};
        d.id = id;
        d.name = name;
        d.description = desc;
        d.key = key;
        d.mods = 0;
        d.pad = 0;
        d.flags = flags;
        d.callback = on_hotkey_cb;
        d.user = this;
        return api->register_hotkey(c, &d);
    };

    // Unbound by default where spec calls for user assignment; contextual order analogs start OFF_BY_DEFAULT
    // so they never hijack base game keys until the player enables/rebinds them in Settings > Hotkeys.
    hk_deploy_recall     = reg("deploy_recall",     "Deploy / Recall Convoy", "Deploy saved convoy or dismiss all units.", 0, KEROSENE_HOTKEY_OFF_BY_DEFAULT);
    hk_cycle_formation   = reg("cycle_formation",   "Cycle Formation",        "Cycle active convoy formation preset.",     0, KEROSENE_HOTKEY_OFF_BY_DEFAULT);
    hk_cycle_roe         = reg("cycle_roe",         "Cycle ROE Posture",      "Cycle Passive / Defensive / Aggressive / MarkedOnly.", 0, KEROSENE_HOTKEY_OFF_BY_DEFAULT);
    hk_order_stay_follow = reg("order_stay_follow", "Order: Stay / Follow",   "Toggle hold-position vs follow (T/G analog).", 'G', KEROSENE_HOTKEY_OFF_BY_DEFAULT);
    hk_order_holster     = reg("order_holster",     "Order: Holster / Arm",   "Toggle guard weapon holster/draw (Y analog).", 'Y', KEROSENE_HOTKEY_OFF_BY_DEFAULT);
    hk_order_post        = reg("order_post",        "Order: Guard Post",      "Post guard at player position/heading (H analog).", 'H', KEROSENE_HOTKEY_OFF_BY_DEFAULT);
    hk_order_takedown    = reg("order_takedown",    "Order: Takedown Aimed",  "Controller-safe takedown order (U analog).", 'U', KEROSENE_HOTKEY_OFF_BY_DEFAULT);
    hk_emergency_regroup = reg("emergency_regroup", "Emergency Regroup",      "Force immediate regroup / warp catch-up.", 0, KEROSENE_HOTKEY_OFF_BY_DEFAULT);
    hk_adopt_vehicle     = reg("adopt_vehicle",     "Adopt Closest Vehicle",  "Add the closest vehicle to you into the convoy (default: none).", 0, KEROSENE_HOTKEY_OFF_BY_DEFAULT);

    diag_.log(LogLevel::Info, 0.0, "Registered Addon API 1.3 convoy hotkeys.");
}

void OrderInput::populate_hotkey_rows(const KeroseneApiV1* api, KeroMenu menu) {
    if (!api || !KEROSENE_API_HAS(api, add_hotkey_row)) return;
    void* c = api->context;
    const KeroHotkey list[] = {
        hk_deploy_recall, hk_cycle_formation, hk_cycle_roe,
        hk_order_stay_follow, hk_order_holster, hk_order_post,
        hk_order_takedown, hk_emergency_regroup, hk_adopt_vehicle
    };
    for (KeroHotkey h : list) {
        if (h) api->add_hotkey_row(c, menu, h);
    }
}

void OrderInput::clear_hotkeys(const KeroseneApiV1* api) {
    if (!api || !KEROSENE_API_HAS(api, hotkey_remove)) return;
    void* c = api->context;
    KeroHotkey* list[] = {
        &hk_deploy_recall, &hk_cycle_formation, &hk_cycle_roe,
        &hk_order_stay_follow, &hk_order_holster, &hk_order_post,
        &hk_order_takedown, &hk_emergency_regroup, &hk_adopt_vehicle
    };
    for (KeroHotkey* h : list) {
        if (*h) {
            api->hotkey_remove(c, *h);
            *h = 0;
        }
    }
    api_ = nullptr;
}

} // namespace convoy
