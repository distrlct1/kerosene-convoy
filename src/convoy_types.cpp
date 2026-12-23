#include "convoy_types.h"

namespace convoy {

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

const char* to_string(CombatLoadout v) noexcept {
    switch (v) {
        case CombatLoadout::Pistol:   return "Pistol";
        case CombatLoadout::Assault:  return "Assault";
        case CombatLoadout::Rifle:    return "Rifle";
        case CombatLoadout::Shotgun:  return "Shotgun";
        case CombatLoadout::Smg:      return "Smg";
        case CombatLoadout::Marksman: return "Marksman";
        case CombatLoadout::Carbine:  return "Carbine";
        case CombatLoadout::HeavyMg:  return "HeavyMg";
        case CombatLoadout::Launcher: return "Launcher";
        default:                      return "Assault";
    }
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

CombatLoadout parse_combat_loadout(const std::string& s) noexcept {
    if (s == "Pistol")   return CombatLoadout::Pistol;
    if (s == "Rifle")    return CombatLoadout::Rifle;
    if (s == "Shotgun")  return CombatLoadout::Shotgun;
    if (s == "Smg")      return CombatLoadout::Smg;
    if (s == "Marksman") return CombatLoadout::Marksman;
    if (s == "Carbine")  return CombatLoadout::Carbine;
    if (s == "HeavyMg")  return CombatLoadout::HeavyMg;
    if (s == "Launcher") return CombatLoadout::Launcher;
    return CombatLoadout::Assault;
}

} // namespace convoy
