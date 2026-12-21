#pragma once

#include "convoy_brain.h"
#include "native_adapter.h"

struct KeroseneApiV1;
struct KeroHudFrameV1;
typedef uint32_t KeroHud;

namespace convoy {

// Renders 2 of 16 allowed Kerosene Addon API 1.3 HUD widgets (well below 8,192 prims/widget):
// 1. Compact convoy status strip (active vehicles/guards, FSM tag, HP bars)
// 2. Fullscreen world_to_screen escort chevrons/distance tags
class HudWidgets {
public:
    HudWidgets(ConvoyBrain& brain, INativeAdapter& adapter, ConvoyConfig& config);

    void create(const KeroseneApiV1* api);
    void sync_visibility(const KeroseneApiV1* api);
    void destroy(const KeroseneApiV1* api);

private:
    static void __cdecl draw_status_cb(void* user, const KeroHudFrameV1* frame);
    static void __cdecl draw_markers_cb(void* user, const KeroHudFrameV1* frame);
    void draw_status(const KeroHudFrameV1* frame);
    void draw_markers(const KeroHudFrameV1* frame);

    const KeroseneApiV1* api_ = nullptr;
    ConvoyBrain& brain_;
    INativeAdapter& adapter_;
    ConvoyConfig& config_;
    KeroHud hud_status_ = 0;
    KeroHud hud_markers_ = 0;
};

} // namespace convoy
