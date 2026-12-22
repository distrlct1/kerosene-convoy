#include "ui_strings.h"

#include <cstdio>
#include <cstring>

namespace convoy {

const char* localize(const char* key) noexcept {
    if (!key) return "";
    // Baseline English lookup; extend with locale tables when loading Kerosene language packs.
    struct Entry { const char* k; const char* v; };
    static constexpr Entry kEn[] = {
        {"convoy.title",      "Convoy & Escort"},
        {"convoy.deploy",     "Deploy Convoy"},
        {"convoy.dismiss",    "Dismiss Convoy"},
        {"convoy.regroup",    "Emergency Regroup"},
        {"convoy.formation",  "Formation"},
        {"convoy.driving",    "Driving AI"},
        {"convoy.combat",     "Combat & ROE"},
        {"convoy.survive",    "Survivability"},
        {"convoy.hud",        "HUD"},
        {"convoy.hotkeys",    "Hotkeys & Orders"},
        {"convoy.debug",      "Advanced / Debug"},
        {"convoy.reset_all",  "Reset & Revert All Flags"},
    };
    for (const auto& e : kEn) {
        if (std::strcmp(e.k, key) == 0) return e.v;
    }
    return key;
}

const char* driver_status_text(DriverStatus s) noexcept {
    switch (s) {
        case DriverStatus::None:     return "None";
        case DriverStatus::Spawning: return "Spawning";
        case DriverStatus::Active:   return "Active";
        case DriverStatus::Dead:     return "Dead";
        case DriverStatus::Missing:  return "Missing";
    }
    return "None";
}

std::string truncate_ui_label(const std::string& text, size_t max_chars) {
    if (text.size() <= max_chars) return text;
    if (max_chars <= 3) return text.substr(0, max_chars);
    return text.substr(0, max_chars - 3) + "...";
}

void format_fleet_slot_row(
    bool has_vehicle,
    const std::string& vehicle_label,
    const std::string& /*driver_label*/,
    DriverStatus status,
    char* out,
    uint32_t cap) {

    if (!out || cap == 0) return;
    if (!has_vehicle && status == DriverStatus::None) {
        std::snprintf(out, cap, "Empty");
        return;
    }
    const std::string v = truncate_ui_label(vehicle_label.empty() ? "Car" : vehicle_label, 24);
    std::snprintf(out, cap, "%s - %s", v.c_str(), driver_status_text(status));
}

void format_target_preview(
    const TargetVehicleView& view,
    char* out,
    uint32_t cap) {

    if (!out || cap == 0) return;
    const std::string lbl = truncate_ui_label(view.vehicle_label.empty() ? "Car" : view.vehicle_label, 22);
    switch (view.status) {
        case TargetVehicleStatus::Ready:
            std::snprintf(out, cap, "%s (Ready)", lbl.c_str());
            break;
        case TargetVehicleStatus::Locked:
            std::snprintf(out, cap, "%s (Locked)", lbl.c_str());
            break;
        case TargetVehicleStatus::AlreadyInFleet:
            std::snprintf(out, cap, "%s (Slot %d)", lbl.c_str(), view.existing_slot_index + 1);
            break;
        case TargetVehicleStatus::NotDriveable:
            std::snprintf(out, cap, "%s (Damaged)", lbl.c_str());
            break;
        case TargetVehicleStatus::None:
        default:
            std::snprintf(out, cap, "None nearby");
            break;
    }
}

void format_adopt_feedback(
    AdoptResult result,
    int slot_index,
    int fleet_capacity,
    const std::string& vehicle_label,
    char* out,
    uint32_t cap) {

    if (!out || cap == 0) return;
    const std::string lbl = truncate_ui_label(vehicle_label.empty() ? "car" : vehicle_label, 24);
    switch (result) {
        case AdoptResult::Adopted:
            std::snprintf(out, cap, "Driver added to Slot %d: %s.", slot_index + 1, lbl.c_str());
            break;
        case AdoptResult::NoVehicleInView:
            std::snprintf(out, cap, "No car found nearby. Look at a car and try again.");
            break;
        case AdoptResult::AlreadyInConvoy:
            std::snprintf(out, cap, "%s is already in Slot %d.", lbl.c_str(), slot_index + 1);
            break;
        case AdoptResult::ConvoyFull:
            std::snprintf(out, cap, "Fleet is full (%d/%d). Add 5 Slots in Manage Fleet.", fleet_capacity, fleet_capacity);
            break;
        case AdoptResult::VehicleLocked:
            std::snprintf(out, cap, "Can't assign %s - car is locked.", lbl.c_str());
            break;
        case AdoptResult::NotDriveable:
        default:
            std::snprintf(out, cap, "Can't assign %s - car is wrecked or undriveable.", lbl.c_str());
            break;
    }
}

} // namespace convoy
