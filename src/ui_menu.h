#pragma once

#include "convoy_controller.h"
#include "kerosene_addon.h"
#include "order_input.h"

#include <array>
#include <string>

struct KeroseneApiV1;

namespace convoy {

// Builds paginated Kerosene Addon API 1.3 menus covering all Section 6 options
// while honoring API 1.3 caps (<= 4,096 rows, <= 128 dropdown items).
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

    const KeroseneApiV1* api_ = nullptr;
    ConvoyController& controller_;
    OrderInput& orders_;
    std::array<SlotUiCtx, kMaxEscortSlots> slot_ctxs_{};
    std::array<KeroItem, kMaxEscortSlots> slot_links_{};
    std::array<std::string, kMaxEscortSlots> last_slot_labels_{};
};

} // namespace convoy
