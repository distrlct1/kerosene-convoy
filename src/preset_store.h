#pragma once

#include "convoy_types.h"

#include <string>
#include <vector>

namespace convoy {

struct NamedPreset {
    std::string id;
    ConvoyConfig config;
};

// Serialization / parsing for convoy_presets.ini (spec.md §6.7)
std::string serialize_presets_ini(const std::vector<NamedPreset>& presets);
bool parse_presets_ini(const std::string& text, std::vector<NamedPreset>& out);

// Serialization / parsing for posts.ini (spec.md §6.7)
std::string serialize_posts_ini(const std::vector<GuardPostConfig>& posts);
bool parse_posts_ini(const std::string& text, std::vector<GuardPostConfig>& out);

// Convenience file-backed store helpers
bool load_presets_file(const std::string& path, std::vector<NamedPreset>& out);
bool save_presets_file(const std::string& path, const std::vector<NamedPreset>& presets);
bool load_posts_file(const std::string& path, std::vector<GuardPostConfig>& out);
bool save_posts_file(const std::string& path, const std::vector<GuardPostConfig>& posts);

} // namespace convoy
