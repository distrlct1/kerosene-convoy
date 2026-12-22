# Architecture (v0.0.1)

## System Data Flow
1. Kerosene loads `ConvoyEscort.asi` and calls `kerosene_addon_info` and `kerosene_addon_init` in `src/addon_entry.cpp`.
2. `addon_entry.cpp` loads `convoy_presets.ini` and custom catalogs via `preset_store.cpp`, `catalog_loader.cpp`, and `file_io.cpp`, then wires all modules.
3. `ui_menu.cpp`, `hud_widgets.cpp`, and `order_input.cpp` read handle-free snapshots and call high-level actions on `convoy_controller.cpp`.
4. `convoy_controller.cpp` translates UI actions and setters into `convoy_brain.cpp` calls and `preset_store.cpp` saves.
5. `convoy_brain.cpp` calls `driving_controller.cpp::update_pack_order()` once per tick, then ticks one unit per frame round-robin through the 14-state FSM.
6. `spawn_manager.cpp` dispatches async requests and deletes canceled late-arriving entities.
7. `vicehook_adapter.cpp` implements `INativeAdapter` by composing `vehicle_catalog.cpp`, `vicehook_spawner.cpp`, and `vicehook_hygiene.cpp`.

## Module Responsibility Map (What Does What)

| Path | Owns / Does | Inputs -> Outputs | Depends On | Do Not Put Here |
| :--- | :--- | :--- | :--- | :--- |
| `src/convoy_types.{h,cpp}` | Shared types, constants, `EntityRef`, `Vec3`, `ModelKey`, config structs, dynamic `slots` (`kDefaultFleetSlots=5`, `kFleetExpandStep=5`, `kMaxMenuFleetSlots=100`), `TargetVehicleStatus`/`TargetVehicleView`, `chase_follow_flags`, `DriverStatus`, `AdoptResult`, enum strings. | None -> shared types | Standard library only | File I/O, INI parsing, GTA natives, UI text |
| `src/convoy_math.{h,cpp}` | Radian angle math, formation offsets, narrow collapse, speed-matching ramp. | Formation params -> `Vec3` / `float` | `convoy_types.h` | Game state, entity handles, I/O, UI |
| `src/diagnostics.{h,cpp}` | Bounded, rate-limited in-memory diagnostic ring buffer (`Diagnostics`). | Log events -> ring / sink | Standard library only | Disk file I/O, trace logs, GTA natives |
| `src/driving_trace.{h,cpp}` | Toggleable, throttled, size-capped `convoy_trace.log` writer and 1 Hz heartbeats (`DrivingCallRecorder`). | Drive call events -> capped trace file | Standard library only | In-memory log ring, INI parsing, GTA natives |
| `src/file_io.{h,cpp}` | Atomic file write (`MoveFileExW` / rename), UTF-8 wide-path conversion, text file read. | Path / content -> file I/O result | STL / Win32 only | INI schemas, catalog rules, UI strings |
| `src/preset_store.{h,cpp}` | INI serialization, parsing, and load/save for `convoy_presets.ini` and `posts.ini`. | INI text -> `NamedPreset` / `GuardPostConfig` | `convoy_types.h`, `file_io.h` | Enum tables, Win32 file I/O, `.txt` catalogs, UI text |
| `src/catalog_loader.{h,cpp}` | Custom `vehicles.txt` / `peds.txt` parser with `kMaxCustomEntries` (2,000/category) cap. | Catalog text -> `CustomCatalogEntry` | `convoy_types.h` | INI parsing, Win32 I/O, GTA natives, UI text |
| `src/native_adapter.h` | Abstract `INativeAdapter` interface, `Phase1Constants`, `PlayerSnapshot`, `SpawnPollStatus`. | Contract only | `convoy_types.h`, `diagnostics.h` | ViceHook/Kerosene SDK headers, concrete code |
| `src/vehicle_catalog.{h,cpp}` | Resolves `ModelKey -> display name` via lazy-retried ViceHook `catalogGet("vehicle")` JSON plus Kerosene `vehicles.txt` / `vehicles_captured.txt` fallback. | `ModelKey` -> display string | `convoy_types.h`, `file_io.h`, optional ViceHook SDK | Spawning, driving tasks, hygiene tracking, UI |
| `src/vicehook_spawner.{h,cpp}` | Async Kerosene `post_job` worker-fiber vehicle/ped spawning, `delete_entity`, `resolve_model_key`. | Spawn request -> `EntityRef` | `convoy_types.h`, `native_adapter.h`, SDKs | World queries, driving tasks, hygiene tracking |
| `src/vicehook_hygiene.{h,cpp}` | Tracks modified vehicles, peds, and blips; applies durability/speed/knockoff/repair, `SET_VEHICLE_IS_RACING`, and `revert_all()`. | Entity + flag -> reverted native state | `convoy_types.h`, ViceHook SDK | Spawning, driving tasks, JSON parsing, UI |
| `src/vicehook_adapter.{h,cpp}` | Concrete `ViceHookNativeAdapter` for world queries, lock checks, and driving/combat natives. | Adapter calls -> ViceHook natives | `native_adapter.h`, catalog, spawner, hygiene, SDKs | JSON parsing, spawn workers, hygiene lists, UI |
| `src/convoy_unit.h` | Runtime `ConvoyUnit` and `ActiveDriveKind` structs. | None -> unit state struct | `convoy_types.h` | Native calls, UI formatting, FSM methods |
| `src/spawn_manager.{h,cpp}` | Frame-sliced async spawn queue with monotonic `generation_id` cancellation. | Spawn requests -> `SpawnResult` | `convoy_types.h`, `native_adapter.h` | FSM transitions, Kerosene API calls, UI |
| `src/driving_controller.{h,cpp}` | Clip A companion chase (`TASK_VEHICLE_CHASE` ped chaining with dynamic forward-axis `pack_order_` and hysteresis swaps), Clip B waypoint drive (`_0xB79C24D385DE0363`), fallback escort/follow, stuck/warp AI, trace calls. | Unit + player -> drive natives | `convoy_unit.h`, `convoy_math.h`, `native_adapter.h`, `driving_trace.h` | Spawning, adoption, combat ROE, INI, UI |
| `src/combat_controller.{h,cpp}` | Threat scan, ROE/story-lead filtering, on-foot follow, combat/drive-by, tactical orders. | Unit + threat -> combat/order natives | `convoy_unit.h`, `convoy_math.h`, `driving_controller.h`, `native_adapter.h`, `diagnostics.h`, `driving_trace.h` | Spawning, adoption, INI, UI |
| `src/fleet_manager.{h,cpp}` | Deploy, dismiss, reset, `adopt_closest_vehicle`, `remove_driver`, spawn results, hygiene, live sync. | Fleet commands -> slot mutations | `convoy_unit.h`, `convoy_math.h`, `driving_controller.h`, `spawn_manager.h`, `native_adapter.h`, `diagnostics.h`, `driving_trace.h` | Driving math, combat targeting, INI, UI formatting |
| `src/convoy_brain.{h,cpp}` | Top-level 14-state FSM coordinator, calls `update_pack_order()` / `clear_pack_order()`, round-robin tick loop, `pack_order()` and marker queries. | `dt_s`, `now_s` -> delegated ticks | `convoy_unit.h`, `fleet_manager.h`, `driving_controller.h`, `combat_controller.h`, `spawn_manager.h`, `diagnostics.h`, `driving_trace.h`, `native_adapter.h` | Kerosene UI API, UI text, INI persistence, raw natives |
| `src/convoy_controller.{h,cpp}` | Strict UI-to-domain facade with handle-free snapshots (`FleetSlotView`, `HudStateView`, `TargetVehicleView`), actions (`expand_fleet_slots`, `set_fleet_hold`), setters, and preset save. | UI calls -> brain / `preset_store` | `.h`: `convoy_types.h` only; `.cpp`: `convoy_brain.h`, `preset_store.h` | Kerosene menu/HUD/hotkey APIs, raw natives, FSM logic |
| `src/ui_strings.{h,cpp}` | `localize()`, `driver_status_text()`, `truncate_ui_label()`, fleet row and adopt toast formatters. | Enums / strings -> display strings | `convoy_types.h` | File I/O, INI parsing, GTA natives, `EntityRef` |
| `src/ui_menu.{h,cpp}` | 2-level Kerosene menu (`Target Car` live preview, `Add Target Car to Fleet`, `Follow Me / Hold Position`, expandable `Manage Fleet`, `Dismiss All Drivers`, `Advanced / Debug`). | UI events -> `ConvoyController` | `convoy_controller.h`, `ui_strings.h`, `order_input.h`, `kerosene_addon.h` | Direct natives, INI files, `EntityRef`, `ConvoyBrain` |
| `src/hud_widgets.{h,cpp}` | Status strip, fullscreen `world_to_screen` chevrons, and 3D target pill from read-only `HudStateView`. | `HudStateView` -> Kerosene draw calls | `convoy_controller.h`, `kerosene_addon.h` | Direct natives, `INativeAdapter`, `EntityRef`, mutations |
| `src/order_input.{h,cpp}` | 3 drivers-only conflict-free Kerosene hotkey registrations, rows, and dispatch. | Hotkey events -> `ConvoyController` | `convoy_controller.h`, `ui_strings.h`, `diagnostics.h`, `kerosene_addon.h` | Direct natives, INI files, `EntityRef`, fleet mutation |
| `src/addon_entry.cpp` | Exports Kerosene API 1.3 lifecycle hooks, loads data, wires modules, pumps tick/events. | `KeroseneApiV1` -> initialized runtime | All layer modules | FSM logic, driving AI, INI internals, raw native hashes |
| `tests/selftest.cpp` | Tests math, storage, spawn cancel, FSM, fleet stress, and UI controller isolation via mock adapter. | Test assertions -> pass/fail summary, exit 0/1 | Pure `src/*` modules (Layers 0–4 + `ui_strings`) | Live ViceHook SDK headers |
| `build.bat` | Generates `ViceHook.lib`, builds `selftest.exe` and `.asi`, runs `selftest.exe` in step `[4/4]`. | Repo files -> built binaries + test gate | MSVC x64, SDKs | Game runtime logic |
| `scripts/verify.ps1` | Runs UI boundary guard, `build.bat`, and `.asi` export check in one command. | Repo files -> PASS/FAIL exit code | PowerShell, MSVC, `dumpbin` | Runtime game logic |
| `scripts/collect_trace.{ps1,bat}` | Connects to `\\.\pipe\ViceHook` to record Phase 1 traces into `phase1_report.txt`. | Live pipe -> `phase1_report.txt` | ViceHook `[pipe] on = 1` | Source edits |
| `scripts/capture_game_driving_ai.{ps1,bat}` | Runs two targeted 20-native `trace` clips via `ViceConsole.run`, verifies `ViceConsole.log`, and writes `trace_args_follow.log` and `trace_args_rydeme.log`. | User trigger -> split arg logs | ViceHook `ViceConsole.run` | Addon C++ edits |
| `scripts/capture_trace_count.{ps1,bat}` | Runs two separate `trace count` clips via `ViceConsole.run` and splits results into `trace_count_follow.log` and `trace_count_rydeme.log`. | User trigger -> split count logs | ViceHook `ViceConsole.run` | Addon C++ edits |
| `scripts/probe_matrix.{ps1,bat}` | Runs P0-P8 live ViceHook pipe probes with pre-call crash logging. | Live pipe -> `convoy_probe_results.txt` | ViceHook `[pipe] on = 1` | Source edits |

