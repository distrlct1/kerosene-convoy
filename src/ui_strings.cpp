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
    const std::string& driver_label,
    DriverStatus status,
    char* out,
    uint32_t cap) {

    if (!out || cap == 0) return;
    if (!has_vehicle && status == DriverStatus::None) {
        std::snprintf(out, cap, "Empty");
        return;
    }
    const std::string v = truncate_ui_label(vehicle_label.empty() ? "Unknown Veh" : vehicle_label, 18);
    const std::string d = truncate_ui_label(driver_label.empty() ? "Driver" : driver_label, 12);
    std::snprintf(out, cap, "%s | %s (%s)", v.c_str(), d.c_str(), driver_status_text(status));
}

void format_adopt_feedback(
    AdoptResult result,
    int slot_index,
    const std::string& vehicle_label,
    char* out,
    uint32_t cap) {

    if (!out || cap == 0) return;
    switch (result) {
        case AdoptResult::Adopted: {
            const std::string lbl = truncate_ui_label(vehicle_label.empty() ? "Unknown Veh" : vehicle_label, 24);
            std::snprintf(out, cap, "Assigning driver to Slot %d (%s)...", slot_index + 1, lbl.c_str());
            break;
        }
        case AdoptResult::NoVehicleInView:
            std::snprintf(out, cap, "No nearby vehicle found");
            break;
        case AdoptResult::AlreadyInConvoy:
            std::snprintf(out, cap, "Vehicle already in convoy");
            break;
        case AdoptResult::ConvoyFull:
            std::snprintf(out, cap, "Convoy is full (%d/%d)", kMaxEscortSlots, kMaxEscortSlots);
            break;
        case AdoptResult::VehicleLocked:
            std::snprintf(out, cap, "Car is locked. Driver not assigned.");
            break;
        case AdoptResult::NotDriveable:
        default:
            std::snprintf(out, cap, "Vehicle is not driveable");
            break;
    }
}

} // namespace convoy
