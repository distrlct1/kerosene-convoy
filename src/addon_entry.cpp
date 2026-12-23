// Kerosene Addon API 1.3 entry point for Convoy & Escort (io.github.distrlct1.convoy-escort).
// License: MIT (see LICENSE). Clean-room implementation atop MIT Kerosene & ViceHook SDKs.

#ifndef CONVOY_WITH_VICEHOOK
#define CONVOY_WITH_VICEHOOK
#endif

#include "kerosene_addon.h"
#include "catalog_loader.h"
#include "convoy_brain.h"
#include "convoy_controller.h"
#include "convoy_types.h"
#include "diagnostics.h"
#include "file_io.h"
#include "hud_widgets.h"
#include "order_input.h"
#include "preset_store.h"
#include "ui_menu.h"
#include "vicehook_adapter.h"

#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

namespace {

struct AddonRuntime {
    const KeroseneApiV1* api = nullptr;
    convoy::Diagnostics diag{128, 2.0};
    convoy::ConvoyConfig config;
    std::string data_dir;
    std::unique_ptr<convoy::ViceHookNativeAdapter> adapter;
    std::unique_ptr<convoy::ConvoyBrain> brain;
    std::unique_ptr<convoy::ConvoyController> controller;
    std::unique_ptr<convoy::OrderInput> orders;
    std::unique_ptr<convoy::HudWidgets> hud;
    std::unique_ptr<convoy::UiMenu> ui;
    double elapsed_s = 0.0;
    int32_t ev_effects_off = 0;
    int32_t ev_player_spawned = 0;
    int32_t ev_save_done = 0;
};

AddonRuntime* g_rt = nullptr;

void KEROSENE_CALL on_tick(void* /*user*/, double dt_seconds) {
    if (!g_rt || !g_rt->brain) return;
    g_rt->elapsed_s += dt_seconds;
    g_rt->brain->tick(dt_seconds, g_rt->elapsed_s);
    if (g_rt->ui) g_rt->ui->sync_fleet_labels();
}

void KEROSENE_CALL on_event(void* /*user*/, const KeroEventV1* ev) {
    if (!g_rt || !g_rt->brain || !ev) return;
    if (ev->type == KEROSENE_EVENT_EFFECTS_OFF) {
        g_rt->brain->dismiss_all(g_rt->elapsed_s);
    } else if (ev->type == KEROSENE_EVENT_PLAYER_SPAWNED || ev->type == KEROSENE_EVENT_SAVE_DONE) {
        // Defer re-adoption/spawning after load/respawn to avoid pause-menu save-load crashes.
        g_rt->brain->on_load_or_respawn(g_rt->elapsed_s);
    }
}

void load_addon_data(AddonRuntime& rt) {
    if (!rt.api || !KEROSENE_API_HAS(rt.api, get_data_dir)) return;
    char buf[512] = {};
    if (rt.api->get_data_dir(rt.api->context, buf, sizeof(buf)) != KEROSENE_OK) return;
    rt.data_dir = buf;

    std::vector<convoy::NamedPreset> presets;
    if (convoy::load_presets_file(rt.data_dir + "convoy_presets.ini", presets) && !presets.empty()) {
        rt.config = presets.front().config;
        rt.diag.log(convoy::LogLevel::Info, 0.0, "Loaded convoy_presets.ini");
    }

    // Load custom vehicles.txt / peds.txt (enforces kMaxCustomEntries = 2,000 per category)
    if (KEROSENE_API_HAS(rt.api, add_data)) {
        std::string text;
        if (convoy::read_file_text(rt.data_dir + "vehicles.txt", text)) {
            std::vector<convoy::CustomCatalogEntry> entries;
            convoy::parse_custom_catalog_txt(text, entries);
            for (const auto& e : entries) {
                rt.api->add_data(rt.api->context, KEROSENE_DATA_VEHICLE, e.category.c_str(), e.model_name.c_str(), e.key);
            }
        }
        if (convoy::read_file_text(rt.data_dir + "peds.txt", text)) {
            std::vector<convoy::CustomCatalogEntry> entries;
            convoy::parse_custom_catalog_txt(text, entries);
            for (const auto& e : entries) {
                rt.api->add_data(rt.api->context, KEROSENE_DATA_PED, e.category.c_str(), e.model_name.c_str(), e.key);
            }
        }
    }
}

} // namespace

KEROSENE_ADDON_MANIFEST("io.github.distrlct1.convoy-escort", "Convoy & Escort", "0.1.0", 3);

