# Active Context

**Version:** v0.0.1 (branch `feat/phase5-combat-escort`)
**Date:** 2026-12-23

## Current Focus
Phase 5 v2 combat-escort fixes implemented, unit-tested, and deployed on `feat/phase5-combat-escort`. Ready for live chase verification with `scripts\grade_phase5_log.ps1`.

## Active Files
- `src/convoy_types.h`, `src/convoy_unit.h`, `src/preset_store.cpp`: `kWeaponDriverPistolHash` (`0x5875B5DC`), INI-only `driveby_native` (`drive_by`|`shoot_at_ped`), per-unit combat/chase/telemetry timers.
- `src/native_adapter.h`, `src/vicehook_adapter.{h,cpp}`, `src/vicehook_spawner.{h,cpp}`: `register_target`, `task_drive_by` (`p5=0,p6=FALSE,p7=0`), `is_ped_shooting`, `set_vehicle_influences_wanted_level`, worker `Phase5: ARMED` log.
- `src/fleet_manager.cpp`: driver seat (`crew == 0`) equips Klose K17 pistol; `SET_VEHICLE_INFLUENCES_WANTED_LEVEL(TRUE)` on unit hygiene.
- `src/combat_controller.{h,cpp}`, `src/convoy_brain.cpp`: preserve follow driving during `CombatInVehicle`, per-unit `last_engaged_threat`, `2.5 s` combat cooldown, independent `1.0 s` chase timer, dead-driver promotion/relink, throttled `FOLLOW_COMBAT` & `SHOOT_CHECK`.
- `tests/selftest.cpp`, `scripts/grade_phase5_log.ps1`: `test_phase5_v2_regressions` and automated session log grader.

## Open Notes / Blockers
- `TASK_DRIVE_BY` passes neutral `p5=0,p6=FALSE,p7=0` because Kerosene has no verified firing-pattern hash.
- Do not merge into `main` until live chase grading passes.

## Next Atomic Step
Run a live chase in GTA VI, then run `scripts\grade_phase5_log.ps1` to verify `ARMED`, `FOLLOW_COMBAT`, `THREAT_ENGAGE` rate, and `SHOOT_CHECK`.
