#include "config_store.h"

#include <algorithm>
#include <cctype>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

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

#ifdef _WIN32
std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &w[0], n);
    return w;
}
#endif

} // namespace

// ---- Enum string tables -------------------------------------------------------------------------

const char* to_string(VehicleMode v) noexcept {
    switch (v) {
        case VehicleMode::FixedModel:  return "FixedModel";
        case VehicleMode::MatchPlayer: return "MatchPlayer";
        case VehicleMode::PresetClass: return "PresetClass";
        case VehicleMode::CustomKey:   return "CustomKey";
    }
    return "MatchPlayer";
}

const char* to_string(SeatAssignment v) noexcept {
    switch (v) {
        case SeatAssignment::Auto:           return "Auto";
        case SeatAssignment::DriverOnly:     return "DriverOnly";
        case SeatAssignment::FrontPair:      return "FrontPair";
        case SeatAssignment::FullVehicle:    return "FullVehicle";
        case SeatAssignment::TurretPriority: return "TurretPriority";
    }
    return "Auto";
}

const char* to_string(LightsMode v) noexcept {
    switch (v) {
        case LightsMode::Auto:     return "Auto";
        case LightsMode::Off:      return "Off";
        case LightsMode::On:       return "On";
        case LightsMode::HighBeam: return "HighBeam";
    }
    return "Auto";
}

const char* to_string(SirenMode v) noexcept {
    switch (v) {
        case SirenMode::Off:            return "Off";
        case SirenMode::LightsOnly:     return "LightsOnly";
        case SirenMode::LightsAndAudio: return "LightsAndAudio";
        case SirenMode::CombatOnly:     return "CombatOnly";
        case SirenMode::MatchPlayer:    return "MatchPlayer";
    }
    return "MatchPlayer";
}

const char* to_string(FormationPreset v) noexcept {
    switch (v) {
        case FormationPreset::ColumnTrail:    return "ColumnTrail";
        case FormationPreset::ColumnLead:     return "ColumnLead";
        case FormationPreset::WedgeV:         return "WedgeV";
        case FormationPreset::FlankLeft:      return "FlankLeft";
        case FormationPreset::FlankRight:     return "FlankRight";
        case FormationPreset::DiamondBox:     return "DiamondBox";
        case FormationPreset::ParallelEscort: return "ParallelEscort";
        case FormationPreset::FreeFollow:     return "FreeFollow";
        case FormationPreset::ParkAndHold:    return "ParkAndHold";
        default:                              return "ColumnTrail";
    }
}

const char* to_string(OnFootMode v) noexcept {
    switch (v) {
        case OnFootMode::ParkWait:           return "ParkWait";
        case OnFootMode::FollowInVehicle:    return "FollowInVehicle";
        case OnFootMode::DisembarkAndFollow: return "DisembarkAndFollow";
        case OnFootMode::ParkAndGuard:       return "ParkAndGuard";
        case OnFootMode::CircleArea:         return "CircleArea";
    }
    return "ParkWait";
}

const char* to_string(DriveStylePreset v) noexcept {
    switch (v) {
        case DriveStylePreset::LawfulTraffic:  return "LawfulTraffic";
        case DriveStylePreset::EscortTactical: return "EscortTactical";
        case DriveStylePreset::RushedChase:    return "RushedChase";
        case DriveStylePreset::OffRoadDirect:  return "OffRoadDirect";
        case DriveStylePreset::StealthFollow:  return "StealthFollow";
        case DriveStylePreset::CustomFlags:    return "CustomFlags";
    }
    return "EscortTactical";
}

const char* to_string(RoePosture v) noexcept {
    switch (v) {
        case RoePosture::Passive:    return "Passive";
        case RoePosture::Defensive:  return "Defensive";
        case RoePosture::Aggressive: return "Aggressive";
        case RoePosture::MarkedOnly: return "MarkedOnly";
        default:                     return "Defensive";
    }
}

const char* to_string(DisembarkPolicy v) noexcept {
    switch (v) {
        case DisembarkPolicy::MountedOnly:      return "MountedOnly";
        case DisembarkPolicy::StayNearVehicle:  return "StayNearVehicle";
        case DisembarkPolicy::FullAssault:      return "FullAssault";
        case DisembarkPolicy::NeverLeaveDriver: return "NeverLeaveDriver";
    }
    return "StayNearVehicle";
}

VehicleMode parse_vehicle_mode(const std::string& s) noexcept {
    if (s == "FixedModel")  return VehicleMode::FixedModel;
    if (s == "PresetClass") return VehicleMode::PresetClass;
    if (s == "CustomKey")   return VehicleMode::CustomKey;
    return VehicleMode::MatchPlayer;
}

