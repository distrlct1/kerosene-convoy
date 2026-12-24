#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace convoy {

// Kerosene Addon API 1.3 & addon limits (spec.md §3.2 & §6)
constexpr const char* kAddonId      = "io.github.distrlct1.convoy-escort";
constexpr const char* kAddonName    = "Convoy & Escort";
constexpr const char* kAddonVersion = "0.1.0";

constexpr uint32_t kMaxMenuRows      = 4096;
constexpr uint32_t kMaxDropdownItems = 128;
constexpr uint32_t kMaxHudWidgets    = 16;
constexpr uint32_t kMaxDrawPrims     = 8192;
constexpr uint32_t kMaxCustomEntries = 2000;
constexpr uint32_t kMaxIdLen         = 64;
constexpr uint32_t kMaxLabelLen      = 96;
constexpr int      kDefaultFleetSlots = 5;
constexpr int      kFleetExpandStep   = 5;
constexpr int      kMaxMenuFleetSlots = 100;
constexpr int      kMaxCrewPerSlot    = 8;
constexpr int      kMaxGuardCap       = 16;

// GTA VI VM 16-byte Entity handle (matches ViceHook sdk/inc/types.h)
#pragma pack(push, 1)
struct EntityRef {
    uint64_t a = 0;
    uint64_t b = 0;

    bool valid() const noexcept { return a != 0 || b != 0; }
    bool operator==(const EntityRef& o) const noexcept { return a == o.a && b == o.b; }
    bool operator!=(const EntityRef& o) const noexcept { return !(*this == o); }
};
#pragma pack(pop)

static_assert(sizeof(EntityRef) == 16, "GTA VI EntityRef must be 16 bytes");

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

using ModelKey = uint64_t;

enum class VehicleMode : int {
    FixedModel = 0,
    MatchPlayer,
    PresetClass,
    CustomKey,
};

enum class SeatAssignment : int {
    Auto = 0,
    DriverOnly,
    FrontPair,
    FullVehicle,
    TurretPriority,
};

enum class LightsMode : int {
    Auto = 0,
    Off,
    On,
    HighBeam,
};

enum class SirenMode : int {
    Off = 0,
    LightsOnly,
    LightsAndAudio,
    CombatOnly,
    MatchPlayer,
};

enum class FormationPreset : int {
    ColumnTrail = 0,
    ColumnLead,
    WedgeV,
    FlankLeft,
    FlankRight,
    DiamondBox,
    ParallelEscort,
    FreeFollow,
    ParkAndHold,
    Count,
};

enum class OnFootMode : int {
    ParkWait = 0,
    FollowInVehicle,
    DisembarkAndFollow,
    ParkAndGuard,
    CircleArea,
};

enum class DriveStylePreset : int {
    LawfulTraffic = 0,
    EscortTactical,
    RushedChase,
    OffRoadDirect,
    StealthFollow,
    CustomFlags,
};

enum class TrafficMood : int {
    Calm = 0,
    CutUp = 1,
};

inline const char* traffic_mood_name(TrafficMood mood) noexcept {
    return (mood == TrafficMood::CutUp) ? "Cut-Up" : "Calm";
}

enum class RoePosture : int {
    Passive = 0,
    Defensive,
    Aggressive,
    MarkedOnly,
    Count,
};

enum class DisembarkPolicy : int {
    MountedOnly = 0,
    StayNearVehicle,
    FullAssault,
    NeverLeaveDriver,
};

// Verified GTA VI v1.0.2.1 weapon hashes (third_party/Kerosene/src/weapons.cpp:10,77,561-567).
constexpr uint32_t kWeaponUnarmedHash = 0x5595784Fu;
constexpr ModelKey kWeaponDriverPistolHash = 0x5875B5DCu; // Klose K17 (1-handed drive-by pistol)

