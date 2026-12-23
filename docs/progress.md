# Progress (v0.0.1)

## Baseline Status
- Current branch: `feat/phase4-traffic-mood` (Phase 4 standstill gap & auto `Calm`/`Cut-Up` mood atop `main`).
- Build: `build.bat` builds `build\ViceHook.lib`, `build\selftest.exe`, `build\ConvoyEscort.asi`, and runs `build\selftest.exe` automatically in step `[4/4]`.
- Offline tests: `build\selftest.exe` prints pass/fail test count summary (21/21 passing).
- Implemented Phase 4 standstill gap (`+3.0 m` on `< 1.0 m/s` for `>= 0.5 s`, exit `>= 2.5 m/s`) and auto `Calm`/`Cut-Up` traffic mood (`CutUp` on `>= 20.0 m/s` or `>= 10.0 m/s` + yaw-rate sign reversal `>= 0.25 rad/s` within `2.5 s`; `Calm` return after `>= 3.0 s` dwell at `<= 14.0 m/s`, `+2.0 m` buffer, `SET_VEHICLE_IS_RACING(false)`). Removed temporary Phase 3 `ParkedScan:` log from `src/vicehook_adapter.cpp`.
- Added same-level Z filter (`kMaxSameLevelDeltaZM = 2.5f`) in `find_parked_ambient_vehicles()` (with `z=` reject counter in `ParkedScan:`) and `regroup_surviving_units_near()` lot clustering.
- Fixed `delete_ambient_vehicle()` same-frame check (`!ref.valid() || !DOES_ENTITY_EXIST(e)`), matched Kerosene `-1.0f` trailing float in `SET_ENTITY_COORDS_NO_OFFSET`, and capped `regroup_surviving_units_near()` at `kMaxSkippedDeletes = 3` so repeated failures never wipe a lot.
- Added shared `ConvoyBrain::execute_grouped_regroup()` + `trigger_regroup_now()`, extended `FleetManager::RegroupResult` counts, extracted `is_allowed_parked_pop_type()` (`1..6`), wired `ConvoyController::test_regroup_nearby()`, and added `Test Parked-Car Swap` in `Advanced / Debug` (15 static pages).
- Added Phase 3 Busted / fade-relocation regroup: `is_screen_faded_or_switching()` (`CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()`) on `INativeAdapter`/`ViceHookNativeAdapter`, fade pause of `spawner_.tick()` + Clip A (no Hold on fade-start), `last_valid_player_pos_` hygiene, `1.5 s` post-fade settle window, regroup on Wasted or `>= 50 m` fade displacement, and `Regroup:` log prefix.
- Implemented Phase 3 `Wasted -> Parked-Car Spot Swap + Grouped Roadside Respawn`: added `get_ground_z_at()`, `find_parked_ambient_vehicles()` (`pop 1..6`, stopped, unoccupied, non-boat/train, `8..60 m`), and `delete_ambient_vehicle()` (`SET_ENTITY_AS_MISSION_ENTITY` + `DELETE_VEHICLE` + `DELETE_ENTITY` fallback) on `INativeAdapter`/`ViceHookNativeAdapter`; `FleetManager::regroup_surviving_units_near()` clusters spots within `25 m` of the nearest seed (`>= 2 m` spacing), skips failed deletes, falls back to shared `cursor_back_m` road-heading lineup (`8.0 m` player standoff, `6.0 m` clearance, `7.5 m` spacing), logs summary, and preserves drivers/parts/`custom_name`; `ConvoyBrain` parks in Hold with auto-resume (`>= 1.5 m/s`) and manual Hold override.
- Fixed `Save Current Fleet` to always pick the first empty slot (never silently overwrites `last_used_slot`), added optional fleet-name prompt (`add_text_input`) to `Save Current Fleet As...`, and added `"Deleted Slot N"` + Back-hint UX on `Delete Fleet`. Verified live 1:1 part restore in `ViceHook.log`: `177/177`, `183/183`, `174/174` matched (`truncated=0`).
- Implemented Phase 2 `Saved Fleets`: `saved_fleet_store.{h,cpp}` (10 fixed slots, `saved_fleets.ini`, field sanitization, 512-char ` • ` preview), ViceHook 1:1 parts (`getVehicleParts`/`addVehiclePart`/`removeVehiclePart`) + `KEROSENE_LIMIT` mapping, `ConvoyUnit::custom_name`, non-destructive `Replace`/`Merge` spawn with partial-spawn reporting, 4-frame post-spawn part diff/restore + summary log line (`ViceHook.log`), `SavedFleetSlotView` facade actions, and 15 static Kerosene menu pages (`< 32`).
- Split protection toggles in `Advanced / Debug` into `Bulletproof Tires` (default ON), `Auto-Repair` (`1.5 s` throttle, engine/body/petrol `< 999.0f`), and `Indestructible` (one-time `SET_VEHICLE_FIXED` on enable/adopt), each saving via `save_active_preset()`. Updated Manage Fleet slot descriptions with clear remove warning. Fixed `VehicleCatalog` to retry lazily when `catalogGet("vehicle")` is warming up and added Kerosene `vehicles.txt` / `vehicles_captured.txt` fallback.
- Added Wasted safety stop and `spawner_.tick()` gate behind `player.valid && player.alive` (`convoy_brain.cpp`), exposed `Indestructible Cars` toggle next to `Protect Escort Cars` (`ui_menu.cpp`, live sync + `save_active_preset()`), and added low-speed `SET_VEHICLE_IS_RACING` hysteresis (`< 4.0 m/s` off, `>= 7.0 m/s` on) without restarting Clip A (`driving_controller.cpp`).
- Implemented dynamic forward-axis pack ordering in `DrivingController` (`pack_order_`, `last_pack_swap_s_`, `update_pack_order()`, `clear_pack_order()`): keeps player as pack lead, ranks escorts along `(-sin(heading_rad), cos(heading_rad))`, prunes dropouts immediately, freezes swaps below `5.0 m/s`, requires `> 6.0 m` lead margin and `>= 1.5 s` cooldown to swap, and relinks all active slots on dropout. Removed dead `Follow Distance` item from `ui_menu.cpp` (kept `min_distance_m` INI/fallback paths intact).
- Implemented 2-level Kerosene UI redesign: live `Target Car` preview + 3D world pill, `Add Target Car to Fleet`, `Follow Me / Hold Position`, expandable `Manage Fleet` (starts at 5 slots, `Add 5 Slots` up to 100), drivers-only defaults (`Passive`, `crew_count=1`), `Spawn Default Convoy (Debug)` gated under `Advanced / Debug`, and 3 drivers-only hotkeys.
- Fixed Bugs 1, 2, and 3: `stop_companion_chase()` clears ped tasks, calls `_CLEAR_VEHICLE_TASKS`, reverts `SET_VEHICLE_IS_RACING(false)`, and resets drive tracking before entity deletion in `cleanup_unit_entities()`, `remove_driver()`, and `set_fleet_hold(true)`. `reset_all()` clears `fleet_holding_`. Added one-line post-dismiss log (`driver_ped_exists`, `driver_seat_free`, `veh_speed`) to `ViceHook.log`. Wired `min_distance_m` directly to Clip A `SET_TASK_VEHICLE_CHASE_IDEAL_PURSUIT_DISTANCE` on dispatch and live change (removed `chase_ideal_distance_m`). Deferred `BRING_VEHICLE_TO_HALT` (`p1..p4` unconfirmed).
- Refactored `src/` into one-job-per-file modules (Layers 0–6) with strict UI isolation behind `ConvoyController` and automated boundary checks in `scripts/verify.ps1`.
- Implemented single-file convoy chaining (Slot 0 -> `player.vehicle`, Slot N -> nearest active preceding slot with immediate re-link), event-driven task dispatch with `GET_SCRIPT_TASK_STATUS` recovery, post-dispatch `SET_DRIVE_TASK_CRUISE_SPEED`/`MAX_CRUISE_SPEED`, `CatchupDrive`/`Chauffeur`/`CombatInVehicle` interval guards, and INI `driving_style` (`0x0` default) + `driver_aggressiveness` (`0.8` default, clamped `0.0-1.0`).
- Mirrored Rockstar Clip A (`SET_TRANSPORT_CONFIG_FLAG(86/3,false)`, `_0xA270090D76B26A72(48/176,true)`, `_0x92D2F165D48A28BA(false)`, `TASK_VEHICLE_CHASE(..., 0x00051B7B)`, `_0xA012FE5FF833DC7F(2500,30.0f)`, `SET_VEHICLE_IS_RACING(true)`) for single-file driver-ped chaining and Clip B (`_0xB79C24D385DE0363`, `0x00110003`, `pace_mode 2/3`) for single-dispatch Chauffeur; reverted `SET_VEHICLE_IS_RACING(false)` in `vicehook_hygiene.cpp`; deleted dead `tick_catchup_drive()` and chase cruise-speed polling. Exact meanings of `0x00051B7B`, `_0xA012FE5FF833DC7F`, `_0xA270090D76B26A72`, `_0x92D2F165D48A28BA`, `_0xB79C24D385DE0363`, `_0x8604DA1A956F997C` remain unconfirmed.
- Added `## Engineering Ownership` to `AGENTS.md`, `scripts/capture_trace_count.{ps1,bat}` (Clip A/B count diff done), and updated `scripts/capture_game_driving_ai.ps1` to a 20-native split argument capture (`trace_args_follow.log`, `trace_args_rydeme.log`).
- Removed `Escorting -> CatchupDrive` hijack at `> acquire_car_dist_m` so mounted escorts stay on `TASK_VEHICLE_ESCORT` across all distances.
- Completed read-only driving AI audit, repo binding check, and added toggleable throttled `DrivingCallRecorder` (`convoy_trace.log`, 512 KiB cap, 1 Hz heartbeat, zero writes when off).
- Completed 8-point UI & fleet cleanup: cut `Advanced / Debug` and dead toggles (`Radio Cues`, `Target Protected NPCs`, `Acquire Catch-Up Car`, `Chauffeur Mode`), merged `Manage Fleet` to 6 rows, renamed dev-jargon labels, and wired live `sync_live_config()` + `catalogGet` vehicle display names.
- Fixed adopted-car safety and async feedback: `dismiss_all` releases adopted cars intact, `remove_driver` reverts applied vehicle hygiene, failed adopted spawns auto-clear and notify the user, `deploy_all` honors `escort_vehicle_count`, and `active_unit_count` excludes `Faulted` slots.
- Fixed `Order: Holster / Arm` unholster using `GET_BEST_PED_WEAPON`, added formation/ROE cycle toasts, and checked `save_presets_now()` return value.
- Fixed clock-skew spawn timeout by using a single monotonic `last_now_s_` clock inside `ConvoyBrain` (`deploy_all`, `adopt_closest_vehicle`).
- Export check: `ConvoyEscort.asi` exports `kerosene_addon_info`, `kerosene_addon_init`, `kerosene_addon_manifest`, `kerosene_addon_shutdown`.