extern "C" {

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    if (!out) return KEROSENE_BAD_ARG;
    out->size = sizeof(KeroseneAddonInfoV1);
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = KEROSENE_ADDON_ABI_MINOR;
    out->flags = 0;
    std::snprintf(out->id, sizeof(out->id), "%s", convoy::kAddonId);
    std::snprintf(out->name, sizeof(out->name), "%s", convoy::kAddonName);
    std::snprintf(out->version, sizeof(out->version), "%s", convoy::kAddonVersion);
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (!api) return KEROSENE_BAD_ARG;
    if (api->abi_major != KEROSENE_ADDON_ABI_MAJOR) return KEROSENE_UNSUPPORTED_ABI;

    delete g_rt;
    g_rt = new AddonRuntime();
    g_rt->api = api;

    g_rt->diag.set_sink([api](convoy::LogLevel lvl, const char* msg) {
        if (api->log) api->log(api->context, static_cast<int32_t>(lvl), msg);
    });

    load_addon_data(*g_rt);

    g_rt->adapter    = std::make_unique<convoy::ViceHookNativeAdapter>(api, g_rt->diag);
    g_rt->adapter->configure_vehicle_catalog(g_rt->data_dir);
    g_rt->brain      = std::make_unique<convoy::ConvoyBrain>(*g_rt->adapter, g_rt->diag, g_rt->config);
    const std::string trace_path = g_rt->data_dir.empty() ? "convoy_trace.log" : (g_rt->data_dir + "convoy_trace.log");
    g_rt->brain->configure_trace(trace_path, g_rt->config.trace_driving_calls);

    g_rt->controller = std::make_unique<convoy::ConvoyController>(*g_rt->brain, g_rt->config);
    g_rt->controller->set_data_dir(g_rt->data_dir);

    g_rt->orders     = std::make_unique<convoy::OrderInput>(*g_rt->controller, g_rt->diag);
    g_rt->hud        = std::make_unique<convoy::HudWidgets>(*g_rt->controller);
    g_rt->controller->set_hud_visibility_callback([]() {
        if (g_rt && g_rt->hud && g_rt->api) {
            g_rt->hud->sync_visibility(g_rt->api);
        }
    });
    g_rt->ui         = std::make_unique<convoy::UiMenu>(*g_rt->controller, *g_rt->orders);

    g_rt->orders->register_hotkeys(api);
    g_rt->hud->create(api);
    g_rt->ui->build(api);
    g_rt->brain->set_notify_callback([api](const char* msg) {
        if (api && api->notify && msg) api->notify(api->context, msg);
    });

    api->register_tick(api->context, on_tick, nullptr);

    if (KEROSENE_API_HAS(api, subscribe)) {
        g_rt->ev_effects_off    = api->subscribe(api->context, KEROSENE_EVENT_EFFECTS_OFF, on_event, nullptr);
        g_rt->ev_player_spawned = api->subscribe(api->context, KEROSENE_EVENT_PLAYER_SPAWNED, on_event, nullptr);
        g_rt->ev_save_done      = api->subscribe(api->context, KEROSENE_EVENT_SAVE_DONE, on_event, nullptr);
    }

    g_rt->diag.log(convoy::LogLevel::Info, 0.0, "Convoy & Escort initialized (API 1.3).");
    return KEROSENE_OK;
}

KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) {
    if (!g_rt) return;
    if (g_rt->api) {
        if (g_rt->api->register_tick) {
            g_rt->api->register_tick(g_rt->api->context, nullptr, nullptr);
        }
        if (KEROSENE_API_HAS(g_rt->api, unsubscribe)) {
            if (g_rt->ev_effects_off)    g_rt->api->unsubscribe(g_rt->api->context, g_rt->ev_effects_off);
            if (g_rt->ev_player_spawned) g_rt->api->unsubscribe(g_rt->api->context, g_rt->ev_player_spawned);
            if (g_rt->ev_save_done)      g_rt->api->unsubscribe(g_rt->api->context, g_rt->ev_save_done);
        }
        if (g_rt->hud)    g_rt->hud->destroy(g_rt->api);
        if (g_rt->orders) g_rt->orders->clear_hotkeys(g_rt->api);
    }
    if (g_rt->brain) {
        g_rt->brain->dismiss_all(g_rt->elapsed_s);
    }
    if (g_rt->adapter) {
        g_rt->adapter->revert_all_hygiene();
    }
    g_rt->diag.log(convoy::LogLevel::Info, g_rt->elapsed_s, "Convoy & Escort shut down cleanly.");
    delete g_rt;
    g_rt = nullptr;
}

} // extern "C"
