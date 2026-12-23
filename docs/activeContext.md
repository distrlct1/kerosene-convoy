# Active Context

**Version:** v0.0.1 (branch `feat/phase5-combat-escort`)
**Date:** 2026-12-23

## Current Focus
Phase 5 v3 fixes implemented, unit-tested, and deployed on `feat/phase5-combat-escort`. Ready for live chase + carjacked-guard verification with `scripts\grade_phase5_log.ps1`.

## Active Files
- `src/convoy_unit.h`, `src/native_adapter.h`, `src/vicehook_adapter.{h,cpp}`: `threat_acquired_s`, `fired_in_window` latch, `on_foot_combat_style`, `set_ped_on_foot_combat_style()` (`WillAdvance=2` + `CanChaseTargetOnFoot=17` verified from Kerosene).
- `src/convoy_brain.cpp`: detect `player.vehicle == u.vehicle` or displaced driver, detach `u.vehicle`, log `Phase5: GUARD_DISPLACED`, transition to `CombatOnFoot`/`FollowingOnFoot`, guard `FollowingOnFoot -> Escorting` on valid `u.vehicle`.
- `src/combat_controller.cpp`: log unique `threat.b & 0xFFFFFFFF`, `2.0 s` sticky target hold, per-ped `get_vehicle_ped_is_in(p).valid()` seat check, per-tick shot latch flushed at `2.0 s` `SHOOT_CHECK`.
- `tests/selftest.cpp`, `scripts/grade_phase5_log.ps1`: `test_phase5_v3_regressions` (`24/24`), real `GUARD_DEAD` post-death check, `latched=1` shoot check, consecutive-run steady rate.

## Open Notes / Blockers
- `TASK_DRIVE_BY` args remain unchanged (`p5=0,p6=FALSE,p7=0u`); Rockstar's `TASK_VEHICLE_CHASE` in `refresh_vehicle_escort()` only dispatches when `need_dispatch` is true (not every tick).
- Do not merge into `main` until live chase grading passes.

## Next Atomic Step
Run a live chase + take a guard's car, then run `scripts\grade_phase5_log.ps1`.
