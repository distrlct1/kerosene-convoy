# ADR 0002: One-Job-Per-File Architecture and Strict UI Isolation

- **Date:** 2026-12-22
- **Status:** Accepted

## Context
Three source files (`convoy_brain.cpp`, `native_adapter.cpp`, `config_store.cpp`) accumulated unrelated responsibilities.
UI files (`ui_menu.cpp`, `hud_widgets.cpp`, `order_input.cpp`) also accessed `INativeAdapter`, `EntityRef`, `ConvoyConfig`, and INI persistence directly.

## Decision
1. Split `src/` into cohesive single-job modules organized as an acyclic 7-layer DAG (Layers 0–6).
2. Introduce `src/convoy_controller.{h,cpp}` as the strict UI-to-domain boundary exposing handle-free view structs (`FleetSlotView`, `HudStateView`), high-level actions, and config setters.
3. Isolate UI files (`ui_menu`, `hud_widgets`, `order_input`, `ui_strings`) from GTA natives, ViceHook headers, `EntityRef`, INI storage, and simulation internals.
4. Enforce the UI boundary automatically inside `scripts/verify.ps1`.

## Consequences
- UI redesigns can edit `ui_menu.cpp`, `hud_widgets.cpp`, and `ui_strings.cpp` without risking native or FSM regressions.
- `ConvoyController` keeps all live sync and preset-save side effects in one place.
- Compile times stay fast and module boundaries remain easy to audit.
