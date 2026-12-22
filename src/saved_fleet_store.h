#pragma once

#include "convoy_types.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace convoy {

constexpr int kSavedFleetSlotCount = 10;
constexpr size_t kSavedFleetPreviewMaxBytes = 512;

struct SavedCarRecord {
    ModelKey model_key = 0;
    std::string vehicle_label;
    std::string custom_name;
    std::vector<uint32_t> parts;
};

struct SavedFleetSlot {
    std::string slot_name;
    std::vector<SavedCarRecord> cars;

    bool empty() const noexcept { return cars.empty(); }
};

// Persists 10 fixed saved-fleet slots (model keys, nicknames, and 32-bit part IDs)
// into saved_fleets.ini via atomic file writes.
class SavedFleetStore {
public:
    static std::string sanitize_field(const std::string& text);
    static std::string format_car_display(const SavedCarRecord& car);
    static std::string format_slot_preview(
        const SavedFleetSlot& slot,
        size_t max_bytes = kSavedFleetPreviewMaxBytes);

    std::string serialize_ini() const;
    bool parse_ini(const std::string& text);
    bool load_file(const std::string& path);
    bool save_file(const std::string& path) const;

    const SavedFleetSlot& slot(int idx) const;
    int last_used_slot() const noexcept { return last_used_slot_; }
    void set_last_used_slot(int idx) noexcept;
    int first_empty_slot() const noexcept;

    bool set_slot(int idx, SavedFleetSlot slot);
    bool clear_slot(int idx);
    bool rename_slot(int idx, const std::string& name);
    bool rename_car(int slot_idx, int car_idx, const std::string& name);

private:
    std::array<SavedFleetSlot, kSavedFleetSlotCount> slots_{};
    int last_used_slot_ = -1;
};

} // namespace convoy
