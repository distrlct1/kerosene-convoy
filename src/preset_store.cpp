#include "preset_store.h"
#include "file_io.h"

#include <algorithm>
#include <cctype>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <sstream>

namespace convoy {
namespace {

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

std::string strip_comment(const std::string& s) {
    const size_t semi = s.find(';');
    if (semi != std::string::npos) return trim(s.substr(0, semi));
    return trim(s);
}

std::string format_hex64(uint64_t v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "0x%016" PRIX64, v);
    return std::string(buf);
}

std::string format_hex32(uint32_t v) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "0x%X", v);
    return std::string(buf);
}

uint32_t parse_uint32(const std::string& s, uint32_t fallback) {
    const std::string t = trim(s);
    if (t.empty()) return fallback;
    char* end = nullptr;
    const unsigned long v = std::strtoul(t.c_str(), &end, 0);
    return (end != t.c_str()) ? static_cast<uint32_t>(v) : fallback;
}

uint64_t parse_hex64(const std::string& s) {
    const std::string t = trim(s);
    if (t.empty()) return 0;
    return std::strtoull(t.c_str(), nullptr, 0);
}

int parse_int(const std::string& s, int fallback) {
    const std::string t = trim(s);
    if (t.empty()) return fallback;
    char* end = nullptr;
    const long v = std::strtol(t.c_str(), &end, 0);
    return (end != t.c_str()) ? static_cast<int>(v) : fallback;
}

float parse_float(const std::string& s, float fallback) {
    const std::string t = trim(s);
    if (t.empty()) return fallback;
    char* end = nullptr;
    const float v = std::strtof(t.c_str(), &end);
    return (end != t.c_str()) ? v : fallback;
}

bool parse_bool(const std::string& s, bool fallback) {
    const std::string t = trim(s);
    if (t == "1" || t == "true" || t == "TRUE" || t == "yes" || t == "on") return true;
    if (t == "0" || t == "false" || t == "FALSE" || t == "no" || t == "off") return false;
    return fallback;
}

} // namespace

// ---- Presets INI --------------------------------------------------------------------------------

