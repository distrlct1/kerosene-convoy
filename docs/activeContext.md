# Active Context

**Version:** v0.0.1 (branch `feat/phase5-combat-escort`)
**Date:** 2026-12-24

## Current Focus
Phase 5 v5 (2-ped cars, Solo/Duo seat rules, passenger hold, safe dead-driver promotion) implemented and ready for live chase verification with `scripts\grade_phase5_log.ps1`.

## Active Files
- `src/native_adapter.h`, `src/vicehook_adapter.{h,cpp}`: `get_vehicle_max_passengers()`, `get_vehicle_model_seats()`, `task_leave_any_vehicle()`, and dynamic `has_nearby_on_foot_duo_partner()` (`PERSCHAR` + relationship group, zero hardcoded Jason/Lucia).
- `src/convoy_types.h`, `src/convoy_brain.cpp`, `src/fleet_manager.cpp`, `src/saved_fleet_spawner.cpp`: `crew_count = 2` default capped by vehicle/model seat count; passenger hold (`!player.is_driver`, `Phase5: PASSENGER_HOLD`); Solo/Duo driver-seat takeover with 2-door low-speed Duo bailout (`Phase5: DUO_BAILOUT`); guarded dead-driver promotion with `kWeaponDriverPistolHash` re-arm.
- `src/convoy_unit.h`, `src/combat_controller.cpp`: per-crew `crew_on_foot_style[]` and per-crew `SHOOT_CHECK` (`crew=<n>`, `5.0 s` steady / `2.0 s` rising-edge).
- `tests/selftest.cpp`, `scripts/grade_phase5_log.ps1`: `test_phase5_v5_regressions` (`26/26`), separate `crew=0`/`crew=1` `ARMED` checks, and per-`(slot, crew)` `SHOOT_CHECK` summary.

## Open Notes / Blockers
- `TASK_DRIVE_BY` args remain unchanged (`p5=0,p6=FALSE,p7=0u`); `roe_posture` defaults to `Passive`.
- Do not merge into `main` until live chase grading passes.

## Next Atomic Step
Run a live chase in GTA VI with 2-ped escort cars, then run `scripts\grade_phase5_log.ps1`.
