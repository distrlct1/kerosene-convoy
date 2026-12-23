# Active Context

**Version:** v0.0.1 (branch `feat/dynamic-pack-ordering` atop `2987ec7`)
**Date:** 2026-12-23

## Current Focus
Added same-level Z filter (`kMaxSameLevelDeltaZM = 2.5f`) to parked-car scan and lot clustering after live `replaced 3/3` confirmation.

## Active Files
- `src/native_adapter.h`, `src/vicehook_adapter.cpp`: Extracted `is_allowed_parked_pop_type()` (`1..6`, keeps `0`, `7`, `8` rejected); kept `ParkedScan:` log active.
- `src/native_adapter.h`, `src/vicehook_adapter.cpp`: Shared `kMaxSameLevelDeltaZM = 2.5f` and added `z=` reject counter/sample in `ParkedScan:`.
- `src/fleet_manager.{h,cpp}`: Lot clustering checks `|spot.z - seed.z| <= 2.5f`; keeps `kMaxSkippedDeletes = 3` cap.
- `src/convoy_brain.{h,cpp}`: Extracted `execute_grouped_regroup()`, added `trigger_regroup_now()` and `notify_user()`.
- `src/convoy_controller.{h,cpp}`, `src/ui_menu.cpp`: Added `test_regroup_nearby()` and `Test Parked-Car Swap` action (15 static pages unchanged).
- `tests/selftest.cpp`: Added multi-deck Z filter assertions (`dz = -6.5 m` scan reject, `dz = -3.5 m` cluster reject) in `test_wasted_grouped_respawn` (20/20 passing).

## Open Notes / Blockers
- Temporary `ParkedScan:` diagnostic log remains active in `vicehook_adapter.cpp`.
- Live in-game check pending: press `Advanced / Debug -> Test Parked-Car Swap` near parked cars.

## Next Atomic Step
Verify `Test Parked-Car Swap` in-game and review Phase 3 before moving to Phase 4.