SeatAssignment parse_seat_assignment(const std::string& s) noexcept {
    if (s == "DriverOnly")     return SeatAssignment::DriverOnly;
    if (s == "FrontPair")      return SeatAssignment::FrontPair;
    if (s == "FullVehicle")    return SeatAssignment::FullVehicle;
    if (s == "TurretPriority") return SeatAssignment::TurretPriority;
    return SeatAssignment::Auto;
}

LightsMode parse_lights_mode(const std::string& s) noexcept {
    if (s == "Off")      return LightsMode::Off;
    if (s == "On")       return LightsMode::On;
    if (s == "HighBeam") return LightsMode::HighBeam;
    return LightsMode::Auto;
}

SirenMode parse_siren_mode(const std::string& s) noexcept {
    if (s == "Off")            return SirenMode::Off;
    if (s == "LightsOnly")     return SirenMode::LightsOnly;
    if (s == "LightsAndAudio") return SirenMode::LightsAndAudio;
    if (s == "CombatOnly")     return SirenMode::CombatOnly;
    return SirenMode::MatchPlayer;
}

FormationPreset parse_formation_preset(const std::string& s) noexcept {
    if (s == "ColumnLead")     return FormationPreset::ColumnLead;
    if (s == "WedgeV")         return FormationPreset::WedgeV;
    if (s == "FlankLeft")      return FormationPreset::FlankLeft;
    if (s == "FlankRight")     return FormationPreset::FlankRight;
    if (s == "DiamondBox")     return FormationPreset::DiamondBox;
    if (s == "ParallelEscort") return FormationPreset::ParallelEscort;
    if (s == "FreeFollow")     return FormationPreset::FreeFollow;
    if (s == "ParkAndHold")    return FormationPreset::ParkAndHold;
    return FormationPreset::ColumnTrail;
}

OnFootMode parse_on_foot_mode(const std::string& s) noexcept {
    if (s == "FollowInVehicle")    return OnFootMode::FollowInVehicle;
    if (s == "DisembarkAndFollow") return OnFootMode::DisembarkAndFollow;
    if (s == "ParkAndGuard")       return OnFootMode::ParkAndGuard;
    if (s == "CircleArea")         return OnFootMode::CircleArea;
    return OnFootMode::ParkWait;
}

DriveStylePreset parse_drive_style_preset(const std::string& s) noexcept {
    if (s == "LawfulTraffic") return DriveStylePreset::LawfulTraffic;
    if (s == "RushedChase")   return DriveStylePreset::RushedChase;
    if (s == "OffRoadDirect") return DriveStylePreset::OffRoadDirect;
    if (s == "StealthFollow") return DriveStylePreset::StealthFollow;
    if (s == "CustomFlags")   return DriveStylePreset::CustomFlags;
    return DriveStylePreset::EscortTactical;
}

RoePosture parse_roe_posture(const std::string& s) noexcept {
    if (s == "Passive")    return RoePosture::Passive;
    if (s == "Aggressive") return RoePosture::Aggressive;
    if (s == "MarkedOnly") return RoePosture::MarkedOnly;
    return RoePosture::Defensive;
}

DisembarkPolicy parse_disembark_policy(const std::string& s) noexcept {
    if (s == "MountedOnly")      return DisembarkPolicy::MountedOnly;
    if (s == "FullAssault")      return DisembarkPolicy::FullAssault;
    if (s == "NeverLeaveDriver") return DisembarkPolicy::NeverLeaveDriver;
    return DisembarkPolicy::StayNearVehicle;
}

// ---- File I/O -----------------------------------------------------------------------------------

bool write_file_atomic(const std::string& path, const std::string& content) {
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
        out.flush();
        if (!out) return false;
    }
#ifdef _WIN32
    const std::wstring wtmp = utf8_to_wide(tmp);
    const std::wstring wdst = utf8_to_wide(path);
    if (!MoveFileExW(wtmp.c_str(), wdst.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(wtmp.c_str());
        return false;
    }
    return true;
#else
    return std::rename(tmp.c_str(), path.c_str()) == 0;
#endif
}

