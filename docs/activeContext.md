# Active Context

**Version:** v0.0.1 (branch `feat/dynamic-pack-ordering` atop `7af1b74`)
**Date:** 2026-12-22

## Current Focus
Implemented Dynamic Pack Ordering with hysteresis in `DrivingController` and removed the dead `Follow Distance` menu item from `ui_menu.cpp`.

## Active Files
- `src/driving_controller.{h,cpp}`: Added `pack_order_`, `last_pack_swap_s_`, `clear_pack_order()`, `update_pack_order()`, rank-based `resolve_follow_target_ped()`, and full-fleet `relink_downstream_slots()`.
- `src/convoy_brain.{h,cpp}`: Called `update_pack_order()` once per tick before round-robin unit tick; cleared `pack_order_` on `dismiss_all()` and `reset_all()`.
- `src/ui_menu.cpp`: Deleted `kFollowDistances`, `kFollowDistanceValues`, `follow_distance_index()`, and the `Follow Distance` list item.
- `tests/selftest.cpp`: Added `dynamic_pack_ordering` test (15/15).

## Open Notes / Blockers
- Keep `min_distance_m` in `ConvoyConfig`, `preset_store.cpp`, and fallback Escort/Follow paths for INI compatibility.
- Do not commit or push until user reviews.

## Next Atomic Step
Run in-game highway test on `feat/dynamic-pack-ordering` to verify pass-and-swap pack chaining without braking thrash.
