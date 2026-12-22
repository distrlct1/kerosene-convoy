# Active Context

**Version:** v0.0.1 (uncommitted changes atop `095ccc4`)
**Date:** 2026-12-22

## Current Focus
Fixed Bugs 1, 2, and 3 (clean Dismiss All / Remove Driver / Hold task clearing, `fleet_holding_` reset, post-dismiss diagnostic log, and Follow Distance wired to Clip A).

## Active Files
- `src/native_adapter.h`, `src/vicehook_adapter.{h,cpp}`: Added `clear_vehicle_tasks` (`_CLEAR_VEHICLE_TASKS`) and `set_chase_ideal_pursuit_distance` (`SET_TASK_VEHICLE_CHASE_IDEAL_PURSUIT_DISTANCE`).
- `src/driving_controller.{h,cpp}`: `stop_companion_chase` clears ped/vehicle tasks, reverts racing flag, and resets tracking; `update_companion_chase_distance` updates active Clip A drivers live.
- `src/fleet_manager.cpp`, `src/convoy_brain.{h,cpp}`, `src/convoy_controller.cpp`: Called `stop_companion_chase` before delete and on Hold; reset `fleet_holding_` in `reset_all()`; added post-dismiss log line (`ViceHook.log`).
- `src/convoy_types.h`, `src/preset_store.cpp`, `src/ui_menu.cpp`, `tests/selftest.cpp`: Removed `chase_ideal_distance_m`, set `Close=1.0f`, added `dismiss_hold_and_follow_distance` test (14/14).

## Open Notes / Blockers
- `BRING_VEHICLE_TO_HALT` deferred (`p1..p4` unconfirmed in ViceHook/Kerosene SDKs).
- Clip A spacing under `0x00051B7B` remains `UNCONFIRMED` until live tested.

## Next Atomic Step
Run in-game test: verify Dismiss All / Remove Driver / Hold stop the car cleanly, check `ViceHook.log` for the `Post-dismiss slot` line, and check Follow Distance spacing.
