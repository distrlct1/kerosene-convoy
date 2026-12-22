#include "saved_fleet_store.h"
#include "file_io.h"

#include <cctype>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace convoy {
namespace {

constexpr const char* kBulletSep = " \xE2\x80\xA2 "; // " • " in UTF-8

std::string trim_ws(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

std::vector<std::string> split_by(const std::string& s, char delim) {
    std::vector<std::string> out;
    size_t start = 0;
    while (true) {
        const size_t pos = s.find(delim, start);
        if (pos == std::string::npos) {
            out.push_back(s.substr(start));
            break;
        }
        out.push_back(s.substr(start, pos - start));
        start = pos + 1;
    }
    return out;
}

std::string format_hex64(uint64_t v) {
    char buf[32] = {};
    std::snprintf(buf, sizeof(buf), "0x%016" PRIX64, v);
    return std::string(buf);
}

std::string format_hex32_raw(uint32_t v) {
    char buf[16] = {};
    std::snprintf(buf, sizeof(buf), "%X", v);
    return std::string(buf);
}

} // namespace

std::string SavedFleetStore::sanitize_field(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (char ch : text) {
        if (ch == '\r' || ch == '\n') continue;
        if (ch == '|') {
            out.push_back(' ');
            continue;
        }
        out.push_back(ch);
    }
    return trim_ws(out);
}

std::string SavedFleetStore::format_car_display(const SavedCarRecord& car) {
    const std::string model = car.vehicle_label.empty() ? "Car" : car.vehicle_label;
    if (!car.custom_name.empty()) {
        return car.custom_name + " (" + model + ")";
    }
    return model;
}

std::string SavedFleetStore::format_slot_preview(const SavedFleetSlot& slot, size_t max_bytes) {
    if (slot.cars.empty()) return "Empty slot";
    if (max_bytes == 0) return {};

    std::string out;
    const size_t total = slot.cars.size();
    for (size_t i = 0; i < total; ++i) {
        const std::string entry = format_car_display(slot.cars[i]);
        const std::string piece = out.empty() ? entry : (std::string(kBulletSep) + entry);
        const size_t remaining_after = total - (i + 1);
        std::string suffix;
        if (remaining_after > 0) {
            char buf[32] = {};
            std::snprintf(buf, sizeof(buf), " +%zu more", remaining_after);
            suffix = buf;
        }
        if (out.size() + piece.size() + suffix.size() <= max_bytes) {
            out += piece;
            continue;
        }
        const size_t remaining_here = total - i;
        char buf[32] = {};
        std::snprintf(buf, sizeof(buf), "+%zu more", remaining_here);
        const std::string tail = out.empty() ? std::string(buf) : (std::string(" ") + buf);
        if (out.size() + tail.size() <= max_bytes) {
            out += tail;
        } else if (tail.size() <= max_bytes) {
            out = tail;
        } else {
            out = tail.substr(0, max_bytes);
        }
        return out;
    }
    return out;
}

std::string SavedFleetStore::serialize_ini() const {
    std::ostringstream os;
    os << "; Convoy & Escort saved fleets\n";
    os << "[meta]\n";
    os << "last_used_slot=" << last_used_slot_ << "\n";

    for (int i = 0; i < kSavedFleetSlotCount; ++i) {
        const SavedFleetSlot& sl = slots_[i];
        if (sl.cars.empty() && sl.slot_name.empty()) continue;
        os << "\n[slot." << i << "]\n";
        os << "name=" << sanitize_field(sl.slot_name) << "\n";
        os << "car_count=" << sl.cars.size() << "\n";
        for (size_t c = 0; c < sl.cars.size(); ++c) {
            const SavedCarRecord& car = sl.cars[c];
            os << "car." << c << "="
               << format_hex64(car.model_key) << "|"
               << sanitize_field(car.vehicle_label) << "|"
               << sanitize_field(car.custom_name) << "|";
            for (size_t p = 0; p < car.parts.size(); ++p) {
                if (p > 0) os << ",";
                os << format_hex32_raw(car.parts[p]);
            }
            os << "\n";
        }
    }
    return os.str();
}

bool SavedFleetStore::parse_ini(const std::string& text) {
    slots_ = {};
    last_used_slot_ = -1;

    int active_slot = -1;
    bool in_meta = false;
    std::istringstream is(text);
    std::string raw;
    while (std::getline(is, raw)) {
        std::string line = raw;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string s = trim_ws(line);
        if (s.empty() || s[0] == ';') continue;

        if (s.front() == '[' && s.back() == ']') {
            const std::string sec = trim_ws(s.substr(1, s.size() - 2));
            in_meta = (sec == "meta");
            active_slot = -1;
            if (sec.rfind("slot.", 0) == 0) {
                const int idx = static_cast<int>(std::strtol(sec.substr(5).c_str(), nullptr, 10));
                if (idx >= 0 && idx < kSavedFleetSlotCount) {
                    active_slot = idx;
                }
            }
            continue;
        }

        const size_t eq = s.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim_ws(s.substr(0, eq));
        const std::string val = trim_ws(s.substr(eq + 1));

        if (in_meta) {
            if (key == "last_used_slot") {
                const int idx = static_cast<int>(std::strtol(val.c_str(), nullptr, 10));
                last_used_slot_ = (idx >= 0 && idx < kSavedFleetSlotCount) ? idx : -1;
            }
            continue;
        }

        if (active_slot < 0 || active_slot >= kSavedFleetSlotCount) continue;
        SavedFleetSlot& sl = slots_[active_slot];
        if (key == "name") {
            sl.slot_name = sanitize_field(val);
        } else if (key.rfind("car.", 0) == 0 && key != "car_count") {
            const int car_idx = static_cast<int>(std::strtol(key.substr(4).c_str(), nullptr, 10));
            if (car_idx < 0 || car_idx >= kMaxMenuFleetSlots) continue;
            const std::vector<std::string> fields = split_by(val, '|');
            if (fields.empty()) continue;

            SavedCarRecord car;
            car.model_key = std::strtoull(trim_ws(fields[0]).c_str(), nullptr, 0);
            if (fields.size() > 1) car.vehicle_label = sanitize_field(fields[1]);
            if (fields.size() > 2) car.custom_name = sanitize_field(fields[2]);
            if (fields.size() > 3 && !fields[3].empty()) {
                for (const std::string& phex : split_by(fields[3], ',')) {
                    const std::string pt = trim_ws(phex);
                    if (pt.empty()) continue;
                    const uint32_t pid = static_cast<uint32_t>(std::strtoul(pt.c_str(), nullptr, 16));
                    if (pid != 0) car.parts.push_back(pid);
                }
            }
            if (car.model_key == 0) continue;
            if (static_cast<int>(sl.cars.size()) <= car_idx) {
                sl.cars.resize(static_cast<size_t>(car_idx + 1));
            }
            sl.cars[static_cast<size_t>(car_idx)] = std::move(car);
        }
    }
    return true;
}

bool SavedFleetStore::load_file(const std::string& path) {
    std::string text;
    if (!read_file_text(path, text)) return false;
    return parse_ini(text);
}

bool SavedFleetStore::save_file(const std::string& path) const {
    return write_file_atomic(path, serialize_ini());
}

const SavedFleetSlot& SavedFleetStore::slot(int idx) const {
    static const SavedFleetSlot kEmpty{};
    if (idx < 0 || idx >= kSavedFleetSlotCount) return kEmpty;
    return slots_[static_cast<size_t>(idx)];
}

void SavedFleetStore::set_last_used_slot(int idx) noexcept {
    last_used_slot_ = (idx >= 0 && idx < kSavedFleetSlotCount) ? idx : -1;
}

int SavedFleetStore::first_empty_slot() const noexcept {
    for (int i = 0; i < kSavedFleetSlotCount; ++i) {
        if (slots_[static_cast<size_t>(i)].empty()) return i;
    }
    return -1;
}

bool SavedFleetStore::set_slot(int idx, SavedFleetSlot slot) {
    if (idx < 0 || idx >= kSavedFleetSlotCount) return false;
    slot.slot_name = sanitize_field(slot.slot_name);
    for (auto& car : slot.cars) {
        car.vehicle_label = sanitize_field(car.vehicle_label);
        car.custom_name = sanitize_field(car.custom_name);
    }
    slots_[static_cast<size_t>(idx)] = std::move(slot);
    last_used_slot_ = idx;
    return true;
}

bool SavedFleetStore::clear_slot(int idx) {
    if (idx < 0 || idx >= kSavedFleetSlotCount) return false;
    slots_[static_cast<size_t>(idx)] = SavedFleetSlot{};
    if (last_used_slot_ == idx) last_used_slot_ = -1;
    return true;
}

bool SavedFleetStore::rename_slot(int idx, const std::string& name) {
    if (idx < 0 || idx >= kSavedFleetSlotCount) return false;
    slots_[static_cast<size_t>(idx)].slot_name = sanitize_field(name);
    return true;
}

bool SavedFleetStore::rename_car(int slot_idx, int car_idx, const std::string& name) {
    if (slot_idx < 0 || slot_idx >= kSavedFleetSlotCount) return false;
    SavedFleetSlot& sl = slots_[static_cast<size_t>(slot_idx)];
    if (car_idx < 0 || car_idx >= static_cast<int>(sl.cars.size())) return false;
    sl.cars[static_cast<size_t>(car_idx)].custom_name = sanitize_field(name);
    return true;
}

} // namespace convoy
