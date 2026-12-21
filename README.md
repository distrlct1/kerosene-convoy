# Kerosene Convoy & Escort (`io.github.distrlct1.convoy-escort`)

Native **Kerosene Addon API 1.3** plugin (`.asi`) providing a configurable **vehicle convoy, armed escort, personal driver, and persistent bodyguard-follow system** for GTA VI offline story mode (`v1.0.2.1`, build `1794606036`).

- **License:** MIT (`LICENSE`) — clean-room implementation using only MIT-licensed `ACDevkit/Kerosene` and `0x000NULL/vicehook`.
- **No menu switch:** Runs natively inside **Kerosene** (`0.13.5+` / `0.14.1-alpha` / `0.14.2-alpha`) atop **ViceHook `0.27.0`–`0.28.1`**.
- **Design spec:** See [`spec.md`](spec.md).
- **Phase 0 audit & native findings:** See [`docs/PHASE0_SDK_AUDIT.md`](docs/PHASE0_SDK_AUDIT.md) and [`docs/NATIVE_FINDINGS_1021.md`](docs/NATIVE_FINDINGS_1021.md).

## Architecture

| Module | Purpose |
| --- | --- |
| `src/convoy_types.h` | 16-byte `EntityRef`, 64-bit `ModelKey`, enums, 14-state `UnitState`, full Section 6 config structs & API 1.3 limits |
| `src/convoy_math.{h,cpp}` | Pure radian formation offsets, narrow-road collapse, and proportional speed-matching |
| `src/config_store.{h,cpp}` | Atomic INI read/write (`convoy_presets.ini`, `posts.ini`), `vehicles.txt`/`peds.txt` loader (≤ 2,000/category), English localization |
| `src/diagnostics.{h,cpp}` | Bounded rate-limited diagnostic ring buffer safe for `ViceHook.log` |
| `src/spawn_manager.{h,cpp}` | Frame-sliced async spawn queue with monotonic `generation_id` cancellation & late-arrival cleanup |
| `src/native_adapter.{h,cpp}` | `INativeAdapter` + `ViceHookNativeAdapter` (`natives.h`, `gameFieldSet`, state-hygiene revert list) |
| `src/convoy_brain.{h,cpp}` | Independent 14-state per-unit FSM with round-robin ticks, ROE, story-lead protection, stuck recovery |
| `src/order_input.{h,cpp}` | Conflict-free Kerosene API 1.3 hotkeys (keyboard + pad combos) |
| `src/hud_widgets.{h,cpp}` | 2 of 16 API 1.3 HUD widgets (status strip + `world_to_screen` chevrons) |
| `src/ui_menu.{h,cpp}` | Paginated Kerosene menus including **Advanced / Debug > Raw Driving Style Int** |
| `src/addon_entry.cpp` | `KEROSENE_ADDON_MANIFEST`, `kerosene_addon_info`, `kerosene_addon_init`, `kerosene_addon_shutdown` |

## Setup & Build (Windows x64 / MSVC)

1. Fetch the MIT-licensed upstream SDKs into `third_party/`:
   ```powershell
   powershell -ExecutionPolicy Bypass -File scripts\fetch_sdks.ps1
   ```
2. Build `build\selftest.exe` and `build\ConvoyEscort.asi`:
   ```bat
   build.bat
   ```
3. Run offline selftests:
   ```bat
   build\selftest.exe
   ```

## Installation

Copy `build\ConvoyEscort.asi` next to `Kerosene.asi` and **one** `ViceHook.dll` inside your launcher's `mods\` folder (see `spec.md` Section 1 compatibility table). Do **not** install duplicate `ViceHook.dll` files.

## Phase 1 Live Native Tracing Checklist

Before shipping a release build, trace the pending runtime constants listed in [`docs/NATIVE_FINDINGS_1021.md`](docs/NATIVE_FINDINGS_1021.md) using ViceHook's native console (`trace TASK_VEHICLE*`, `trace SET_DRIVE*`, `trace count 10`, `trace find <val>`), then update `convoy::Phase1Constants` in `src/native_adapter.h`.
