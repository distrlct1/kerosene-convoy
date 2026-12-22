#include "vehicle_catalog.h"

#ifdef CONVOY_WITH_VICEHOOK

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "main.h"

#include <cstdio>
#include <cstdlib>

namespace convoy {
namespace {

bool extract_json_string_field(const std::string& obj, const char* field, std::string& out) {
    const std::string needle = std::string("\"") + field + "\"";
    size_t pos = obj.find(needle);
    if (pos == std::string::npos) return false;
    pos = obj.find(':', pos + needle.size());
    if (pos == std::string::npos) return false;
    pos = obj.find('"', pos + 1);
    if (pos == std::string::npos) return false;
    ++pos;
    std::string val;
    while (pos < obj.size()) {
        const char ch = obj[pos++];
        if (ch == '\\' && pos < obj.size()) {
            val.push_back(obj[pos++]);
            continue;
        }
        if (ch == '"') {
            out = std::move(val);
            return true;
        }
        val.push_back(ch);
    }
    return false;
}

} // namespace

void VehicleCatalog::ensure_loaded() {
    if (loaded_) return;
    const int len = catalogGet("vehicle", nullptr, 0);
    if (len <= 0) return;

    std::string json(static_cast<size_t>(len) + 1, '\0');
    const int got = catalogGet("vehicle", &json[0], len + 1);
    if (got <= 0) return;
    json.resize(static_cast<size_t>(got));

    size_t pos = 0;
    while ((pos = json.find('{', pos)) != std::string::npos) {
        const size_t end = json.find('}', pos + 1);
        if (end == std::string::npos) break;
        const std::string obj = json.substr(pos, end - pos + 1);
        pos = end + 1;

        std::string key_str;
        std::string name_str;
        std::string id_str;
        if (!extract_json_string_field(obj, "key", key_str) || key_str.empty()) continue;
        extract_json_string_field(obj, "name", name_str);
        extract_json_string_field(obj, "id", id_str);

        const uint64_t key = std::strtoull(key_str.c_str(), nullptr, 16);
        if (key == 0) continue;
        const std::string& chosen = !name_str.empty() ? name_str : id_str;
        if (!chosen.empty()) {
            name_cache_[key] = chosen;
        }
    }
    loaded_ = true;
}

std::string VehicleCatalog::get_display_name(ModelKey key) {
    if (key == 0) return "Unknown Veh";
    ensure_loaded();
    auto it = name_cache_.find(key);
    if (it != name_cache_.end() && !it->second.empty()) {
        return it->second;
    }
    char buf[32] = {};
    std::snprintf(buf, sizeof(buf), "Veh 0x%08X", static_cast<unsigned int>(key & 0xFFFFFFFFull));
    return std::string(buf);
}

} // namespace convoy

#endif // CONVOY_WITH_VICEHOOK
