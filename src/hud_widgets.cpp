#include "hud_widgets.h"
#include "kerosene_addon.h"

#include <cstdio>

namespace convoy {

HudWidgets::HudWidgets(ConvoyBrain& brain, INativeAdapter& adapter, ConvoyConfig& config)
    : brain_(brain), adapter_(adapter), config_(config) {}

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
    if (hud_status_)  api->hud_set_visible(api->context, hud_status_,  config_.hud_status_strip_enabled ? 1 : 0);
    if (hud_markers_) api->hud_set_visible(api->context, hud_markers_, config_.hud_world_markers_enabled ? 1 : 0);
}

void HudWidgets::destroy(const KeroseneApiV1* api) {
    if (!api || !KEROSENE_API_HAS(api, hud_remove)) return;
    if (hud_status_)  { api->hud_remove(api->context, hud_status_);  hud_status_ = 0; }
    if (hud_markers_) { api->hud_remove(api->context, hud_markers_); hud_markers_ = 0; }
    api_ = nullptr;
}

void HudWidgets::draw_status(const KeroHudFrameV1* f) {
    if (!api_ || !config_.hud_status_strip_enabled) return;
    if (!brain_.is_deployed() && !(f->flags & KEROSENE_FRAME_EDITING)) return;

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

    char header[96];
    std::snprintf(header, sizeof(header), "CONVOY  %s  |  %s",
                  to_string(config_.formation_preset), to_string(config_.roe_posture));
    api_->draw_text(c, 12.0f, 10.0f, header, 13.0f, 0x8CC4FFFF, KEROSENE_TEXT_SHADOW);

    float y = 32.0f;
    const auto& units = brain_.units();
    for (int i = 0; i < kMaxEscortSlots && y < f->height - 16.0f; ++i) {
        const ConvoyUnit& u = units[i];
        if (u.state == UnitState::Unspawned && !(f->flags & KEROSENE_FRAME_EDITING)) continue;

        char row[64];
        std::snprintf(row, sizeof(row), "U%d [%s] %.0fm", i + 1, unit_state_tag(u.state), u.distance_to_leader_m);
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
    if (!api_ || !config_.hud_world_markers_enabled || !brain_.is_deployed()) return;
    if (!KEROSENE_API_HAS(api_, world_to_screen)) return;

    void* c = api_->context;
    const auto& units = brain_.units();
    for (int i = 0; i < kMaxEscortSlots; ++i) {
        const ConvoyUnit& u = units[i];
        if (u.state == UnitState::Unspawned || u.state == UnitState::Spawning || u.state == UnitState::Faulted) continue;

        const EntityRef target = u.vehicle.valid() ? u.vehicle : u.crew[0];
        if (!target.valid() || !adapter_.entity_exists(target)) continue;

        const Vec3 p = adapter_.get_entity_coords(target);
        const float world[3] = {p.x, p.y, p.z + 2.2f};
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
        std::snprintf(tag, sizeof(tag), "U%d %.0fm", i + 1, u.distance_to_leader_m);
        api_->draw_text(c, xy[0], xy[1] - 14.0f, tag, 12.0f, 0xFFFFFFFF, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_BOTTOM | KEROSENE_TEXT_OUTLINE);
    }
}

} // namespace convoy
