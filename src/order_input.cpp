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
    if (hk == hk_adopt_vehicle) {
        const AdoptActionResult ar = controller_.adopt_closest_vehicle();
        if (api_ && api_->notify) {
            char msg[112];
            format_adopt_feedback(ar.result, ar.slot_index, controller_.fleet_capacity(),
                                  ar.vehicle_label, msg, sizeof(msg));
            api_->notify(api_->context, msg);
        }
    } else if (hk == hk_order_stay_follow) {
        const bool next_hold = !controller_.is_fleet_holding();
        controller_.set_fleet_hold(next_hold);
        if (api_ && api_->notify) {
            api_->notify(api_->context, next_hold ? "Fleet order: Hold Position." : "Fleet order: Follow Me.");
        }
    } else if (hk == hk_emergency_regroup) {
        controller_.emergency_regroup();
        if (api_ && api_->notify) {
            api_->notify(api_->context, "Regrouping fleet...");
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

    hk_adopt_vehicle     = reg("adopt_vehicle",     "Add Target Car to Fleet", "Assign a driver to the targeted unlocked car.", 0, KEROSENE_HOTKEY_OFF_BY_DEFAULT);
    hk_order_stay_follow = reg("order_stay_follow", "Follow Me / Hold Position", "Toggle fleet drivers between following and holding.", 'G', KEROSENE_HOTKEY_OFF_BY_DEFAULT);
    hk_emergency_regroup = reg("emergency_regroup", "Emergency Regroup", "Bring stuck or far-away escort cars back to you.", 0, KEROSENE_HOTKEY_OFF_BY_DEFAULT);

    diag_.log(LogLevel::Info, 0.0, "Registered drivers-only Addon API 1.3 hotkeys.");
}

void OrderInput::populate_hotkey_rows(const KeroseneApiV1* api, KeroMenu menu) {
    if (!api || !KEROSENE_API_HAS(api, add_hotkey_row)) return;
    void* c = api->context;
    const KeroHotkey list[] = {
        hk_adopt_vehicle, hk_order_stay_follow, hk_emergency_regroup
    };
    for (KeroHotkey h : list) {
        if (h) api->add_hotkey_row(c, menu, h);
    }
}

void OrderInput::clear_hotkeys(const KeroseneApiV1* api) {
    if (!api || !KEROSENE_API_HAS(api, hotkey_remove)) return;
    void* c = api->context;
    KeroHotkey* list[] = {
        &hk_adopt_vehicle, &hk_order_stay_follow, &hk_emergency_regroup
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
