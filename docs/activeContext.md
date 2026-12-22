# Active Context

**Version:** v0.0.1 (branch `feat/dynamic-pack-ordering` atop `1715064`)
**Date:** 2026-12-22

## Current Focus
Split protection toggles, added plain-English Manage Fleet remove warnings, and fixed `VehicleCatalog` `Veh 0x...` name fallback.

## Active Files
- `src/ui_menu.{h,cpp}`, `src/convoy_controller.cpp`: Replaced `Protect Escort Cars` with `Bulletproof Tires`, `Auto-Repair`, and `Indestructible`; added dynamic occupied/empty slot descriptions.
- `src/vicehook_hygiene.cpp`, `src/fleet_manager.cpp`, `src/convoy_brain.cpp`, `src/convoy_unit.h`: Added `1.5 s` Auto-Repair throttle (`< 999.0f` engine/body/petrol), one-time `SET_VEHICLE_FIXED` on `Indestructible` enable, and redundant-apply guard.
- `src/vehicle_catalog.{h,cpp}`, `src/vicehook_adapter.{h,cpp}`, `src/addon_entry.cpp`, `build.bat`: Retried `catalogGet("vehicle")` lazily until populated and added Kerosene `vehicles.txt` / `vehicles_captured.txt` fallback.
- `tests/selftest.cpp`: Added `protection_toggles_and_vehicle_catalog` (17/17).

## Open Notes / Blockers
- Pass 2 (Save Fleet 1:1 mods) can use ViceHook `getVehicleParts` / `addVehiclePart` / `removeVehiclePart` directly.
- Do not commit or push until user reviews.

## Next Atomic Step
Run in-game test for the 3 protection toggles, Manage Fleet slot hints, and real vehicle names, then plan Pass 2 (Save Fleet 1:1 mods).
