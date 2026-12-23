# Active Context

**Version:** v0.0.1 (branch `feat/phase5-combat-escort`)
**Date:** 2026-12-23

## Current Focus
Phase 5 v1 (Combat Escort) implemented on `feat/phase5-combat-escort`. Ready for live shootout verification before merging to `main`.

## Active Files
- `src/convoy_types.{h,cpp}`: `kWeaponUnarmedHash` (`0x5595784Fu`), `joaat_hash`, `kCopRelGroupHash`, `CombatLoadout` enum + verified Kerosene hashes.
- `src/native_adapter.h`, `src/vicehook_spawner.{h,cpp}`, `src/vicehook_adapter.{h,cpp}`: `give_weapon_async()`, `is_cop_ped()`, `get_player_wanted_level()`, `find_hostile_threats_excluding()`, law strip + `b1794606036.h` combat attributes.
- `src/convoy_unit.h`, `src/fleet_manager.{h,cpp}`, `src/combat_controller.{h,cpp}`, `src/convoy_brain.{h,cpp}`: cop rejection, one-shot `crew_armed`, `rearm_active_crew()`, transition-only `Phase5:` logs.
- `src/convoy_controller.{h,cpp}`, `src/ui_menu.cpp`: `ROE`, `Escort Loadout`, and `Weapons Holstered` rows under `Advanced / Debug` (15 static pages).
- `tests/selftest.cpp`: `test_phase5_combat_escort`.
- `AGENTS.md`: Added two-lane git rule (auto-commit/push feature branch on green; never auto-merge `main`).

## Open Notes / Blockers
- Rolling `TASK_DRIVE_BY` and `SET_TASK_VEHICLE_CHASE_BEHAVIOR_FLAG` ram/PIT bits remain deferred until live traced.
- Do not merge into `main` until live shootout check passes.

## Next Atomic Step
Run live shootout check with `ConvoyEscort.asi` and review `Phase5:` lines in `ViceHook.log`.
