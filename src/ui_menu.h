#pragma once

#include "convoy_controller.h"
#include "kerosene_addon.h"
#include "order_input.h"

#include <deque>
#include <string>
#include <vector>

struct KeroseneApiV1;

namespace convoy {

// Builds the simplified 2-level Kerosene Addon API 1.3 menu.
class UiMenu {
public:
    UiMenu(ConvoyController& controller, OrderInput& orders);

    void build(const KeroseneApiV1* api);
    void sync_fleet_labels();

private:
    struct SlotUiCtx {
        UiMenu* self = nullptr;
        int slot_index = 0;
    };

    void rebuild_fleet_page();
    void dismiss_all_action();

    const KeroseneApiV1* api_ = nullptr;
    ConvoyController& controller_;
    OrderInput& orders_;
    KeroMenu fleet_page_ = 0;
    KeroItem fleet_link_ = 0;
    KeroItem fleet_order_item_ = 0;
    std::string last_fleet_link_label_;
    int last_fleet_order_idx_ = -1;
    std::deque<SlotUiCtx> slot_ctxs_;
    std::vector<KeroItem> slot_items_;
    std::vector<std::string> last_slot_labels_;
    std::vector<int> last_slot_occupied_;
};

} // namespace convoy
