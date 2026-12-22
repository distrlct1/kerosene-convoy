# Active Context

**Version:** v0.0.1 (uncommitted changes atop `41fa783`)
**Date:** 2026-12-22

## Current Focus
Implemented Rockstar-mirrored Clip A (`TASK_VEHICLE_CHASE` ped chaining) and Clip B (`_0xB79C24D385DE0363` waypoint drive) with racing-flag hygiene revert and dead-code cleanup.

## Active Files
- `src/vicehook_adapter.{h,cpp}`, `src/vicehook_hygiene.{h,cpp}`: Added Clip A/B native sequences and `SET_VEHICLE_IS_RACING(false)` revert.
- `src/driving_controller.{h,cpp}`, `src/convoy_brain.cpp`, `src/fleet_manager.cpp`: Switched single-file follow to Clip A driver-ped chaining, Chauffeur to single-dispatch Clip B, deleted `tick_catchup_drive()`.
- `src/convoy_types.h`, `src/preset_store.cpp`: Default `driving_style=0x00110003`, added `chase_follow_flags=0x00051B7B` and `chase_ideal_distance_m=0.0`.
- `tests/selftest.cpp`: Updated for Clip A/B, ped chaining, racing-flag revert, on-foot guard, and INI round-trip.

## Blockers
- Live GTA VI test needed for traffic weaving, 3-car spacing/ramming, and stepping out on foot.

## Next Atomic Step
Copy `build\ConvoyEscort.asi` into `VODKA\mods\` and run the 3-point live convoy test.
