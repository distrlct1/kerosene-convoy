# Active Context

**Version:** v0.0.1 (branch `feat/phase4-traffic-mood`)
**Date:** 2026-12-23

## Current Focus
Phase 4 closed out: tight standstill `TASK_VEHICLE_DRIVE_TO_COORD` pull-up (`0x104087u`, `6.0 m` gap, `7..45 m` trigger, `0.5 m` stop radius, `1.5 m/s` exit) and auto `Calm`/`Cut-Up` mood finalized; temporary telemetry deleted.

## Active Files
- `src/convoy_unit.h`: Per-unit `standstill_pullup_active`, `standstill_pullup_count`, `last_standstill_pullup_s`, `last_pullup_leader_pos`.
- `src/driving_controller.{h,cpp}`: Functional standstill pull-up and `Calm`/`Cut-Up` mood FSM; temporary diagnostic fields/logging removed.
- `AGENTS.md`: Added lazy-load index entry for `/docs/roadmap_spec.md` (Phases 5-7).
- `tests/selftest.cpp`: Full Phase 4 coverage (21/21 passing).

## Open Notes / Blockers
- `Driving Style` (`Normal`/`Tactical`/`Fast`) remains strictly for fallback `resolve_driving_style()` and Clip B pace.
- `docs/roadmap_spec.md` remains untracked unless included in commit.

## Next Atomic Step
Review Phase 4 close-out diff and approve commit/merge before planning Phase 5.
