# Active Context

**Version:** v0.0.1 (branch `feat/dynamic-pack-ordering` atop `0ef0037`)
**Date:** 2026-12-22

## Current Focus
Fixed `Save Current Fleet` slot selection, added optional naming in `Save Current Fleet As...`, and improved `Delete Fleet` UX. Verified 1:1 part fidelity in `ViceHook.log`.

## Active Files
- `src/convoy_controller.{h,cpp}`: `save_current_fleet()` always picks first empty slot; `save_current_fleet_to_slot()` accepts optional name; `delete_saved_fleet()` returns `"Deleted Slot N"`.
- `src/ui_menu.{h,cpp}`: `Save Current Fleet As...` uses `add_text_input` with deferred `saved_slot_dirty_` rebuild outside `KeroStringFn`; `Delete Fleet` shows Back hint.
- `tests/selftest.cpp`: Updated `saved_fleets` assertions (18/18).

## Open Notes / Blockers
- Kerosene Addon API 1.3 has no menu-back/navigate function (`kerosene_addon.h`); users press Back after `Delete Fleet`.
- Live `ViceHook.log` confirmed 1:1 part restore: `saved=177 matched=177`, `saved=183 matched=183`, `saved=174 matched=174` (`truncated=0`).

## Next Atomic Step
Review and commit Phase 2 (`Saved Fleets`) on `feat/dynamic-pack-ordering`.
