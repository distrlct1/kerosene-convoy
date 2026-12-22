#pragma once

#include "convoy_types.h"

#include <cstdint>
#include <string>

namespace convoy {

// Baseline localization lookup table (English; extendable to other locales).
const char* localize(const char* key) noexcept;

// UI label helpers (zero native/storage/entity-handle dependencies).
const char* driver_status_text(DriverStatus s) noexcept;
std::string truncate_ui_label(const std::string& text, size_t max_chars);

void format_fleet_slot_row(
    bool has_vehicle,
    const std::string& vehicle_label,
    const std::string& driver_label,
    DriverStatus status,
    char* out,
    uint32_t cap);

void format_target_preview(
    const TargetVehicleView& view,
    char* out,
    uint32_t cap);

void format_adopt_feedback(
    AdoptResult result,
    int slot_index,
    int fleet_capacity,
    const std::string& vehicle_label,
    char* out,
    uint32_t cap);

} // namespace convoy
