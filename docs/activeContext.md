# Active Context

**Version:** v0.0.1 (branch `feat/phase5-combat-escort`)
**Date:** 2026-12-23

## Current Focus
Phase 5 v4 fixes implemented, unit-tested, and deployed on `feat/phase5-combat-escort`. Ready for live chase verification with `scripts\grade_phase5_log.ps1`.

## Active Files
- `src/native_adapter.h`, `src/vicehook_adapter.{h,cpp}`: `is_ped_doing_driveby()` (`IS_PED_DOING_DRIVEBY`, `natives.h:3537`) and `set_ped_infinite_ammo_clip()` (`SET_PED_INFINITE_AMMO_CLIP`, `natives.h:8053`).
- `src/vicehook_spawner.cpp`, `src/fleet_manager.cpp`: call `SET_PED_INFINITE_AMMO_CLIP(TRUE)` on arming (never `SET_AMMO_IN_CLIP`).
- `src/combat_controller.cpp`: skip re-issuing `TASK_DRIVE_BY` / `TASK_VEHICLE_SHOOT_AT_PED` while `is_ped_doing_driveby()` is true on the same sticky target; log full 64-bit `threat.b` (`target=0x%016llX`); throttle `FOLLOW_COMBAT` (`15.0 s`) and `SHOOT_CHECK` (`5.0 s`, rising-edge `2.0 s`, appended `driveby=<0|1>`).
- `tests/selftest.cpp`, `scripts/grade_phase5_log.ps1`: `test_phase5_v4_regressions` (`25/25`) and `driveby=1` counts in per-slot summary.

## Open Notes / Blockers
- `TASK_DRIVE_BY` args remain unchanged (`p5=0,p6=FALSE,p7=0u`).
- Do not merge into `main` until live chase grading passes.

## Next Atomic Step
Run a live chase in GTA VI, then run `scripts\grade_phase5_log.ps1`.
