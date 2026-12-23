# Active Context

**Version:** v0.0.1 (branch `chore/structural-split`)
**Date:** 2026-12-23

## Current Focus
Phase 2 structural split complete (zero behavior changes). Public APIs of `FleetManager` and `ViceHookNativeAdapter` remain unchanged.

## Active Files
- `src/fleet_regroup.{h,cpp}`: Extracted `RegroupResult` and `regroup_surviving_units_near()`.
- `src/saved_fleet_spawner.{h,cpp}`: Extracted `SavedFleetSpawner` (`SavedSpawnBatch`, `PendingPartRestore`, capture, batch spawn, part restore).
- `src/fleet_manager.{h,cpp}`: Delegates regroup and saved-fleet spawn to extracted modules.
- `src/vicehook_world.{h,cpp}`: Extracted `ViceHookWorld` (vehicle parts, ground probes, aimed entity, closest/parked vehicle queries, ambient delete).
- `src/vicehook_adapter.{h,cpp}`: Composes `ViceHookWorld` following `ViceHookSpawner` / `ViceHookHygiene`.
- `build.bat`: Added `fleet_regroup.cpp` and `saved_fleet_spawner.cpp` to both targets, and `vicehook_world.cpp` to `ConvoyEscort.asi`.

## Open Notes / Blockers
- No runtime behavior, constants, thresholds, native calls, or log strings changed.
- Do not split `driving_controller.cpp` in this task.

## Next Atomic Step
Review `chore/structural-split` diff and approve commit/merge.
