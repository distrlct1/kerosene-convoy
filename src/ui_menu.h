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

    struct SavedCarUiCtx {
        UiMenu* self = nullptr;
        int slot_index = 0;
        int car_index = 0;
        KeroItem item = 0;
    };

    void rebuild_fleet_page();
    void rebuild_saved_slot_page(int slot_index, bool just_deleted = false);
    void sync_saved_fleet_labels();
    void dismiss_all_action();

    static constexpr int kSavedSlots = ConvoyController::kSavedFleetSlots;

    const KeroseneApiV1* api_ = nullptr;
    ConvoyController& controller_;
    OrderInput& orders_;
    KeroMenu fleet_page_ = 0;
    KeroItem fleet_link_ = 0;
    KeroItem fleet_order_item_ = 0;
    KeroMenu saved_fleets_page_ = 0;
    KeroMenu save_as_page_ = 0;
    KeroMenu saved_slot_pages_[kSavedSlots] = {};
    KeroItem saved_slot_links_[kSavedSlots] = {};
    KeroItem save_as_items_[kSavedSlots] = {};
    std::string last_fleet_link_label_;
    int last_fleet_order_idx_ = -1;
    std::deque<SlotUiCtx> slot_ctxs_;
    std::vector<KeroItem> slot_items_;
    std::vector<std::string> last_slot_labels_;
    std::vector<int> last_slot_occupied_;
    SlotUiCtx saved_slot_ctxs_[kSavedSlots] = {};
    bool saved_slot_dirty_[kSavedSlots] = {};
    std::deque<SavedCarUiCtx> saved_car_ctxs_[kSavedSlots];
};

} // namespace convoy
