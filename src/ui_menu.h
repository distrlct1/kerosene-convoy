#pragma once

#include "convoy_brain.h"
#include "hud_widgets.h"
#include "order_input.h"

struct KeroseneApiV1;

namespace convoy {

// Builds paginated Kerosene Addon API 1.3 menus covering all Section 6 options
// while honoring API 1.3 caps (<= 4,096 rows, <= 128 dropdown items).
class UiMenu {
public:
    UiMenu(ConvoyBrain& brain, ConvoyConfig& config, Diagnostics& diag, OrderInput& orders, HudWidgets& hud);

    void build(const KeroseneApiV1* api, const std::string& data_dir);

private:
    void save_presets_now();

    const KeroseneApiV1* api_ = nullptr;
    ConvoyBrain& brain_;
    ConvoyConfig& config_;
    Diagnostics& diag_;
    OrderInput& orders_;
    HudWidgets& hud_;
    std::string data_dir_;
    double ui_clock_s_ = 0.0;
};

} // namespace convoy
