#include "order_input.h"
#include "kerosene_addon.h"

namespace convoy {

OrderInput::OrderInput(ConvoyBrain& brain, Diagnostics& diag)
    : brain_(brain), diag_(diag) {}

void KEROSENE_CALL OrderInput::on_hotkey_cb(void* user, KeroHotkey hotkey, uint32_t event) {
    if (event != KEROSENE_HOTKEY_DOWN || !user) return;
    static_cast<OrderInput*>(user)->dispatch(hotkey);
}

void OrderInput::dispatch(KeroHotkey hk) {
    clock_s_ += 0.016;
    if (hk == hk_deploy_recall) {
        if (brain_.is_deployed()) brain_.dismiss_all(clock_s_);
        else brain_.deploy_all(clock_s_);
    } else if (hk == hk_cycle_formation) {
        brain_.cycle_formation();
    } else if (hk == hk_cycle_roe) {
        brain_.cycle_roe();
    } else if (hk == hk_order_stay_follow) {
        brain_.order_stay_follow_toggle();
    } else if (hk == hk_order_holster) {
        brain_.order_holster_toggle();
    } else if (hk == hk_order_post) {
        brain_.order_post_at_player();
    } else if (hk == hk_order_takedown) {
        brain_.order_takedown_aimed();
    } else if (hk == hk_emergency_regroup) {
        brain_.emergency_regroup(clock_s_);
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

    diag_.log(LogLevel::Info, 0.0, "Registered Addon API 1.3 convoy hotkeys.");
}

void OrderInput::populate_hotkey_rows(const KeroseneApiV1* api, KeroMenu menu) {
    if (!api || !KEROSENE_API_HAS(api, add_hotkey_row)) return;
    void* c = api->context;
    const KeroHotkey list[] = {
        hk_deploy_recall, hk_cycle_formation, hk_cycle_roe,
        hk_order_stay_follow, hk_order_holster, hk_order_post,
        hk_order_takedown, hk_emergency_regroup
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
        &hk_order_takedown, &hk_emergency_regroup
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