std::string serialize_presets_ini(const std::vector<NamedPreset>& presets) {
    std::ostringstream os;
    os << "; Convoy & Escort named presets\n";
    for (const auto& p : presets) {
        const auto& c = p.config;
        os << "\n[preset." << p.id << "]\n";
        os << "display_name=" << c.display_name << "\n";
        os << "escort_vehicle_count=" << c.escort_vehicle_count << "\n";
        os << "total_guard_cap=" << c.total_guard_cap << "\n";
        os << "spawn_distance_m=" << c.spawn_distance_m << "\n";
        os << "auto_adopt_existing=" << (c.auto_adopt_existing ? 1 : 0) << "\n";
        os << "formation_preset=" << to_string(c.formation_preset) << "\n";
        os << "on_foot_mode=" << to_string(c.on_foot_mode) << "\n";
        os << "min_distance_m=" << c.min_distance_m << "\n";
        os << "lateral_offset_m=" << c.lateral_offset_m << "\n";
        os << "dynamic_narrow_collapse=" << (c.dynamic_narrow_collapse ? 1 : 0) << "\n";
        os << "no_roads_distance_m=" << c.no_roads_distance_m << "\n";
        os << "drive_style_preset=" << to_string(c.drive_style_preset) << "\n";
        os << "driving_style=" << format_hex32(c.driving_style) << "\n";
        os << "chase_follow_flags=" << format_hex32(c.chase_follow_flags) << "\n";
        os << "drive_style_raw_int=" << c.drive_style_raw_int << "\n";
        os << "base_cruise_speed_mps=" << c.base_cruise_speed_mps << "\n";
        os << "max_catchup_speed_mps=" << c.max_catchup_speed_mps << "\n";
        os << "match_leader_speed=" << (c.match_leader_speed ? 1 : 0) << "\n";
        os << "limit_when_inactive=" << (c.limit_when_inactive ? 1 : 0) << "\n";
        os << "driver_ability=" << c.driver_ability << "\n";
        os << "driver_aggressiveness=" << c.driver_aggressiveness << "\n";
        os << "trace_driving_calls=" << (c.trace_driving_calls ? 1 : 0) << "\n";
        os << "roe_posture=" << to_string(c.roe_posture) << "\n";
        os << "all_guards_engage=" << (c.all_guards_engage ? 1 : 0) << "\n";
        os << "friendly_fire=" << (c.friendly_fire ? 1 : 0) << "\n";
        os << "protect_story_leads=" << (c.protect_story_leads ? 1 : 0) << "\n";
        os << "target_protected_npcs=" << (c.target_protected_npcs ? 1 : 0) << "\n";
        os << "confirm_kill_on_takedown=" << (c.confirm_kill_on_takedown ? 1 : 0) << "\n";
        os << "disembark_policy=" << to_string(c.disembark_policy) << "\n";
        os << "vehicle_driveby=" << (c.vehicle_driveby ? 1 : 0) << "\n";
        os << "driveby_native=" << c.driveby_native << "\n";
        os << "chase_hostile_vehicles=" << (c.chase_hostile_vehicles ? 1 : 0) << "\n";
        os << "veh_auto_repair=" << (c.veh_auto_repair ? 1 : 0) << "\n";
        os << "veh_indestructible=" << (c.veh_indestructible ? 1 : 0) << "\n";
        os << "veh_bulletproof_tires=" << (c.veh_bulletproof_tires ? 1 : 0) << "\n";
        os << "veh_top_speed_mod=" << c.veh_top_speed_mod << "\n";
        os << "ped_godmode=" << (c.ped_godmode ? 1 : 0) << "\n";
        os << "ped_no_knockoff=" << (c.ped_no_knockoff ? 1 : 0) << "\n";
        os << "acquire_car_enabled=" << (c.acquire_car_enabled ? 1 : 0) << "\n";
        os << "acquire_car_dist_m=" << c.acquire_car_dist_m << "\n";
        os << "ped_sprint_dist_m=" << c.ped_sprint_dist_m << "\n";
        os << "warp_enabled=" << (c.warp_enabled ? 1 : 0) << "\n";
        os << "warp_distance_m=" << c.warp_distance_m << "\n";
        os << "stuck_timeout_s=" << c.stuck_timeout_s << "\n";

        for (int i = 0; i < static_cast<int>(c.slots.size()); ++i) {
            const auto& s = c.slots[i];
            if (!s.enabled && i >= c.escort_vehicle_count) continue;
            os << "\n[preset." << p.id << ".slot" << i << "]\n";
            os << "enabled=" << (s.enabled ? 1 : 0) << "\n";
            os << "vehicle_mode=" << to_string(s.vehicle_mode) << "\n";
            os << "vehicle_key=" << format_hex64(s.vehicle_key) << "\n";
            os << "crew_count=" << s.crew_count << "\n";
            os << "seat_assignment=" << to_string(s.seat_assignment) << "\n";
            for (int k = 0; k < s.crew_count && k < kMaxCrewPerSlot; ++k) {
                os << "ped_archetype_" << k << "=" << s.ped_archetypes[k] << "\n";
                if (s.ped_keys[k] != 0) {
                    os << "ped_key_" << k << "=" << format_hex64(s.ped_keys[k]) << "\n";
                }
                if (s.weapon_keys[k] != 0) {
                    os << "weapon_key_" << k << "=" << format_hex64(s.weapon_keys[k]) << "\n";
                }
            }
            os << "lights_mode=" << to_string(s.lights_mode) << "\n";
            os << "siren_mode=" << to_string(s.siren_mode) << "\n";
            os << "apply_player_vehicle_mods=" << (s.apply_player_vehicle_mods ? 1 : 0) << "\n";
            os << "plate_text=" << s.plate_text << "\n";
            os << "formation_slot_role=" << s.formation_slot_role << "\n";
        }
    }
    return os.str();
}

