# Handoff: 2026-12-22 - UI Redesign and Driving AI Checkpoint

**Status:** Ready for Review
**Base Ref:** 095ccc4
**Architecture Synced:** Yes

## 1. Objective
Checkpoint the reorganized 2-level Kerosene UI, dynamic expandable fleet, and Rockstar-mirrored Clip A/B driving AI before opening a fresh chat.

## 2. Completed Changes (What Changed & What It Does)
- `src/convoy_types.h`, `src/preset_store.cpp`: Replaced fixed 6-slot cap with dynamic `slots` (`kDefaultFleetSlots=5`, `kFleetExpandStep=5`, `kMaxMenuFleetSlots=100`); added `TargetVehicleStatus`/`TargetVehicleView`, `driving_style=0x00110003u`, `chase_follow_flags=0x00051B7Bu`, `chase_ideal_distance_m`, and drivers-only defaults (`Passive`, `crew_count=1`).
- `src/driving_controller.{h,cpp}`, `src/vicehook_adapter.{h,cpp}`, `src/vicehook_hygiene.{h,cpp}`: Implemented Clip A ped-chained `TASK_VEHICLE_CHASE` + `SET_VEHICLE_IS_RACING(true)` and Clip B single-dispatch Chauffeur (`_0xB79C24D385DE0363`); reverted `SET_VEHICLE_IS_RACING(false)` in `revert_all()`; deleted dead `tick_catchup_drive()`.
- `src/convoy_brain.{h,cpp}`, `src/fleet_manager.{h,cpp}`, `src/combat_controller.{h,cpp}`: Migrated fleet storage to `std::vector<ConvoyUnit>`; added `expand_fleet_slots()`, `inspect_target_vehicle()`, and `set_fleet_hold()`; removed dead `CatchupDrive` FSM transition.
- `src/convoy_controller.{h,cpp}`, `src/ui_strings.{h,cpp}`, `src/ui_menu.{h,cpp}`, `src/hud_widgets.cpp`, `src/order_input.{h,cpp}`: Rebuilt UI into 2 levels (`Target Car` live preview, `Add Target Car to Fleet`, `Follow Me / Hold Position`, `Follow Distance`, expandable `Manage Fleet`, `Dismiss All Drivers`, `Advanced / Debug`), trimmed hotkeys to 3, and added the 3D target pill.
- `tests/selftest.cpp`: Updated fleet/driving tests and added `test_expandable_fleet_and_target_preview`.

## 3. Architecture Delta
- Replaced fixed 6-slot array with dynamic `std::vector<ConvoyUnit>` (`kDefaultFleetSlots=5`, `kFleetExpandStep=5`, `kMaxMenuFleetSlots=100`).
- Reorganized Kerosene UI into 2 levels with handle-free `TargetVehicleView` and 3D target pill in `hud_widgets.cpp`.
- Replaced old escort/catch-up driving path with Clip A/B driving AI and deleted `tick_catchup_drive()`.
- Added `SET_VEHICLE_IS_RACING` tracking and revert logic to `vicehook_hygiene.cpp`.

## 4. Verification Status (Harness Output Summary)
- Passed: `build\selftest.exe` (`[PASS] 13/13 tests passed (0 failed)`)
- Passed: `dumpbin /nologo /exports build\ConvoyEscort.asi` (4 Kerosene exports verified: `kerosene_addon_info`, `kerosene_addon_init`, `kerosene_addon_manifest`, `kerosene_addon_shutdown`)
- Failed / Blocked: None
- Not Run: Live GTA VI in-game verification (requires manual playtest in GTA VI `v1.0.2.1`)

## 5. Open Risks & Known Gotchas
- Unconfirmed Clip A/B hashes and flags remain documented as unconfirmed: `0x00051B7B`, `_0xA012FE5FF833DC7F`, `_0xA270090D76B26A72`, `_0x92D2F165D48A28BA`, `_0xB79C24D385DE0363`, and `_0x8604DA1A956F997C`.
- Live in-game check is pending for the 2-level menu layout, 3D target pill placement, Clip A 3-car spacing, and on-foot exit guard.
- Open Note: User wants to verify whether driverless convoy cars (no spawned driver ped) can match our working `TASK_VEHICLE_CHASE` + `SET_VEHICLE_IS_RACING` traffic weaving. Keep the working ped-driver path intact until tested side by side.

## 6. Files to Read Next (Minimal Scope)
- `/docs/architecture.md` (module boundaries and invariants)
- `src/driving_controller.cpp` (Clip A/B dispatch and ped chaining)
- `src/vicehook_adapter.cpp` (native call sequences)
- `src/fleet_manager.cpp` (hygiene revert and slot lifecycle)
- `src/convoy_types.h` (fleet constants and driving defaults)

## 7. Next Atomic Step
Verify whether driverless convoy cars (no spawned driver ped) can match our working `TASK_VEHICLE_CHASE` + `SET_VEHICLE_IS_RACING` traffic weaving side by side in-game, keeping the working ped-driver path intact until verified.
