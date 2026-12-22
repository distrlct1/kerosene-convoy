#include "hud_widgets.h"
#include "kerosene_addon.h"
#include "ui_strings.h"

#include <cstdio>

namespace convoy {

HudWidgets::HudWidgets(ConvoyController& controller)
    : controller_(controller) {}

void KEROSENE_CALL HudWidgets::draw_status_cb(void* user, const KeroHudFrameV1* frame) {
    if (user && frame) static_cast<HudWidgets*>(user)->draw_status(frame);
}

void KEROSENE_CALL HudWidgets::draw_markers_cb(void* user, const KeroHudFrameV1* frame) {
    if (user && frame) static_cast<HudWidgets*>(user)->draw_markers(frame);
}

void HudWidgets::create(const KeroseneApiV1* api) {
    api_ = api;
    if (!api || !KEROSENE_API_HAS(api, hud_create)) return;
    void* c = api->context;

    KeroHudDescV1 strip = {sizeof(strip)};
    strip.id = "convoy_status";
    strip.name = "Convoy Status Strip";
    strip.description = "Active escort units, FSM states, and health bars.";
    strip.width = 280.0f;
    strip.height = 148.0f;
    strip.anchor = KEROSENE_ANCHOR_TOP_LEFT;
    strip.x = 24.0f;
    strip.y = 24.0f;
    strip.scale = 1.0f;
    strip.redraw_hz = 10.0f;
    strip.flags = KEROSENE_HUD_HIDE_IN_MENU;
    strip.draw = draw_status_cb;
    strip.user = this;
    hud_status_ = api->hud_create(c, &strip);

    KeroHudDescV1 markers = {sizeof(markers)};
    markers.id = "convoy_markers";
    markers.name = "Convoy World Markers";
    markers.description = "On-screen escort chevrons and distance tags.";
    markers.width = 1920.0f;
    markers.height = 1080.0f;
    markers.anchor = KEROSENE_ANCHOR_TOP_LEFT;
    markers.redraw_hz = 30.0f;
    markers.flags = KEROSENE_HUD_FULLSCREEN | KEROSENE_HUD_HIDE_IN_MENU;
    markers.draw = draw_markers_cb;
    markers.user = this;
    hud_markers_ = api->hud_create(c, &markers);

    sync_visibility(api);
}

void HudWidgets::sync_visibility(const KeroseneApiV1* api) {
    if (!api || !KEROSENE_API_HAS(api, hud_set_visible)) return;
    const ConvoyConfig& cfg = controller_.config();
    if (hud_status_)  api->hud_set_visible(api->context, hud_status_,  cfg.hud_status_strip_enabled ? 1 : 0);
    if (hud_markers_) api->hud_set_visible(api->context, hud_markers_, cfg.hud_world_markers_enabled ? 1 : 0);
}

void HudWidgets::destroy(const KeroseneApiV1* api) {
    if (!api || !KEROSENE_API_HAS(api, hud_remove)) return;
    if (hud_status_)  { api->hud_remove(api->context, hud_status_);  hud_status_ = 0; }
    if (hud_markers_) { api->hud_remove(api->context, hud_markers_); hud_markers_ = 0; }
    api_ = nullptr;
}

void HudWidgets::draw_status(const KeroHudFrameV1* f) {
    if (!api_) return;
    const HudStateView state = controller_.hud_state_view(false);
    if (!state.status_strip_enabled) return;
    if (!state.deployed && !(f->flags & KEROSENE_FRAME_EDITING)) return;

    void* c = api_->context;
    KeroBoxStyleV1 panel = {sizeof(panel)};
    panel.fill = 0x10131AE0;
    panel.fill_to = 0x090B10EC;
    panel.radius = 10.0f;
    panel.border = 0x4EA1FF55;
    panel.border_width = 1.25f;
    panel.shadow = 0x00000070;
    panel.shadow_size = 8.0f;
    panel.shadow_y = 2.0f;
    api_->draw_box(c, 0.0f, 0.0f, f->width, f->height, &panel);

    int active = 0;
    for (const auto& u : state.units) {
        if (u.state != UnitState::Unspawned) ++active;
    }

    char header[96];
    std::snprintf(header, sizeof(header), "CONVOY  %d/%d  |  %s",
                  active, state.fleet_capacity, state.fleet_holding ? "HOLD" : "FOLLOW");
    api_->draw_text(c, 12.0f, 10.0f, header, 13.0f, 0x8CC4FFFF, KEROSENE_TEXT_SHADOW);

    float y = 32.0f;
    for (size_t i = 0; i < state.units.size() && y < f->height - 16.0f; ++i) {
        const HudUnitView& u = state.units[i];
        if (u.state == UnitState::Unspawned && !(f->flags & KEROSENE_FRAME_EDITING)) continue;

        char row[64];
        std::snprintf(row, sizeof(row), "U%d [%s] %.0fm", static_cast<int>(i) + 1, unit_state_tag(u.state), u.distance_to_leader_m);
        api_->draw_text(c, 12.0f, y, row, 13.0f, 0xFFFFFFFF, KEROSENE_TEXT_LEFT);

        // Compact HP bar
        const float bx = 172.0f;
        const float bw = f->width - bx - 12.0f;
        api_->draw_rect(c, bx, y + 4.0f, bw, 8.0f, 0xFFFFFF26);
        const float hp = (u.health_ratio < 0.0f) ? 0.0f : (u.health_ratio > 1.0f ? 1.0f : u.health_ratio);
        const uint32_t col = (hp > 0.5f) ? 0x4CD964FF : (hp > 0.25f ? 0xFFCC00FF : 0xFF3B30FF);
        api_->draw_rect(c, bx, y + 4.0f, bw * hp, 8.0f, col);
        y += 18.0f;
    }
}

void HudWidgets::draw_markers(const KeroHudFrameV1* /*f*/) {
    if (!api_ || !KEROSENE_API_HAS(api_, world_to_screen)) return;
    const HudStateView state = controller_.hud_state_view(true);
    if (!state.world_markers_enabled) return;

    void* c = api_->context;

    // Show live 3D tag above the currently targeted car before clicking Assign.
    if (state.target_vehicle.has_world_pos && state.target_vehicle.status != TargetVehicleStatus::None) {
        const float world[3] = {
            state.target_vehicle.world_pos.x,
            state.target_vehicle.world_pos.y,
            state.target_vehicle.world_pos.z + 2.4f
        };
        float xy[2] = {};
        if (api_->world_to_screen(c, world, xy) == KEROSENE_OK) {
            char pill[64] = {};
            format_target_preview(state.target_vehicle, pill, sizeof(pill));
            const uint32_t col =
                (state.target_vehicle.status == TargetVehicleStatus::Ready) ? 0x4CD964FF :
                (state.target_vehicle.status == TargetVehicleStatus::Locked) ? 0xFF5A52FF :
                (state.target_vehicle.status == TargetVehicleStatus::AlreadyInFleet) ? 0x4EA1FFFF :
                0xFFCC00FF;
            api_->draw_text(c, xy[0], xy[1], pill, 13.0f, col,
                            KEROSENE_TEXT_CENTER | KEROSENE_TEXT_BOTTOM | KEROSENE_TEXT_OUTLINE);
        }
    }

    if (!state.deployed) return;

    for (size_t i = 0; i < state.units.size(); ++i) {
        const HudUnitView& u = state.units[i];
        if (!u.has_world_pos) continue;

        const float world[3] = {u.world_pos.x, u.world_pos.y, u.world_pos.z + 2.2f};
        float xy[2] = {};
        if (api_->world_to_screen(c, world, xy) != KEROSENE_OK) continue;

        // Simple 3-point chevron triangle (well within 8,192 prims/widget)
        const float tri[6] = {
            xy[0] - 6.0f, xy[1] - 10.0f,
            xy[0] + 6.0f, xy[1] - 10.0f,
            xy[0],        xy[1]
        };
        api_->draw_poly(c, tri, 3, 0x4EA1FFE0);

        char tag[32];
        std::snprintf(tag, sizeof(tag), "U%d %.0fm", static_cast<int>(i) + 1, u.distance_to_leader_m);
        api_->draw_text(c, xy[0], xy[1] - 14.0f, tag, 12.0f, 0xFFFFFFFF, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_BOTTOM | KEROSENE_TEXT_OUTLINE);
    }
}

} // namespace convoy