bool parse_presets_ini(const std::string& text, std::vector<NamedPreset>& out) {
    out.clear();
    std::map<std::string, size_t> index_by_id;
    std::string active_id;
    int active_slot = -1;

    auto ensure_preset = [&](const std::string& id) -> NamedPreset& {
        auto it = index_by_id.find(id);
        if (it != index_by_id.end()) return out[it->second];
        const size_t idx = out.size();
        index_by_id[id] = idx;
        NamedPreset p;
        p.id = id;
        out.push_back(std::move(p));
        return out.back();
    };

    std::istringstream is(text);
    std::string line;
    while (std::getline(is, line)) {
        const std::string s = strip_comment(line);
        if (s.empty()) continue;

        if (s.front() == '[' && s.back() == ']') {
            const std::string sec = trim(s.substr(1, s.size() - 2));
            active_id.clear();
            active_slot = -1;
            const std::string prefix = "preset.";
            if (sec.rfind(prefix, 0) == 0) {
                const std::string rest = sec.substr(prefix.size());
                const size_t dot_slot = rest.rfind(".slot");
                if (dot_slot != std::string::npos) {
                    active_id = rest.substr(0, dot_slot);
                    active_slot = parse_int(rest.substr(dot_slot + 5), -1);
                } else {
                    active_id = rest;
                }
                if (!active_id.empty()) ensure_preset(active_id);
            }
            continue;
        }

        if (active_id.empty()) continue;
        const size_t eq = s.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(s.substr(0, eq));
        const std::string val = trim(s.substr(eq + 1));

        NamedPreset& p = ensure_preset(active_id);
        ConvoyConfig& c = p.config;

        if (active_slot >= 0 && active_slot < kMaxMenuFleetSlots) {
            if (active_slot >= static_cast<int>(c.slots.size())) {
                c.slots.resize(static_cast<size_t>(active_slot + 1));
            }
            SlotConfig& sl = c.slots[active_slot];
            if (key == "enabled") sl.enabled = parse_bool(val, sl.enabled);
            else if (key == "vehicle_mode") sl.vehicle_mode = parse_vehicle_mode(val);
            else if (key == "vehicle_key") sl.vehicle_key = parse_hex64(val);
            else if (key == "crew_count") sl.crew_count = std::max(1, std::min(kMaxCrewPerSlot, parse_int(val, sl.crew_count)));
            else if (key == "seat_assignment") sl.seat_assignment = parse_seat_assignment(val);
            else if (key == "lights_mode") sl.lights_mode = parse_lights_mode(val);
            else if (key == "siren_mode") sl.siren_mode = parse_siren_mode(val);
            else if (key == "apply_player_vehicle_mods") sl.apply_player_vehicle_mods = parse_bool(val, sl.apply_player_vehicle_mods);
            else if (key == "plate_text") sl.plate_text = val.substr(0, 12);
            else if (key == "formation_slot_role") sl.formation_slot_role = parse_int(val, sl.formation_slot_role);
            else if (key.rfind("ped_archetype_", 0) == 0) {
                const int k = parse_int(key.substr(14), -1);
                if (k >= 0 && k < kMaxCrewPerSlot) sl.ped_archetypes[k] = val;
            } else if (key.rfind("ped_key_", 0) == 0) {
                const int k = parse_int(key.substr(8), -1);
                if (k >= 0 && k < kMaxCrewPerSlot) sl.ped_keys[k] = parse_hex64(val);
            } else if (key.rfind("weapon_key_", 0) == 0) {
                const int k = parse_int(key.substr(11), -1);
                if (k >= 0 && k < kMaxCrewPerSlot) sl.weapon_keys[k] = parse_hex64(val);
            }
        } else {
            if (key == "display_name") c.display_name = val;
            else if (key == "escort_vehicle_count") c.escort_vehicle_count = std::max(0, std::min(kMaxMenuFleetSlots, parse_int(val, c.escort_vehicle_count)));
            else if (key == "total_guard_cap") c.total_guard_cap = std::max(1, std::min(kMaxGuardCap, parse_int(val, c.total_guard_cap)));
            else if (key == "spawn_distance_m") c.spawn_distance_m = parse_float(val, c.spawn_distance_m);
            else if (key == "auto_adopt_existing") c.auto_adopt_existing = parse_bool(val, c.auto_adopt_existing);
            else if (key == "formation_preset") c.formation_preset = parse_formation_preset(val);
            else if (key == "on_foot_mode") c.on_foot_mode = parse_on_foot_mode(val);
            else if (key == "min_distance_m") c.min_distance_m = parse_float(val, c.min_distance_m);
            else if (key == "lateral_offset_m") c.lateral_offset_m = parse_float(val, c.lateral_offset_m);
            else if (key == "dynamic_narrow_collapse") c.dynamic_narrow_collapse = parse_bool(val, c.dynamic_narrow_collapse);
            else if (key == "no_roads_distance_m") c.no_roads_distance_m = parse_float(val, c.no_roads_distance_m);
            else if (key == "drive_style_preset") c.drive_style_preset = parse_drive_style_preset(val);
            else if (key == "driving_style") c.driving_style = parse_uint32(val, c.driving_style);
            else if (key == "chase_follow_flags") c.chase_follow_flags = parse_uint32(val, c.chase_follow_flags);
            else if (key == "drive_style_raw_int") c.drive_style_raw_int = parse_int(val, c.drive_style_raw_int);
            else if (key == "base_cruise_speed_mps") c.base_cruise_speed_mps = parse_float(val, c.base_cruise_speed_mps);
            else if (key == "max_catchup_speed_mps") c.max_catchup_speed_mps = parse_float(val, c.max_catchup_speed_mps);
            else if (key == "match_leader_speed") c.match_leader_speed = parse_bool(val, c.match_leader_speed);
            else if (key == "limit_when_inactive") c.limit_when_inactive = parse_bool(val, c.limit_when_inactive);
            else if (key == "driver_ability") c.driver_ability = parse_float(val, c.driver_ability);
            else if (key == "driver_aggressiveness") c.driver_aggressiveness = std::max(0.0f, std::min(1.0f, parse_float(val, c.driver_aggressiveness)));
            else if (key == "trace_driving_calls") c.trace_driving_calls = parse_bool(val, c.trace_driving_calls);
            else if (key == "roe_posture") c.roe_posture = parse_roe_posture(val);
            else if (key == "all_guards_engage") c.all_guards_engage = parse_bool(val, c.all_guards_engage);
            else if (key == "friendly_fire") c.friendly_fire = parse_bool(val, c.friendly_fire);
            else if (key == "protect_story_leads") c.protect_story_leads = parse_bool(val, c.protect_story_leads);
            else if (key == "target_protected_npcs") c.target_protected_npcs = parse_bool(val, c.target_protected_npcs);
            else if (key == "confirm_kill_on_takedown") c.confirm_kill_on_takedown = parse_bool(val, c.confirm_kill_on_takedown);
            else if (key == "disembark_policy") c.disembark_policy = parse_disembark_policy(val);
            else if (key == "vehicle_driveby") c.vehicle_driveby = parse_bool(val, c.vehicle_driveby);
            else if (key == "driveby_native") c.driveby_native = (val == "shoot_at_ped") ? "shoot_at_ped" : "drive_by";
            else if (key == "chase_hostile_vehicles") c.chase_hostile_vehicles = parse_bool(val, c.chase_hostile_vehicles);
            else if (key == "veh_auto_repair") c.veh_auto_repair = parse_bool(val, c.veh_auto_repair);
            else if (key == "veh_indestructible") c.veh_indestructible = parse_bool(val, c.veh_indestructible);
            else if (key == "veh_bulletproof_tires") c.veh_bulletproof_tires = parse_bool(val, c.veh_bulletproof_tires);
            else if (key == "veh_top_speed_mod") c.veh_top_speed_mod = parse_float(val, c.veh_top_speed_mod);
            else if (key == "ped_godmode") c.ped_godmode = parse_bool(val, c.ped_godmode);
            else if (key == "ped_no_knockoff") c.ped_no_knockoff = parse_bool(val, c.ped_no_knockoff);
            else if (key == "acquire_car_enabled") c.acquire_car_enabled = parse_bool(val, c.acquire_car_enabled);
            else if (key == "acquire_car_dist_m") c.acquire_car_dist_m = parse_float(val, c.acquire_car_dist_m);
            else if (key == "ped_sprint_dist_m") c.ped_sprint_dist_m = parse_float(val, c.ped_sprint_dist_m);
            else if (key == "warp_enabled") c.warp_enabled = parse_bool(val, c.warp_enabled);
            else if (key == "warp_distance_m") c.warp_distance_m = parse_float(val, c.warp_distance_m);
            else if (key == "stuck_timeout_s") c.stuck_timeout_s = parse_float(val, c.stuck_timeout_s);
        }
    }
    return true;
}