// Lowercase joaat matching third_party/Kerosene/src/util.cpp:127-138.
constexpr uint32_t joaat_hash(const char* s) noexcept {
    uint32_t h = 0;
    for (; s && *s; ++s) {
        char c = *s;
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
        h += static_cast<uint8_t>(c);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}

constexpr uint32_t kCopRelGroupHash = joaat_hash("COP");

enum class CombatLoadout : int {
    Pistol = 0,
    Assault,
    Rifle,
    Shotgun,
    Smg,
    Marksman,
    Carbine,
    HeavyMg,
    Launcher,
    Count,
};

constexpr ModelKey loadout_weapon_key(CombatLoadout loadout) noexcept {
    switch (loadout) {
        case CombatLoadout::Pistol:   return 0x5875B5DCu; // Klose K17
        case CombatLoadout::Assault:  return 0x5DD5E66Du; // Kozlov KZ-59
        case CombatLoadout::Rifle:    return 0x298D4E30u; // Duke 556
        case CombatLoadout::Shotgun:  return 0x2E40179Cu; // Girardi AZ1200
        case CombatLoadout::Smg:      return 0x9B877501u; // Vom Feuer VF5
        case CombatLoadout::Marksman: return 0xF6F083A9u; // Fairview FF-50
        case CombatLoadout::Carbine:  return 0xACBF3E81u; // Hillinger M306
        case CombatLoadout::HeavyMg:  return 0xD1882243u; // AdB M350 Combat MG
        case CombatLoadout::Launcher: return 0x1FEF3CBDu; // Hauners H-AT RPG
        default:                      return 0x5DD5E66Du;
    }
}

enum class DriverStatus : int {
    None = 0,
    Spawning,
    Active,
    Dead,
    Missing,
};

enum class TargetVehicleStatus : int {
    None = 0,
    Ready,
    Locked,
    AlreadyInFleet,
    NotDriveable,
};

struct TargetVehicleView {
    TargetVehicleStatus status = TargetVehicleStatus::None;
    std::string vehicle_label;
    int existing_slot_index = -1;
    bool has_world_pos = false;
    Vec3 world_pos;
};

enum class AdoptResult : int {
    Adopted = 0,
    NoVehicleInView,
    AlreadyInConvoy,
    ConvoyFull,
    NotDriveable,
    VehicleLocked,
};

// 14-state per-unit FSM (spec.md §7.1)
enum class UnitState : int {
    Unspawned = 0,
    Spawning,
    Boarding,
    Escorting,
    FollowingOnFoot,
    Chauffeur,
    HoldingPost,
    CombatInVehicle,
    CombatOnFoot,
    StuckRecovery,
    CatchupDrive,
    CatchupWarp,
    Dismissed,
    Faulted,
};

inline const char* unit_state_tag(UnitState s) noexcept {
    switch (s) {
        case UnitState::Unspawned:       return "IDLE";
        case UnitState::Spawning:        return "SPAWN";
        case UnitState::Boarding:        return "BOARD";
        case UnitState::Escorting:       return "ESCORT";
        case UnitState::FollowingOnFoot: return "FOLLOW";
        case UnitState::Chauffeur:       return "DRIVE";
        case UnitState::HoldingPost:     return "POST";
        case UnitState::CombatInVehicle: return "COMBAT";
        case UnitState::CombatOnFoot:    return "COMBAT";
        case UnitState::StuckRecovery:   return "STUCK";
        case UnitState::CatchupDrive:    return "CATCHUP";
        case UnitState::CatchupWarp:     return "WARP";
        case UnitState::Dismissed:       return "HOLD";
        case UnitState::Faulted:         return "FAULT";
    }
    return "IDLE";
}

struct SlotConfig {
    bool enabled = false;
    VehicleMode vehicle_mode = VehicleMode::MatchPlayer;
    ModelKey vehicle_key = 0;
    int crew_count = 2;
    SeatAssignment seat_assignment = SeatAssignment::Auto;
    std::string ped_archetypes[kMaxCrewPerSlot] = {
        "PrivateSecurity", "PrivateSecurity", "PrivateSecurity", "PrivateSecurity",
        "PrivateSecurity", "PrivateSecurity", "PrivateSecurity", "PrivateSecurity"
    };
    ModelKey ped_keys[kMaxCrewPerSlot] = {};
    ModelKey weapon_keys[kMaxCrewPerSlot] = {};
    bool apply_player_vehicle_mods = false;
    std::string plate_text;
    LightsMode lights_mode = LightsMode::Auto;
    SirenMode siren_mode = SirenMode::MatchPlayer;
    int color_preset = 0;
    int livery = 0;
    int formation_slot_role = -1; // -1 = AutoFromPreset; >=0 = Phase 1 verified escort mode int
};

struct GuardPostConfig {
    std::string name;
    ModelKey model_key = 0;
    Vec3 position;
    float heading_rad = 0.0f;
    float radius_m = 10.0f;
    ModelKey weapon_key = 0;
    RoePosture roe_posture = RoePosture::Defensive;
};

struct ConvoyConfig {
    std::string display_name = "Executive Escort";

    // Fleet (§6.1)
    int escort_vehicle_count = 2;
    int total_guard_cap = 7;
    float spawn_distance_m = 12.0f;
    bool auto_adopt_existing = true;
    std::vector<SlotConfig> slots;

    // Formation & Catch-up (§6.2)
    FormationPreset formation_preset = FormationPreset::ColumnTrail;
    float min_distance_m = 8.0f;
    float lateral_offset_m = 0.0f;
    bool dynamic_narrow_collapse = true;
    OnFootMode on_foot_mode = OnFootMode::ParkWait;
    float ped_sprint_dist_m = 8.0f;
    bool acquire_car_enabled = true;
    float acquire_car_dist_m = 55.0f;
    bool warp_enabled = false;
    float warp_distance_m = 300.0f;
    float no_roads_distance_m = 25.0f;
    float stuck_timeout_s = 8.0f;
    float post_radius_m = 10.0f;

    // Driving AI (§6.3)
    float base_cruise_speed_mps = 25.0f;
    float max_catchup_speed_mps = 55.0f;
    bool match_leader_speed = true;
    bool limit_when_inactive = false;
    float driver_ability = 1.0f;
    float driver_aggressiveness = 0.8f;
    uint32_t driving_style = 0x00110003u; // Captured RydeMe fast style (omits 0x4000 speed cap); bits 0x10000/0x100000 unconfirmed.
    uint32_t chase_follow_flags = 0x00051B7Bu; // Captured Clip A TASK_VEHICLE_CHASE p2 (exact bit meanings unconfirmed).
    DriveStylePreset drive_style_preset = DriveStylePreset::EscortTactical;
    int32_t drive_style_raw_int = 0; // Editable live in Advanced/Debug for Phase 1 A/B testing
    bool flag_stop_for_vehicles = true;
    bool flag_obey_lights = false;
    bool flag_ignore_roads = false;
    bool flag_allow_wrong_way = true;
    bool horn_clear_traffic = false;
    bool chauffeur_enabled = false;
    float chauffeur_arrival_radius_m = 8.0f;
    bool trace_driving_calls = false;

    // Combat & ROE (§6.4)
    RoePosture roe_posture = RoePosture::Passive;
    bool all_guards_engage = true;
    bool friendly_fire = false;
    bool protect_story_leads = true;
    bool target_protected_npcs = true;
    bool confirm_kill_on_takedown = true;
    DisembarkPolicy disembark_policy = DisembarkPolicy::StayNearVehicle;
    bool vehicle_driveby = true;
    std::string driveby_native = "drive_by"; // INI-only: "drive_by" or "shoot_at_ped"
    bool chase_hostile_vehicles = false;
    bool weapons_holstered = false;
    CombatLoadout combat_loadout = CombatLoadout::Assault;
    float accuracy = 75.0f;
    float engagement_range_m = 60.0f;

    // Survivability & State Hygiene (§6.5)
    bool ped_godmode = false;
    float ped_health_mult = 1.5f;
    bool ped_no_knockoff = true;
    bool veh_indestructible = false;
    bool veh_auto_repair = false;
    bool veh_bulletproof_tires = true;
    float veh_top_speed_mod = 1.0f;
    bool veh_auto_replace_wrecked = false;
    float veh_replace_delay_s = 20.0f;
    bool force_field_exclude = true;

    // HUD & Audio (§6.6)
    bool hud_status_strip_enabled = true;
    bool hud_world_markers_enabled = true;
    bool hud_map_blips_enabled = true;
    bool hud_notifications_enabled = true;
    bool audio_radio_cues_enabled = false;
    float audio_cue_volume = 0.5f;

    ConvoyConfig() {
        slots.resize(kDefaultFleetSlots);
        slots[0].enabled = true;
        slots[1].enabled = true;
    }
};

struct CustomCatalogEntry {
    std::string category;
    std::string model_name;
    ModelKey key = 0; // 0 = hash name at runtime via Kerosene model_key()
};

// Enum string conversions (used by config_store & UI)
const char* to_string(VehicleMode v) noexcept;
const char* to_string(SeatAssignment v) noexcept;
const char* to_string(LightsMode v) noexcept;
const char* to_string(SirenMode v) noexcept;
const char* to_string(FormationPreset v) noexcept;
const char* to_string(OnFootMode v) noexcept;
const char* to_string(DriveStylePreset v) noexcept;
const char* to_string(RoePosture v) noexcept;
const char* to_string(DisembarkPolicy v) noexcept;
const char* to_string(CombatLoadout v) noexcept;

VehicleMode      parse_vehicle_mode(const std::string& s) noexcept;
SeatAssignment   parse_seat_assignment(const std::string& s) noexcept;
LightsMode       parse_lights_mode(const std::string& s) noexcept;
SirenMode        parse_siren_mode(const std::string& s) noexcept;
FormationPreset  parse_formation_preset(const std::string& s) noexcept;
OnFootMode       parse_on_foot_mode(const std::string& s) noexcept;
DriveStylePreset parse_drive_style_preset(const std::string& s) noexcept;
RoePosture       parse_roe_posture(const std::string& s) noexcept;
DisembarkPolicy  parse_disembark_policy(const std::string& s) noexcept;
CombatLoadout    parse_combat_loadout(const std::string& s) noexcept;

} // namespace convoy
