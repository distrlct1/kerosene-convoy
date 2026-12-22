#include "vehicle_catalog.h"
#include "file_io.h"

#ifdef CONVOY_WITH_VICEHOOK
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "main.h"
#endif

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <vector>

namespace convoy {
namespace {

std::string trim_str(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

std::vector<std::string> split_char(const std::string& s, char delim) {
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

std::string pretty_model_name(const std::string& name) {
    std::string out;
    out.reserve(name.size());
    bool cap = true;
    for (char ch : name) {
        if (ch == '_') {
            out.push_back(' ');
            cap = true;
            continue;
        }
        if (cap && ch >= 'a' && ch <= 'z') {
            out.push_back(static_cast<char>(ch - 32));
        } else {
            out.push_back(ch);
        }
        cap = false;
    }
    return out;
}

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

std::string default_fetch_catalog_json() {
#ifdef CONVOY_WITH_VICEHOOK
    const int len = catalogGet("vehicle", nullptr, 0);
    if (len <= 0) return {};
    std::string json(static_cast<size_t>(len) + 1, '\0');
    const int got = catalogGet("vehicle", &json[0], len + 1);
    if (got <= 0) return {};
    json.resize(static_cast<size_t>(got));
    return json;
#else
    return {};
#endif
}

} // namespace

void VehicleCatalog::set_catalog_fetcher(CatalogFetchFn fn) {
    fetcher_ = std::move(fn);
    catalog_loaded_ = false;
}

int VehicleCatalog::parse_catalog_json(const std::string& json) {
    int count = 0;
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
            has_explicit_title_[key] = true;
            ++count;
        }
    }
    return count;
}

int VehicleCatalog::parse_kerosene_vehicles_txt(const std::string& text, const ModelKeyFn& resolve_key) {
    int count = 0;
    std::istringstream is(text);
    std::string raw;
    while (std::getline(is, raw)) {
        const std::string line = trim_str(raw);
        if (line.empty() || line[0] == '#') continue;

        const std::vector<std::string> parts = split_char(line, '|');
        std::string model_name;
        if (parts.size() == 1) {
            model_name = trim_str(parts[0]);
        } else {
            model_name = trim_str(parts[1]);
        }
        if (model_name.empty()) continue;

        uint64_t key = 0;
        if (parts.size() >= 3) {
            const std::string key_str = trim_str(parts[2]);
            if (key_str.size() > 2) {
                key = std::strtoull(key_str.c_str(), nullptr, 16);
            }
        }
        if (key == 0 && resolve_key) {
            key = resolve_key(model_name.c_str());
        }
        if (key == 0) continue;

        std::string title;
        if (parts.size() >= 4) {
            for (const std::string& kv : split_char(trim_str(parts[3]), ';')) {
                const std::string t = trim_str(kv);
                if (t.rfind("title=", 0) == 0) {
                    title = trim_str(t.substr(6));
                    break;
                }
            }
        }

        const bool has_title = !title.empty();
        const bool already_explicit = has_explicit_title_[key];
        if (has_title || (!already_explicit && name_cache_.find(key) == name_cache_.end())) {
            name_cache_[key] = has_title ? title : pretty_model_name(model_name);
            if (has_title) has_explicit_title_[key] = true;
            ++count;
        }
    }
    return count;
}

void VehicleCatalog::load_kerosene_vehicle_lists(const std::string& addon_data_dir, const ModelKeyFn& resolve_key) {
    if (addon_data_dir.empty()) return;
    std::string sep_dir = addon_data_dir;
    if (sep_dir.back() != '\\' && sep_dir.back() != '/') sep_dir.push_back('\\');
    const std::string kerosene_dir = sep_dir + "..\\..\\";

    std::string text;
    if (read_file_text(kerosene_dir + "vehicles.txt", text)) {
        parse_kerosene_vehicles_txt(text, resolve_key);
    }
    text.clear();
    if (read_file_text(kerosene_dir + "vehicles_captured.txt", text)) {
        parse_kerosene_vehicles_txt(text, resolve_key);
    }
}

void VehicleCatalog::ensure_loaded() {
    if (catalog_loaded_) return;
    const std::string json = fetcher_ ? fetcher_() : default_fetch_catalog_json();
    if (json.empty()) return;
    // Retry lazily on future queries if catalogGet returned an empty payload while warming up.
    if (parse_catalog_json(json) > 0) {
        catalog_loaded_ = true;
    }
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