bool read_file_text(const std::string& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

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
        os << "drive_style_raw_int=" << c.drive_style_raw_int << "\n";
        os << "base_cruise_speed_mps=" << c.base_cruise_speed_mps << "\n";
        os << "max_catchup_speed_mps=" << c.max_catchup_speed_mps << "\n";
        os << "match_leader_speed=" << (c.match_leader_speed ? 1 : 0) << "\n";
        os << "limit_when_inactive=" << (c.limit_when_inactive ? 1 : 0) << "\n";
        os << "driver_ability=" << c.driver_ability << "\n";
        os << "driver_aggressiveness=" << c.driver_aggressiveness << "\n";
        os << "roe_posture=" << to_string(c.roe_posture) << "\n";
        os << "all_guards_engage=" << (c.all_guards_engage ? 1 : 0) << "\n";
        os << "friendly_fire=" << (c.friendly_fire ? 1 : 0) << "\n";
        os << "protect_story_leads=" << (c.protect_story_leads ? 1 : 0) << "\n";
        os << "target_protected_npcs=" << (c.target_protected_npcs ? 1 : 0) << "\n";
        os << "confirm_kill_on_takedown=" << (c.confirm_kill_on_takedown ? 1 : 0) << "\n";
        os << "disembark_policy=" << to_string(c.disembark_policy) << "\n";
        os << "vehicle_driveby=" << (c.vehicle_driveby ? 1 : 0) << "\n";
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

        for (int i = 0; i < kMaxEscortSlots; ++i) {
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

        if (active_slot >= 0 && active_slot < kMaxEscortSlots) {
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
            else if (key == "escort_vehicle_count") c.escort_vehicle_count = std::max(0, std::min(kMaxEscortSlots, parse_int(val, c.escort_vehicle_count)));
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
            else if (key == "drive_style_raw_int") c.drive_style_raw_int = parse_int(val, c.drive_style_raw_int);
            else if (key == "base_cruise_speed_mps") c.base_cruise_speed_mps = parse_float(val, c.base_cruise_speed_mps);
            else if (key == "max_catchup_speed_mps") c.max_catchup_speed_mps = parse_float(val, c.max_catchup_speed_mps);
            else if (key == "match_leader_speed") c.match_leader_speed = parse_bool(val, c.match_leader_speed);
            else if (key == "limit_when_inactive") c.limit_when_inactive = parse_bool(val, c.limit_when_inactive);
            else if (key == "driver_ability") c.driver_ability = parse_float(val, c.driver_ability);
            else if (key == "driver_aggressiveness") c.driver_aggressiveness = parse_float(val, c.driver_aggressiveness);
            else if (key == "roe_posture") c.roe_posture = parse_roe_posture(val);
            else if (key == "all_guards_engage") c.all_guards_engage = parse_bool(val, c.all_guards_engage);
            else if (key == "friendly_fire") c.friendly_fire = parse_bool(val, c.friendly_fire);
            else if (key == "protect_story_leads") c.protect_story_leads = parse_bool(val, c.protect_story_leads);
            else if (key == "target_protected_npcs") c.target_protected_npcs = parse_bool(val, c.target_protected_npcs);
            else if (key == "confirm_kill_on_takedown") c.confirm_kill_on_takedown = parse_bool(val, c.confirm_kill_on_takedown);
            else if (key == "disembark_policy") c.disembark_policy = parse_disembark_policy(val);
            else if (key == "vehicle_driveby") c.vehicle_driveby = parse_bool(val, c.vehicle_driveby);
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

// ---- Custom Catalog Loader (vehicles.txt / peds.txt) --------------------------------------------

size_t parse_custom_catalog_txt(const std::string& text, std::vector<CustomCatalogEntry>& out) {
    out.clear();
    std::map<std::string, size_t> count_by_cat;
    std::istringstream is(text);
    std::string line;
    while (std::getline(is, line)) {
        const std::string s = strip_comment(line);
        if (s.empty() || s.front() == '#') continue;

        const size_t p1 = s.find('|');
        if (p1 == std::string::npos) continue;
        const size_t p2 = s.find('|', p1 + 1);

        CustomCatalogEntry e;
        e.category = trim(s.substr(0, p1));
        if (e.category.empty()) e.category = "Other";
        if (p2 == std::string::npos) {
            e.model_name = trim(s.substr(p1 + 1));
            e.key = 0;
        } else {
            e.model_name = trim(s.substr(p1 + 1, p2 - p1 - 1));
            e.key = parse_hex64(s.substr(p2 + 1));
        }
        if (e.model_name.empty()) continue;

        size_t& cat_count = count_by_cat[e.category];
        if (cat_count >= kMaxCustomEntries) continue;
        ++cat_count;
        out.push_back(std::move(e));
    }
    return out.size();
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
        {"convoy.survive",    "Survivability & Hygiene"},
        {"convoy.hud",        "HUD & Audio"},
        {"convoy.hotkeys",    "Hotkeys & Orders"},
        {"convoy.debug",      "Advanced / Debug"},
        {"convoy.reset_all",  "Reset & Revert All Flags"},
    };
    for (const auto& e : kEn) {
        if (std::strcmp(e.k, key) == 0) return e.v;
    }
    return key;
}

} // namespace convoy