## Working Features
- Clean-room MIT SDK audit documented in `/docs/PHASE0_SDK_AUDIT.md` and `/docs/NATIVE_FINDINGS_1021.md`.
- Modular one-job-per-file C++17 addon modules implemented under `src/` (Layers 0–6) with strict UI isolation behind `ConvoyController`.
- Pure radian formation math, narrow-road collapse, and speed matching.
- Atomic INI persistence (`convoy_presets.ini`, `posts.ini`) and 2,000-entry-capped catalog loader.
- Async spawn queue with monotonic `generation_id` cancellation and late-arrival deletion.
- Independent 14-state per-unit FSM with round-robin ticks and hygiene revert tracking.
- 2-level Kerosene API 1.3 menu, 3 drivers-only hotkeys, and HUD widgets (status strip, chevrons, 3D target pill).
- Adopt closest unlocked vehicle into convoy (`adopt_vehicle` hotkey, default: none); refuses locked cars and never overwrites occupied/faulted slots.
- Expandable **Manage Fleet** submenu starts at 5 slots (`Add 5 Slots` up to 100), live `Target Car` preview + 3D world pill, drivers-only defaults (`Passive`, `crew_count=1`), `Remove Driver`, and `Spawn Default Convoy (Debug)` under `Advanced / Debug`.
- 8-scenario automated fleet stress test (`test_fleet_stress`) passes inside `build\selftest.exe`.
- Fixed 32-bit `ENTITY::GET_ENTITY_MODEL` truncation by invoking `0x6DEF2C9A2589560Cull` as `uint64_t`.
- Live `phase1_probe.txt` verified 16/16 natives, 3/3 `game_fields`, seat indices (`-1` driver, `0..4` passengers), and `vehicles=420` pool count.
- Self-debug probe deleted after confirming 64-bit player model key (`0x6B13B6B43F959856`), 16/16 natives, 3/3 `game_fields`, and seat `-1`.
- One-click `scripts/verify.ps1`, `scripts/collect_trace.{ps1,bat}`, and `scripts/probe_matrix.{ps1,bat}` (P0-P8) scripts.
- P0 extended audit verified 17 additional natives against local `natives.h` and `Kerosene/src/game.cpp`.

## Known Defects and Gaps
- `convoy::Phase1Constants` in `src/native_adapter.h` contains unverified placeholder ints pending Phase 1 live tracing.
- `find_hostile_threats`, `is_story_lead` (Jason/Lucia model keys), and `is_protected_npc` are stubs pending live trace.
- `play_radio_cue` is a stub pending audio asset packaging.
- No standalone lint/format tool or per-file test runner is configured.

## Next Milestones
- Phase 1: Run ViceHook native console traces on GTA VI `v1.0.2.1` and update `Phase1Constants`.
- Phase 2: Run Kerosene hot-reload smoke test (`Insert` / Rescan Addons) in-game.
- Phases 3-7: Verify async spawn stress test, escort/combat behavior, state hygiene, and cross-layer QA.
