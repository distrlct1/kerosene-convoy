# Kerosene Convoy & Escort (`io.github.distrlct1.convoy-escort`)

Native **Kerosene Addon API 1.3** plugin (`.asi`) providing a configurable **vehicle convoy, armed escort, personal driver, and persistent bodyguard-follow system** for GTA VI offline story mode (`v1.0.2.1`, build `1794606036`).

- **License:** MIT (`LICENSE`) — clean-room implementation using only MIT-licensed `ACDevkit/Kerosene` and `0x000NULL/vicehook`.
- **No menu switch:** Runs natively inside **Kerosene** (`0.13.5+` / `0.14.1-alpha` / `0.14.2-alpha`) atop **ViceHook `0.27.0`–`0.28.1`**.
- **Current docs:** See [`docs/architecture.md`](docs/architecture.md) and [`docs/progress.md`](docs/progress.md) (and [`docs/activeContext.md`](docs/activeContext.md) for live task state).

## Current Features

- **Clip A highway cut-up weaving:** Companion chase ped chaining (`TASK_VEHICLE_CHASE`) with dynamic forward-axis pack ordering and low-speed racing hysteresis.
- **2-level Kerosene menu (15 static pages):** Live `Target Car` preview, `Add Target Car to Fleet`, `Follow Me / Hold Position`, expandable `Manage Fleet` (starts at 5 slots, expands up to 100), and `Advanced / Debug`.
- **3D target pill & HUD widgets:** Status strip, fullscreen `world_to_screen` chevrons, and a 3D target pill rendered via read-only `HudStateView` snapshots.
- **Saved Fleets (`saved_fleets.ini`):** 10 static slots with 1:1 ViceHook part cloning (`getVehicleParts` / `addVehiclePart` / `removeVehiclePart`), optional custom names, and non-destructive `Replace` vs `Merge` spawning.
- **Split protection toggles:** Separate `Bulletproof Tires`, `Auto-Repair` (throttled for real damage only), and `Indestructible` toggles in `Advanced / Debug`, each saving to the active preset.
- **Wasted / Busted fade regroup:** Pauses spawning and chase tasks during screen fades, then regroups surviving vehicles with same-level parked-car spot replacement (2.5 m Z filter) and roadside lineup fallback.

## Architecture

| Module | Purpose |
| --- | --- |
| `src/convoy_types.{h,cpp}` | Shared types, 16-byte `EntityRef`, 64-bit `ModelKey`, config structs, dynamic `slots`, enum strings |
| `src/convoy_math.{h,cpp}` | Pure radian formation offsets, narrow-road collapse, and proportional speed-matching |
| `src/diagnostics.{h,cpp}` | Bounded, rate-limited in-memory diagnostic ring buffer (`Diagnostics`) |
| `src/driving_trace.{h,cpp}` | Toggleable, throttled, size-capped `convoy_trace.log` writer (`DrivingCallRecorder`) |
| `src/file_io.{h,cpp}` | Atomic file writes (`MoveFileExW` / rename), UTF-8 wide-path conversion, text file reads |
| `src/preset_store.{h,cpp}` | INI serialization and load/save for `convoy_presets.ini` and `posts.ini` |
| `src/saved_fleet_store.{h,cpp}` | Persists 10 fixed `saved_fleets.ini` slots (`model_key`, `vehicle_label`, `custom_name`, 32-bit `parts`) |
| `src/catalog_loader.{h,cpp}` | Custom `vehicles.txt` / `peds.txt` parser capped at 2,000 entries per category |
| `src/native_adapter.h` | Abstract `INativeAdapter` interface, `Phase1Constants`, `PlayerSnapshot`, `SpawnPollStatus` |
| `src/vehicle_catalog.{h,cpp}` | Resolves `ModelKey` to display name via ViceHook `catalogGet("vehicle")` plus Kerosene text fallbacks |
| `src/vicehook_spawner.{h,cpp}` | Async Kerosene `post_job` worker-fiber vehicle/ped spawning, `delete_entity`, `resolve_model_key` |
| `src/vicehook_hygiene.{h,cpp}` | Tracks and reverts durability, speed, knock-off, repair, and `SET_VEHICLE_IS_RACING` state |
| `src/vicehook_adapter.{h,cpp}` | Concrete `ViceHookNativeAdapter` composing catalog, spawner, hygiene, and ViceHook natives |
| `src/convoy_unit.h` | Runtime `ConvoyUnit` and `ActiveDriveKind` structs |
| `src/spawn_manager.{h,cpp}` | Frame-sliced async spawn queue with monotonic `generation_id` cancellation and late-arrival cleanup |
| `src/driving_controller.{h,cpp}` | Clip A chase chaining with dynamic `pack_order_`, Clip B waypoint drive, stuck/warp recovery |
| `src/combat_controller.{h,cpp}` | Threat scan, ROE/story-lead filtering, on-foot follow, combat/drive-by, tactical orders |
| `src/fleet_manager.{h,cpp}` | Deploy, dismiss, reset, `adopt_closest_vehicle`, `remove_driver`, `regroup_surviving_units_near` |
| `src/convoy_brain.{h,cpp}` | Top-level 14-state FSM coordinator with round-robin ticks and fade/Wasted regroup |
| `src/convoy_controller.{h,cpp}` | Strict UI-to-domain facade exposing handle-free snapshots (`FleetSlotView`, `HudStateView`, `TargetVehicleView`) |
| `src/ui_strings.{h,cpp}` | `localize()`, `driver_status_text()`, label truncation, and toast formatters |
| `src/ui_menu.{h,cpp}` | 2-level Kerosene menu with 15 static pages (root, `Manage Fleet`, `Advanced / Debug`, `Saved Fleets`) |
| `src/hud_widgets.{h,cpp}` | Status strip, fullscreen `world_to_screen` chevrons, and 3D target pill |
| `src/order_input.{h,cpp}` | 3 drivers-only conflict-free Kerosene API 1.3 hotkey registrations and dispatch |
| `src/addon_entry.cpp` | `KEROSENE_ADDON_MANIFEST`, `kerosene_addon_info`, `kerosene_addon_init`, `kerosene_addon_shutdown` |

## Setup & Build (Windows x64 / MSVC)

1. Fetch the MIT-licensed upstream SDKs into `third_party/`:
   ```powershell
   powershell -ExecutionPolicy Bypass -File scripts\fetch_sdks.ps1
   ```
2. Run the full verification pass (UI boundary check, build, `build\selftest.exe`, and 4 Kerosene export checks):
   ```powershell
   powershell -ExecutionPolicy Bypass -File scripts\verify.ps1
   ```

## Installation

Copy `build\ConvoyEscort.asi` next to `Kerosene.asi` and **one** `ViceHook.dll` inside your launcher's `mods\` folder. Do **not** install duplicate `ViceHook.dll` files.

## Verification & Documentation

- Run `powershell -ExecutionPolicy Bypass -File scripts\verify.ps1` after any change to confirm UI isolation, build status, `build\selftest.exe` results, and exported Kerosene hooks.
- See [`docs/architecture.md`](docs/architecture.md) for the module responsibility map and invariants.
- See [`docs/progress.md`](docs/progress.md) for completed milestones, active status, and known gaps.
