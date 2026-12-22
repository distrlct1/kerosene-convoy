#pragma once

#include "convoy_controller.h"
#include "diagnostics.h"

struct KeroseneApiV1;
typedef uint32_t KeroHotkey;
typedef uint32_t KeroMenu;

namespace convoy {

// Manages Kerosene Addon API 1.3 conflict-free hotkeys for drivers-only fleet control.
// Never hardcodes F4, F5, F6, F7, F9, F10, or End.
class OrderInput {
public:
    OrderInput(ConvoyController& controller, Diagnostics& diag);

    void register_hotkeys(const KeroseneApiV1* api);
    void populate_hotkey_rows(const KeroseneApiV1* api, KeroMenu menu);
    void clear_hotkeys(const KeroseneApiV1* api);

    KeroHotkey hk_adopt_vehicle = 0;
    KeroHotkey hk_order_stay_follow = 0;
    KeroHotkey hk_emergency_regroup = 0;

private:
    static void __cdecl on_hotkey_cb(void* user, KeroHotkey hotkey, uint32_t event);
    void dispatch(KeroHotkey hotkey);

    const KeroseneApiV1* api_ = nullptr;
    ConvoyController& controller_;
    Diagnostics& diag_;
};

} // namespace convoy