## Invariants
- Store every GTA VI entity as a 16-byte `EntityRef` (never `int` or `uint32_t`).
- Store every model key as a 64-bit `uint64_t` `ModelKey`.
- Compute all headings and formation rotations in radians; convert degrees only at UI edges.
- Call `api->spawn_vehicle` and `api->spawn_ped` only inside `post_job` worker fibers.
- Cancel in-flight spawns via monotonic `generation_id` and delete late-arriving entities.
- Revert `veh_indestructible`, `veh_top_speed_mod`, `ped_no_knockoff`, and `SET_VEHICLE_IS_RACING` on dismiss, reset, and shutdown.
- Keep UI files (`ui_menu`, `hud_widgets`, `order_input`, `ui_strings`) strictly free of `EntityRef`, GTA natives, INI I/O, and simulation internals.

## Update Log
- `v0.0.1` (`2026-12-22`): Split `Protect Escort Cars` into `Bulletproof Tires`, `Auto-Repair` (`1.5 s` throttle, engine/body/petrol `< 999.0f`), and `Indestructible` (one-time `SET_VEHICLE_FIXED` on enable/adopt) with preset save. Added plain-English Manage Fleet slot descriptions. Fixed `VehicleCatalog` lazy retry on empty `catalogGet` responses and added Kerosene `vehicles.txt` / `vehicles_captured.txt` fallback.
- `v0.0.1` (`2026-12-22`): Added Wasted safety stop and `spawner_.tick()` gate behind `player.valid && player.alive` in `convoy_brain.cpp`, exposed `Indestructible Cars` toggle in `ui_menu.cpp` (live sync + preset save via `set_veh_indestructible()`), and added low-speed racing hysteresis (`< 4.0 m/s` off, `>= 7.0 m/s` on) inside `driving_controller.cpp`.
- `v0.0.1` (`2026-12-22`): Added dynamic forward-axis `pack_order_` chaining in `DrivingController` (prune inactive/holding slots immediately, swap adjacent slots only at `speed >= 5.0 m/s`, `lead > 6.0 m`, `cooldown >= 1.5 s`, relink all active slots on dropout, clear on dismiss/reset). Deleted dead `Follow Distance` menu item from `ui_menu.cpp` while keeping `min_distance_m` INI/fallback compatibility.
- `v0.0.1` (`2026-12-22`): Fixed Dismiss All / Remove Driver / Hold cleanup (`stop_companion_chase` clears ped and vehicle tasks, reverts racing flag, resets drive tracking), reset `fleet_holding_` in `reset_all()`, added post-dismiss diagnostic log line (`ViceHook.log`), and wired `min_distance_m` (`Close=1.0f`) directly to Clip A `SET_TASK_VEHICLE_CHASE_IDEAL_PURSUIT_DISTANCE` on dispatch and live change. Removed `chase_ideal_distance_m`.
- `v0.0.1` (`2026-12-22`): Simplified UI to 2 levels (`Target Car` live preview + `Add Target Car to Fleet`, `Fleet Order`, `Follow Distance`, `Manage Fleet`, `Dismiss All Drivers`, `Advanced / Debug`). Made fleet dynamic (default 5 slots, `Add 5 Slots` button up to 100 menu rows), switched defaults to drivers-only (`Passive`, `crew_count=1`), moved `Spawn Default Convoy (Debug)` under `Advanced / Debug`, trimmed hotkeys to 3, and added 3D target pill to `hud_widgets.cpp`.
- `v0.0.1` (`2026-12-22`): Mirrored Rockstar Clip A (`TASK_VEHICLE_CHASE` + `0x00051B7B` + `SET_VEHICLE_IS_RACING`) for single-file ped chaining and Clip B (`_0xB79C24D385DE0363` + `0x00110003`) for Chauffeur; reverted `SET_VEHICLE_IS_RACING` in `vicehook_hygiene.cpp`; deleted dead `tick_catchup_drive()`.
- `v0.0.1` (`2026-12-22`): Updated `scripts/capture_game_driving_ai.ps1` to a 20-native targeted filter with split `trace_args_follow.log` / `trace_args_rydeme.log` outputs and `ViceConsole.log` check.
- `v0.0.1` (`2026-12-22`): Added `scripts/capture_trace_count.{ps1,bat}` to split Clip A (`trace_count_follow.log`) and Clip B (`trace_count_rydeme.log`).
- `v0.0.1` (`2026-12-22`): Refactored `src/` into one-job-per-file modules (Layers 0–6) with strict UI isolation via `ConvoyController` and automated boundary check in `scripts/verify.ps1`.
- `v0.0.1` (`2026-12-22`): Added `## Engineering Ownership` to `AGENTS.md` and created `scripts/capture_game_driving_ai.{ps1,bat}` (`ViceConsole.run` live trace helper).
- `v0.0.1` (`2026-12-21`): Added single-file convoy chaining, event-driven task dispatch, post-dispatch speed updates, `CatchupDrive`/`Chauffeur`/`CombatInVehicle` interval guards, and INI `driving_style`/`driver_aggressiveness`.
- `v0.0.1` (`2026-12-21`): Added toggleable, throttled `DrivingCallRecorder` (`convoy_trace.log`, 512 KiB cap) and `Driving Call Trace` UI/INI switch.
- `v0.0.1` (`2026-12-21`): Wired `build\selftest.exe` into `build.bat` step `[4/4]`, added pass/fail test summary, updated `AGENTS.md` post-build rules.
- `v0.0.1` (`2026-12-21`): Added locked-car refusal, slot-overwrite fix, hot-reload-safe **Manage Fleet** submenu with `Remove Driver`, and 8-scenario `test_fleet_stress()`.
- `v0.0.1` (`2026-12-21`): Added P0 extended native audit (`natives.h` + `game.cpp`) and `scripts/probe_matrix.{ps1,bat}` (P0-P8 harness).
- `v0.0.1` (`2026-12-21`): Deleted `run_phase1_probe` and `phase1_probe.txt` after confirming full 64-bit player model key (`0x6B13B6B43F959856`).
- `v0.0.1` (`2026-12-21`): Replaced `find_looked_at_vehicle` with dynamic `find_closest_vehicle` (excludes active convoy cars) and fixed 64-bit `GET_ENTITY_MODEL` truncation.
- `v0.0.1` (`2026-12-21`): Added looked-at vehicle adoption (`adopt_vehicle` hotkey, default none), Phase 1 self-probe button, `scripts/verify.ps1`, and `scripts/collect_trace.{ps1,bat}`.
- `v0.0.1` (`2026-12-21`): Replaced template with verified `src/` module map, data flow, and invariants (base commit `41fa783`).
