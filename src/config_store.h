#pragma once

#include "convoy_types.h"

#include <string>
#include <vector>

namespace convoy {

struct NamedPreset {
    std::string id;
    ConvoyConfig config;
};

// Atomic file write helper (writes temp file then MoveFileExW replace on Windows).
bool write_file_atomic(const std::string& path, const std::string& content);
bool read_file_text(const std::string& path, std::string& out);

// Serialization / parsing for convoy_presets.ini (spec.md §6.7)
std::string serialize_presets_ini(const std::vector<NamedPreset>& presets);
bool parse_presets_ini(const std::string& text, std::vector<NamedPreset>& out);

// Serialization / parsing for posts.ini (spec.md §6.7)
std::string serialize_posts_ini(const std::vector<GuardPostConfig>& posts);
bool parse_posts_ini(const std::string& text, std::vector<GuardPostConfig>& out);

// Parses vehicles.txt / peds.txt lines: "category|model name" or "category|model name|0xKEY"
// Enforces kMaxCustomEntries (2,000) per category.
size_t parse_custom_catalog_txt(const std::string& text, std::vector<CustomCatalogEntry>& out);

// Convenience file-backed store helpers
bool load_presets_file(const std::string& path, std::vector<NamedPreset>& out);
bool save_presets_file(const std::string& path, const std::vector<NamedPreset>& presets);
bool load_posts_file(const std::string& path, std::vector<GuardPostConfig>& out);
bool save_posts_file(const std::string& path, const std::vector<GuardPostConfig>& posts);

// Basic localization lookup table (English baseline; extendable to other locales).
const char* localize(const char* key) noexcept;

} // namespace convoy