// ---- Guard Posts INI ----------------------------------------------------------------------------

std::string serialize_posts_ini(const std::vector<GuardPostConfig>& posts) {
    std::ostringstream os;
    os << "; Convoy & Escort guard posts (heading_rad in radians)\n";
    for (const auto& gp : posts) {
        os << "\n[post." << gp.name << "]\n";
        os << "model_key=" << format_hex64(gp.model_key) << "\n";
        os << "x=" << gp.position.x << "\n";
        os << "y=" << gp.position.y << "\n";
        os << "z=" << gp.position.z << "\n";
        os << "heading_rad=" << gp.heading_rad << "\n";
        os << "radius_m=" << gp.radius_m << "\n";
        os << "weapon_key=" << format_hex64(gp.weapon_key) << "\n";
        os << "roe_posture=" << to_string(gp.roe_posture) << "\n";
    }
    return os.str();
}

bool parse_posts_ini(const std::string& text, std::vector<GuardPostConfig>& out) {
    out.clear();
    GuardPostConfig* cur = nullptr;
    std::istringstream is(text);
    std::string line;
    while (std::getline(is, line)) {
        const std::string s = strip_comment(line);
        if (s.empty()) continue;

        if (s.front() == '[' && s.back() == ']') {
            const std::string sec = trim(s.substr(1, s.size() - 2));
            if (sec.rfind("post.", 0) == 0) {
                GuardPostConfig gp;
                gp.name = sec.substr(5);
                out.push_back(std::move(gp));
                cur = &out.back();
            } else {
                cur = nullptr;
            }
            continue;
        }

        if (!cur) continue;
        const size_t eq = s.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(s.substr(0, eq));
        const std::string val = trim(s.substr(eq + 1));

        if (key == "model_key") cur->model_key = parse_hex64(val);
        else if (key == "x") cur->position.x = parse_float(val, cur->position.x);
        else if (key == "y") cur->position.y = parse_float(val, cur->position.y);
        else if (key == "z") cur->position.z = parse_float(val, cur->position.z);
        else if (key == "heading_rad") cur->heading_rad = parse_float(val, cur->heading_rad);
        else if (key == "radius_m") cur->radius_m = parse_float(val, cur->radius_m);
        else if (key == "weapon_key") cur->weapon_key = parse_hex64(val);
        else if (key == "roe_posture") cur->roe_posture = parse_roe_posture(val);
    }
    return true;
}

bool load_presets_file(const std::string& path, std::vector<NamedPreset>& out) {
    std::string text;
    if (!read_file_text(path, text)) return false;
    return parse_presets_ini(text, out);
}

bool save_presets_file(const std::string& path, const std::vector<NamedPreset>& presets) {
    return write_file_atomic(path, serialize_presets_ini(presets));
}

bool load_posts_file(const std::string& path, std::vector<GuardPostConfig>& out) {
    std::string text;
    if (!read_file_text(path, text)) return false;
    return parse_posts_ini(text, out);
}

bool save_posts_file(const std::string& path, const std::vector<GuardPostConfig>& posts) {
    return write_file_atomic(path, serialize_posts_ini(posts));
}

} // namespace convoy
