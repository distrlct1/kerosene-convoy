# Convoy, Armed Escort, and Bodyguard-Follow Addon Specification

This `spec.md` is an implementation handoff for a **Gemini Antigravity** coding agent to build a **vehicle convoy, armed escort, personal driver, and persistent bodyguard-follow system** as a native **Kerosene Addon API 1.3** plugin (`.asi`) for GTA VI offline story mode on the Xbox Series PC compatibility build (`v1.0.2.1`, `game_scarlett_master.exe`, PE timestamp `1794606036`). It keeps **Kerosene** as your mod menu—no switch to ViceMenu or MangoMenu is required—and targets Kerosene `0.14.1-alpha` (listed December 20, 2026 on mirrors) and `0.14.2-alpha` (latest GitHub pre-release as of this writing) atop ViceHook `0.27.0`–`0.28.1`.

Public documentation collected as of December 21, 2026 covers the addon API, script VM rules, async spawning pipeline, release histories, and several community-reported native hashes, while the full `.cpp` files of `ACDevkit/Kerosene`, `affifuddin-hazam/persistent-bodyguard`, and `Lorkydey/MangoMenu` live in their respective repositories rather than in public docs, and no verified GTA VI `eVehicleDrivingFlags` bitmask table is published yet. Accordingly, this specification labels every technical statement with one of three evidence tiers: **[VERIFIED]** (directly backed by developer documentation, GitHub release notes, or cited community listings), **[GTA V ANALOG]** (FiveM/RAGE reference behavior that must be re-verified on GTA VI `1.0.2.1` before shipping), and **[DESIGN]** (proposed addon architecture, configuration keys, defaults, and tuning targets). The agent must run the Phase 0 repository audit and Phase 1 ViceHook live native trace in Section 8 before finalizing native parameter orders, bitmasks, or C++ struct layouts.

---

## 1. Non-Negotiable Constraints and Compatibility Matrix

Because you are keeping Kerosene rather than migrating to ViceMenu or MangoMenu, the primary interface cannot be built as a Lua script under `ViceLua.asi`. ViceHook's README notes that Lua 5.4 mods can run alongside Kerosene through `ViceLua.asi`, yet their menu pages render exclusively inside ViceMenu (a ViceHook mirror changelog loosely summarizes this as Kerosene not running Lua mods). Building a native x64 `.asi` against **Kerosene Addon API 1.3** provides native Kerosene menu pages, conflict-checked keyboard and gamepad hotkeys, repositionable HUD widgets, persistent `values.ini` storage, crash isolation, and zero menu replacement.

Install **only one** `ViceHook.dll` per `mods` directory; Kerosene's release archives already bundle ViceHook—Kerosene's GitHub release notes document `ViceHook 0.27.0` (upgraded from `0.20.0`), while a LibertyCity mirror listing for the newer Kerosene archive notes `ViceHook 0.28.1`. Require ViceHook `0.27.0` or newer at runtime. ViceHook `0.20.0` had already stopped disabling itself intermittently under `larp-more-better` and improved logging smoothness, while `0.27.0` / `0.28.1` resolved the startup access violation (`#87`, `"game build 0"`) on `larp` under Wine and some `VODKA` setups, restored reading peds and objects via `worldGetAll` under `VODKA 0.8.1` (`#83`), fixed car-radio toggle crashes, stopped staying off beside third-party native-hooking mods (such as BBC's), and avoided placing a duplicate hook beside VISE. ViceHook's `0.27.1`/`0.28.1` mirror changelog also documents moving `ViceHook.log` writes onto a dedicated background thread and native DualSense, DualSense Edge, and DualShock 4 HID reading over USB or Bluetooth.

| Layer / Launcher | Mods Directory | Kerosene Zip | Default Menu Key | Reserved / Colliding Keys and Notes |
| --- | --- | --- | --- | --- |
| `VIctory`, `foxhound`, `Ocean Drive` | `%LOCALAPPDATA%\victory\mods` | `victory-darner` | `F7` | Kerosene's automatic keys avoid each layer's own bindings. |
| `darner` | `%LOCALAPPDATA%\darner\mods` | `victory-darner` | `F6` | Remove or back up any duplicate `ViceHook.dll`. |
| `larp` (CNF), `GIMZZY`, `LarpCity`, `larp-amd` | `mods` folder inside `larp`'s folder | `larp` | `F4` (verify per build) | `F9` (perf panel) and `F10` (settings) reserved; `larp` 4.3 used `F7` for first person (fixed in Kerosene `0.9.1-alpha`, Issue `#5`). `larp` setups may need ViceHook's `bin\larp\xinput1_4.dll` beside `larp.exe`. An older `vicehook-zh` fork notes some `larp` builds auto-load `.asi` files in `mods\`—confirm against current ViceHook `docs/INSTALL.md`. |
| `larp-more-better` | `mods` folder inside `larp`'s folder | `larp` | `F4` | Loads Kerosene from its own `mods` folder without an extra loader; First Person is `End`. |
| `VODKA`, `vodka-rdna` | `mods` folder beside `vodka.exe` | `larp` | `F4` (`vodka-rdna` confirmed; verify `VODKA`) | Needs ViceHook `0.27.0+` for `worldGetAll` (`#83`) and startup fix (`#87`). Watch open Kerosene issues `#359` (detection), `#329` (Lucia model swap in `0.8.1`), and `#353` (Dodo slowdown). |
| `Nerr` | `Nerr-Windows-x64\runtime\mods` | `larp` | `F5` | Confirmed in Addon API 1.3 directory table. |
| `SHADDER` | `engine\mods` | `larp` | `F4` | Loads Kerosene natively without an extra loader. |
| `MiniXS` | `%LOCALAPPDATA%\larp\mods` | `larp` | Verify via `install.bat` | Supported by Kerosene's `larp` archive; truncated README table does not print its standalone row. |
| `bandaid` | Verify via `install.bat` | `larp` | Verify via `install.bat` | Listed under Kerosene's `larp` download; exact path not individually listed in Addon API 1.3 table. |
| Linux (Wine / Proton / Steam Deck) | Resolved by `install.sh` | Same zips | Same per layer | Run `bash install.sh` / `bash update.sh`; requires ViceHook `#87` fix (`0.27.0+` / `0.28.1`). |

Build toolchain requirements follow `ACDevkit/Kerosene` and `0x000NULL/vicehook`: Visual Studio 2022 (MSVC, x64), CMake 3.21+, and Python 3 (when building ViceHook itself; `MinHook` and `Lua 5.4.7` fetch at configure time). Reference MSVC flags from `ACDevkit/Kerosene/blob/main/build.bat` (which compiles `Kerosene.asi`) are `/nologo /std:c++17 /O2 /EHsc /MT /LD /utf-8 /W3 /Brepro /D_CRT_SECURE_NO_WARNINGS`, linking `ViceHook.lib user32.lib gdi32.lib`. Compile this addon to its own `.asi` binary, linking `ViceHook.lib` when invoking ViceHook SDK exports or natives directly. Do not bundle `SafetyHook 0.7.0` unless you add custom engine callbacks outside ViceHook and Kerosene (`Kerosene` itself uses SafetyHook solely for Drivetrain & Sound callbacks).

---

## 2. Prior Art and Open-Source Reference Audit

No publicly documented repository provides a drop-in Kerosene Addon API 1.3 convoy plugin, so this specification combines design patterns and known pitfalls from four public projects. Because the full `.cpp` listings of the first three projects are not reproduced in the gathered documentation, the agent must inspect each repository's live source tree and `LICENSE` file in Phase 0—paying strict attention to the GPL-3.0 versus MIT license boundary.

| Project / Repo | License | Target Host | Documented Convoy / Escort / Bodyguard Features | Key Engineering and Legal Notes |
| --- | --- | --- | --- | --- |
| `ACDevkit/Kerosene` (`0.14.1-alpha` / `0.14.2-alpha`, source zips on GitHub) | **MIT** | ViceHook SDK | Loyal bodyguards (`0.9.1-alpha+`); Auto Drive (GPS waypoint routing, turns, off-road wall fix, live speed change in `0.14.1-alpha`); Auto Repair real-damage fix & Indestructible part-retention / clean-off fix (`0.14.2-alpha`); Engine Power Stock restore; Force Field exit exclusion; Addon API 1.3. | Primary MIT-licensed reference for bodyguard/Auto Drive natives and addon headers. Watch open issues `#351` (Aggressive style bug), `#333` (optional route-controller proposal), `#345` (~2.0 s blocking loadout apply), and `#368` (47–86 s synchronous 5.1–5.5 GB scan). |
| `affifuddin-hazam/persistent-bodyguard` (`v1.0.2` Dec 13, 2026 on RU mirror; `v1.1.1`/`v1.1.2` Dec 17, 2026 on EN mirror) | **GPL-3.0** (behavior partly based on Kerosene, MIT) | Standalone ViceHook `0.10+` `.asi` (`F3` menu) | Up to 7 bodyguards; 8 archetypes in `v1.0.2`, expanded to 32 models in `v1.1.x`; formation follow; enter player vehicle; **when car is full or guards fall far behind, acquire a matching car and drive after you**; guard posts (warn, fight, return); save/reload + re-adopt world guards; all guards join fight (`v1.0.2+`); Jason/Lucia always allies; protected NPC targeting; takedown kill fix; any weapon, godmode, friendly fire; aim orders `T` Stay, `G` Follow, `Y` Holster/Arm, `H` Post, keyboard `U` takedown. | **License gate:** Do **not** copy GPL-3.0 code verbatim into an MIT or closed-source addon; either clean-room reimplement behaviors or license the addon GPL-3.0. Known issues to avoid: pause-menu save load caused a crash; controller `TAKEDOWN` line fails; `MARK` and `TAKEDOWN` cannot sit adjacent in the game's prompt menu; greeted guard's `GOODBYE` reads `STAY / FOLLOW`. |
| `Lorkydey/MangoMenu` (beta, Dec 20, 2026 mirror listing) | License bundled in archive (verify on GitHub before reuse) | Standalone `VODKA` menu (`F11`) | Community listings advertise **Squad and Convoy**, **personal bodyguards and armed convoys**, **personal drivers**, 3D previews, and Mango Creator. | Architectural benchmark only—you will not switch to MangoMenu. No source-level convoy mechanics or exact license identifier were verified from public listings; inspect `Lorkydey/MangoMenu` directly once its `LICENSE` is checked. |
| `0x000NULL/vicehook` (`0.27.0`–`0.28.1` as of Dec 20, 2026) | **MIT** (NativeDB names CC BY 4.0) | Core script hook & SDK | Async spawning SDK (`spawnPed`, `spawnVehicle`, `spawnObject`), `NATIVES.txt`, `SPAWNING.md`, `PLUGINS.md`, `natives.html` (6,829 natives), call tracer (`trace`), `worldGetAll`, `gameFieldGet`/`Set`, `inputClaim`, `mapSpriteAdd`, `audioPlayAt`, `examples/garage/`. | Essential toolkit for native binding, dynamic vehicle/ped fields, and live tracing of GTA VI driving/escort natives. ViceHook's ViceMenu bodyguard fix (in the `0.27.1`/`0.28.1` release notes) established the >8 m sprint catch-up threshold. |

---

## 3. Target Runtime: Kerosene Addon API 1.3

Addon API 1.3 shipped in Kerosene `0.13.5` and is documented as fully compatible with `0.14.1-alpha`. Because Kerosene parses version requirements numerically part-by-part while ignoring pre-release suffixes like `-alpha`, `kerosene >= 0.13.5` evaluates as satisfied on `0.14.1-alpha`, and Kerosene's forward-compatibility contract states that newer releases run addons targeting an older minor API (so `0.14.2-alpha` follows the same contract).

### 3.1 Binary Contract, Lifecycle, and Threading

An addon is a standalone native x64 `.asi` compiled and placed alongside `Kerosene.asi` and `ViceHook.dll` in the layer's `mods` folder. Kerosene discovers addons at startup, after 5 s and 30 s, then every 2 minutes, or immediately when pressing `Insert` or selecting **Rescan Addons**. Under ViceHook, `.asi` plugins load from shadow copies in `%TEMP%\ViceHook` to support hot reload, while `GetModuleFileName` still reports each plugin's true path in `mods\`.

Every addon exports `extern "C"` lifecycle hooks. The snippet below is a **conceptual contract sketch**—not copy-paste C++—because exact return types, fixed-array versus pointer string fields, calling conventions, and `kerosene_addon_shutdown` parameters must be pulled verbatim from Kerosene's header file and `docs/ADDONS.md` in Phase 0.

```cpp
// Conceptual contract sketch — verify exact header name, types, and signatures in ACDevkit/Kerosene!
extern "C" {
    void kerosene_addon_info(KeroseneAddonInfoV1* out) {
        // out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
        // out->abi_minor = 3; // Addon API 1.3 (or 0 for API 1.0 compatibility)
        // out->id        = "io.github.<owner>.convoy-escort"; // max 64 chars
        // out->name      = "Convoy & Escort";
        // out->version   = "0.1.0";
    }

    int kerosene_addon_init(const KeroseneApiV1* api) {
        // Verify api->abi_major; return KEROSENE_UNSUPPORTED_ABI on mismatch.
        // Register menu pages, hotkeys, HUD widgets, events, and optional services.
        // On dependency-triggered restart, init_reason is KEROSENE_INIT_DEPENDENCY.
        return KEROSENE_OK;
    }

    void kerosene_addon_shutdown(/* verify exact signature in Kerosene header */) {
        // Called on manual disable, Kerosene unload, or dependency stop (reverse start order on reload).
        // Revert modified vehicle/ped flags, cancel/clean entities per policy, release textures.
    }
}
```

Dependencies declared via `KEROSENE_ADDON_REQUIRES` (up to 32 lines, 127 characters each) ensure required addons start before dependents; if a dependency is missing, disabled, faulted, or outdated, Kerosene holds the addon in **Waiting** status until resolved.

Runtime execution separates into two fibers. The **Menu Fiber** handles UI rendering, menu row callbacks, per-tick hooks, and event handlers; it must return swiftly, because Kerosene logs a Slow Callback Warning to `ViceHook.log` if any callback exceeds **5 ms** by default. The **Worker Fiber** handles asynchronous background jobs and is exempt from the 5 ms warning. Because ViceHook requires game natives to execute inside the elected game script thread fiber, confirm in `docs/ADDONS.md` whether Kerosene's worker fiber supports native calls; unless explicitly guaranteed, keep file I/O, preset parsing, and route precomputation on the worker fiber while issuing game natives in frame-sliced batches on the menu/script fiber.

Never block a script tick without yielding: ViceHook `0.20.0` release notes cited the game's hang watchdog at roughly 25 s (with `ViceHook.log` naming hanging plugins at **2 s** and **15 s**), while later `0.27.1`/`0.28.1` notes updated the warning to the game's real **30-second** limit. Kerosene's own open issues demonstrate the danger: `#345` blocks the game thread ~2.0 s per loadout apply, and `#368` freezes the entire trainer for 47–86 s during a synchronous 5.1–5.5 GB scan. For fault isolation, Kerosene traps access violations and transitions an addon to **Faulted** (automatically disabled) after **3 crashes within 30 seconds** by default.

### 3.2 API 1.3 Surfaces, Persistent Storage, and Hard Limits

| Category | Documented API 1.3 Functions / Files | Limit (Manageable in `Settings > Advanced > Addon Settings > Limits`) |
| --- | --- | --- |
| Menu UI | `menu_create`; buttons, switches, numeric inputs, text boxes, dropdowns; `item_set_saved(ctx, item, 1)` persists values to `values.ini`. | Max **4,096** rows between `menu_clear` calls; **128** options/dropdown; IDs **64** chars; labels/options **96** chars; descriptions **512** chars; typed text **128** chars. |
| HUD Widgets & Drawing | `draw_text`, `draw_text_ex`, `measure_text` (8 standard fonts or custom `font_load`), `draw_image`, `draw_image_glow`, `clip_begin`, `clip_end`, `world_to_screen`; `texture_load`, `texture_create`, `texture_update`, `texture_size`, `texture_release`; repositioned in `Settings > HUD Widgets`. | Max **16** HUD widgets/addon; **256** pictures/addon; **8,192** draw elements per widget per draw call. |
| Hotkeys & Input | `register_hotkey` (keyboard + optional Ctrl/Alt/Shift and/or 2-button pad combo; conflict-prevented; stored in `settings.ini`, edited in `Settings > Hotkeys > Addon Hotkeys`), `hotkey_remove`, `hotkey_state`, `hotkey_set_enabled`, `hotkey_get_info`, `add_hotkey_row`, `key_state`, `key_modifiers`, `text_typed`, `pad_state`, `mouse_state`, `mouse_in_hud`, `input_capture`, `block_key`, `input_name`. | Duplicate keys and conflicts strictly rejected; register any raw non-addon key via ViceHook `inputClaim` if used. |
| Events & Services | Named events across addons, ViceHook plugins, and Lua mods; game/story mission events (player death, entering a vehicle, wanted levels, mission checks); cross-addon services. | N/A. |
| Storage & Custom Data | `mods\Kerosene\addons\<addon_id>\`: `values.ini`, `vehicles.txt` & `peds.txt` (`category\|model name` or `category\|model name\|0xKEY`), `scenarios.txt` (`Label\|0xHASH` or `Label\|scenario_name`), `locations.txt` (`id\|x\|y\|z\|region\|district\|category\|flags\|name\|area`), `themes\*.ini`. | Max **2,000** entries per category (`vehicles`, `peds`, `scenarios`, `locations`); max **50** themes/addon. |
| Faults & Dependencies | `KEROSENE_ADDON_REQUIRES`; fault trapping; slow callback logging. | Max **32** dependency lines (**127** chars each); **3 crashes / 30 s** fault limit; **5 ms** slow callback threshold. |

---

## 4. GTA VI Script VM Rules and Async Spawning Pipeline

Do **not** carry GTA V / ScriptHookV memory assumptions into GTA VI `v1.0.2.1`. Every difference below is documented in ViceHook's `NATIVES.txt` (updated December 20, 2026) and README.

| Dimension | GTA V Legacy Assumption | GTA VI `v1.0.2.1` Reality **[VERIFIED]** | Direct Impact on Convoy Addon |
| --- | --- | --- | --- |
| Native Dispatch | 64-bit hash lookup via registration table | No registration table; each handler outputs its 64-bit ID when called with a negative arg count | Bind strictly via ViceHook SDK `natives.h` (6,820 of 6,829 known IDs bind on `1.0.2.1`); never hardcode addresses. |
| Argument Cells | Padded stack slots | 8-byte cells for arguments and results | Use typed ViceHook wrappers; verify raw arg packing when tracing. |
| `Entity` Handle | 32-bit `int` handle | **16-byte reference** (two 8-byte cells) | Store every convoy slot, driver, passenger, target, and vehicle as a full 16-byte `Entity`—never truncate to `int` or `uint32_t`. |
| `Vector3` Layout | 3 separate floats/slots | **Two 8-byte cells** (`x`, `y` in cell 0; `z` in cell 1) | Use ViceHook's `Vector3` type for offsets, coordinates, and distances. |
| Heading Unit | Degrees (`0.0–360.0`) | **Radians** | Compute formation rotations (`sin`/`cos` flank offsets), spawn headings, and guard post facings natively in radians; convert degrees only at UI/display edges. |
| Model Keys | 32-bit `joaat` hash | **64-bit model keys** (e.g., player key `0x6B13B6B43F959856`) | Parse and persist all model keys as `uint64_t` (`0x...`), never `uint32_t`. |
| Script Globals | Shared global array | No global array; shared state lives in module statics | Do not scan for GTA V script global indices. |
| Rendering | Script drawing natives | No script drawing natives; data-bound UI | Render convoy status bars and `world_to_screen` tags via Addon API 1.3 widgets or ViceHook's Direct2D click-through overlay. |
| Thread Ownership | Largely thread-agnostic | Ticks run inside one elected `PLAYER_PED_ID` game script thread (~100,000 call sites in 722 programs); **ped/entity flags belong to the thread that set them** | Set **and** clear all convoy ped/vehicle flags from the same elected thread; handle thread re-election if the thread ends. |
| Task Type Tokens | Static global enums | Program-local tokens (module order varies per script program) | Resolve tokens dynamically from the calling program's type ranges before spawning. |
| TLS Slot | Standard `gs:[0x58]` | VIctory redirects `gs:[0x58]` reads to `address + 0x80` | Code outside standard script context reading TLS must add `+0x80`; prefer staying inside ViceHook's tick. |
| Fault Handling | Unhandled crash | ViceHook guards native calls, logs once per native, returns zeros | Always validate returned handles/results; never assume a silent zero return succeeded. |

### 4.1 Six-Step Async Entity Spawning Protocol

GTA VI has **no synchronous `CREATE_PED` or `CREATE_VEHICLE`**. Prefer ViceHook SDK's `spawnPed`, `spawnVehicle`, and `spawnObject` wrappers documented in `docs/SPAWNING.md`. If invoking the underlying async natives (`VI_CREATE_PED_ASYNC`, `VI_CREATE_VEHICLE_ASYNC`, `VI_CREATE_OBJECT_ASYNC`) directly, follow this exact six-step sequence:

1. **Resolve the program-local task type token** by scanning the calling program's type ranges for its permanent 64-bit hash (generic task types crash the game): Objects = `0x5A67CA801EB43EC7`, Vehicles = `0xB160382E3F59FF92`, Peds = `0x50C400F33D4A0D55`.
2. **Call the async creation native** with the resolved token and 64-bit model key (no prior `REQUEST_MODEL` call is needed).
3. **Immediately pin the returned task** with the engine's strong-handle helper inside a script heap containing a pool for that task type; otherwise the weakly held pooled task is reclaimed within a frame.
4. **Read the task address dynamically** from the strong-handle slot on every poll—never cache a raw pointer, because the garbage collector moves the task within a frame.
5. **Poll across frames** (yielding each tick) until task status reaches **`5`**, then extract the **16-byte `Entity` reference at offset `+0x28`** of the task object.
6. **Release the strong-handle pin only after completion.** Releasing while the task is active corrupts the heap and crashes roughly 2 seconds later during an unrelated heap walk.

Apply Kerosene `0.13.1`'s spawning lessons defensively: spawns previously failed in certain story chapters until fixed, and slow spawns left extra late-arriving animals or people behind. Assign every queued spawn request a monotonic `generation_id`; if **Dismiss**, **Reset**, or **Unload** fires before status `5`, mark the request canceled so that upon completion its entity is immediately deleted and its strong pin cleanly released. Upstream ViceHook's built-in catalog covers 325 vehicles, roughly 1,000 peds, and roughly 13,500 props, extensible via Kerosene's addon `vehicles.txt` and `peds.txt` (`category|model name|0xKEY`).

---

## 5. Native Reference and Verification Gap Analysis

Public GTA VI native signatures below come from **non-primary community reverse-engineering forum posts** on UnknownCheats (`gta-vi-reversal-structs-offsets-4.html`) —not official Rockstar documentation. Cross-check every hash and full parameter list against ViceHook's `natives.h` and `projects.ethanaldrich.net/vicehook/natives.html` (derived from ScriptHook VI's NativeDB, CC BY 4.0, updated November 30, 2026) during Phase 0.

### 5.1 Driving, Escort, Combat, and Vehicle Native Mapping

| Mechanic / Function | GTA VI `1.0.2.1` Signature / Hash (UnknownCheats Forum — Verify in `natives.h`) | GTA V / FiveM Reference Analog (Behavioral Guide Only) | Verification Gap / Gotcha |
| --- | --- | --- | --- |
| Escort Vehicle in Formation | `TASK_VEHICLE_ESCORT`: `0xA0CFDBFFF0591B48` (`void TASK_VEHICLE_ESCORT(Entity, Entity ...` — truncated in forum excerpt) | `0x0FA6E4B75F302400`: `(Ped, Vehicle, Vehicle targetVehicle, int mode, float speed, int drivingStyle, float minDistance, int p7, float noRoadsDistance)` | Pull the full arg list from `natives.h`. On FiveM/GTA V, `mode` defines relative slot and `minDistance` is ignored if `drivingStyle` avoids traffic (Rushed honors it). Exact GTA VI `mode` ints are **unverified**—trace live. |
| Follow Entity (Vehicle or On-Foot) | `TASK_VEHICLE_FOLLOW`: `0xF9D91C4903ABA560` (`void TASK_VEHICLE_FOLLOW(Entity, Entity, Entity, float, int, int, int)`) | `0xFC545A9F0626E3B6`: `(Ped driver, Vehicle vehicle, Entity targetEntity, float speed, int drivingStyle, int minDistance)` | **7 parameters on GTA VI vs. 6 on GTA V**. Identify the extra `int` (or parameter shift) via `natives.h` and live tracing before calling. Useful when following an on-foot `Ped`. |
| Vehicle Headlights / State | `SET_VEHICLE_LIGHTS`: `0x6AD351829D60F5F1` (`void SET_VEHICLE_LIGHTS(Vehicle, int)`) | Analogous headlight mode int | Trace valid light mode ints on `1.0.2.1`. |
| Speed Limit When Inactive | `SET_VEHICLE_LIMIT_SPEED_WHEN_PLAYER_INACTIVE`: `0x79114035708A6BE3` (`void ..., bool`) | Disables distant/inactive driver slowdown | Set `false` for convoy vehicles so trailing escorts keep pace if context shifts. |
| Drive-To-Coord / Long Range | *Lookup in `natives.h`* | `TASK_VEHICLE_DRIVE_TO_COORD` / `_LONGRANGE` (`CTaskVehicleGotoLongRange` in RAGE/GTA V reference snippet) | Required for catch-up drive, waypoint regroup, and Personal Driver / Chauffeur mode; also inspect `ACDevkit/Kerosene` Auto Drive. |
| Driving Style / Speed / Skill | *Lookup in `natives.h`* | `SET_DRIVE_TASK_DRIVING_STYLE` (`0xDACE1BE37D88AF67`), `SET_DRIVE_TASK_CRUISE_SPEED`, `SET_DRIVE_TASK_MAX_CRUISE_SPEED`, `SetDriverAbility` (`0.0–1.0`), `SetDriverAggressiveness` (`0.0–1.0`) | Do **not** assume GTA V hashes or bit positions carry over to GTA VI. |
| Vehicle Chase / Ram | *Lookup in `natives.h`* | `TASK_VEHICLE_CHASE(Ped driver, Entity targetEnt)` | For an Aggressive interceptor slot pursuing fleeing hostile vehicles. |
| Drive-By & Turret Combat | *Lookup in `natives.h`* | `TASK_VEHICLE_AIM_AT_PED/COORD`, `TASK_VEHICLE_SHOOT_AT_PED/COORD`, `SET_DRIVEBY_TASK_TARGET`, `SET_MOUNTED_WEAPON_TARGET` | Needed for armed passenger drive-bys and mounted weapon escorts. |
| Seat Enter / Exit / Warp | *Lookup in `natives.h`* | `TASK_WARP_PED_INTO_VEHICLE(Ped, Vehicle, seatIndex)`, `TASK_ENTER_VEHICLE`, `TASK_LEAVE_VEHICLE` (`CVehicleEnterExitFlags`: `JustOpenDoor`, `JackIfOccupied`, `DontJackAnyone`, `WarpAfterTime`) | Verify GTA VI seat index conventions in `natives.h`—do **not** assume GTA V's driver seat index. |
| Dynamic Engine Fields | ViceHook `gameFieldGet` / `gameFieldSet` | Direct handling/memory writes | Confirmed field names in ViceHook `0.20.0+`: `vehicle.top_speed_modifier`, `vehicle.siren.state`, `ped.knock_off_vehicle` (read from game code; returns `"unavailable"` if build differs). |

### 5.2 Driving Style Flags and Bitmask Caution

No verified GTA VI `eVehicleDrivingFlags` bitmask table exists publicly as of December 21, 2026. For behavioral reference only, Vespura's community GTA V Driving Style Calculator documents these individual flag options: **Stop before vehicles**, **Stop before peds**, **Avoid vehicles**, **Stop at traffic lights**, **Use blinkers**, **Allow going wrong way** (when the correct lane is full, returns ASAP), **Drive in reverse gear** (`DF_DriveInReverse`), **Take shortest path** (allows dirt roads), **Reckless** (allow overtaking), **Ignore roads** (local pathing within ~200 m of player), **Ignore all pathing** (straight line), and **Avoid highways when possible**. That same tool lists 38 commonly observed Rockstar GTA V integer presets: `0`, `1`, `4`, `16`, `131`, `139`, `7785`, `7791`, `262144`, `262208`, `262275`, `525116`, `786468`, `786469`, `786475`, `786484`, `786485`, `786491`, `786597`, `786599`, `786603`, `786613`, `786619`, `786859`, `786981`, `790699`, `794660`, `2883621`, `2883755`, `17039360`, `17563684`, `34340900`, `537657381`, `537657515`, `1074272427`, `1074528293`, `1076369579`, and `1076631588`.

**Never hardcode GTA V bit positions (`1 << n`) or preset labels inside the GTA VI addon without live verification.** Instead, run ViceHook's native console tracer on `1.0.2.1` during Phase 1:

1. Open the ViceHook native console and execute `trace TASK_VEHICLE*` to log distinct game-script calls, decoded arguments, return values, and calling script threads to `ViceTrace.log` (plugin calls are excluded).
2. Trigger story chases, companion driving, police pursuits, and ambient traffic AI in-game to capture the exact `mode`, `drivingStyle` integers, speed floats, and trailing ints passed by GTA VI `1.0.2.1` scripts.
3. Run `trace count 10` during vehicle entry, siren activation, escort formation shifts, and drive-by combat to identify every active native involved.
4. Use `trace find <val>` (decimal or `0x` hex; `@FILE` supported; matches the low 32 bits of an argument/result or a pointed-to `u32`; max 6,000 lines) to isolate unknown native IDs carrying a target value, then run `untrace`.
5. Expose a **Raw Driving Style Int** field in the addon's **Advanced / Debug** submenu so testers can A/B test discovered GTA VI bitmasks live without recompiling.

Likewise, GTA V's static `strModelFlags` documented in the community GTA V Vehicle Flag Tool (`IS_VAN`, `IS_BUS`, `IS_BIG`, `TANDEM_SEATS`, `NO_DOORS`, `HAS_TRACKS`, `CAN_ENTER_IF_NO_DOOR`, `ATTACH_PED_TO_BODYSHELL`, `NO_WHEEL_BURST`, `INDESTRUCTIBLE`, `NO_WHEEL_BREAK`) are asset-metadata concepts only; enforce vehicle durability and seating constraints at runtime via verified GTA VI natives and ViceHook `gameFieldSet`.

---

## 6. Complete Customization Surface and Configuration Schema

Every option below maps into Kerosene menu pages created via `menu_create` and persists via `item_set_saved` (`values.ini`) or structured INI profiles inside `mods\Kerosene\addons\<addon_id>\`. Keep every dropdown list ≤ 128 items and total rows between `menu_clear` calls ≤ 4,096 by paginating large catalogs (325 vehicles, ~1,000 peds) by category plus search filter.

### 6.1 Squad, Fleet, and Visual Composition

| Config Key | Type / Range | Default **[DESIGN]** | Behavior / Customization Detail | Basis |
| --- | --- | --- | --- | --- |
| `fleet.escort_vehicle_count` | int `0–6` | `2` | Active escort vehicles (`0` = on-foot/passenger bodyguard squad only); cap expandable in debug. | **[DESIGN]** |
| `fleet.total_guard_cap` | int `1–16` | `7` | Active ped cap across vehicles and foot (mirrors `persistent-bodyguard`'s 7-guard cap). | / **[DESIGN]** |
| `slot[i].enabled` | bool | `true` (slots 0–1) | Per-vehicle-slot activation switch. | **[DESIGN]** |
| `slot[i].vehicle_mode` | enum | `MatchPlayer` | `FixedModel`, `MatchPlayer` (clones player vehicle model when spawned/catching up), `PresetClass`, `CustomKey`. | / **[DESIGN]** |
| `slot[i].vehicle_key` | `uint64` hex | `0x0` | 64-bit model key from ViceHook catalog (325 vehicles) or addon `vehicles.txt` (≤ 2,000 entries). | |
| `slot[i].crew_count` | int `1–8` | `2` | Driver + passengers up to max seats; supports `DriverOnly`, `FrontPair`, `FullVehicle`, `TurretPriority`. | **[DESIGN]** |
| `slot[i].seat_assignment` | bitmask/enum | `Auto` | Explicit seat order (`Driver`, `FrontPass`, `RearLeft`, `RearRight`, `MountedWeapon`/extra). | / **[DESIGN]** |
| `slot[i].ped_archetype[s]` | enum / `uint64` | `PrivateSecurity` | Archetypes from `persistent-bodyguard` (private security, coast guard, penthouse security, bouncers, Guardia, hitman, Valentina's bodyguard, female security; plus police, gangs, bikers, mafia, cartel across 32 models in `v1.1.x`) or custom `peds.txt` 64-bit key. | |
| `slot[i].apply_player_vehicle_mods` | bool | `false` | Clone paint, livery, and shop/factory parts from player car under `MatchPlayer` (pattern from ViceHook garage API). | / **[DESIGN]** |
| `slot[i].plate_text` | string (`≤ 8–12` chars) | `""` | Custom license plate override if matching C++/native equivalent to Lua `vh.vehicle_plate_set` is verified in Phase 1. | / **[DESIGN]** |
| `slot[i].lights_mode` | enum | `Auto` | `Auto`, `Off`, `On`, `HighBeam` via `SET_VEHICLE_LIGHTS` (`0x6AD351829D60F5F1`) — ints verified in Phase 1. | |
| `slot[i].siren_mode` | enum | `MatchPlayer` | `Off`, `LightsOnly`, `LightsAndAudio`, `CombatOnly`, `MatchPlayer` via `vehicle.siren.state` `gameFieldSet`. | / **[DESIGN]** |
| `slot[i].color_preset` / `livery` | enum / int | `Stock` | Unified convoy styling (matte black, tactical, match-leader) using ViceHook vehicle part/color calls. | / **[DESIGN]** |
| `fleet.spawn_distance_m` | float `5–60 m` | `12.0` | Spawn offset behind/beside player (avoids crowding 5 m in front; snap to road/dry ground). | / **[DESIGN]** |
| `fleet.auto_adopt_existing` | bool | `true` | Re-adopt surviving convoy entities after reload/rescan instead of spawning duplicates. | |

### 6.2 Formation, Positioning, and Catch-Up / Recovery

| Config Key | Type / Range | Default **[DESIGN]** | Behavior / Customization Detail | Basis |
| --- | --- | --- | --- | --- |
| `formation.preset` | enum | `ColumnTrail` | `ColumnTrail`, `ColumnLead`, `WedgeV`, `FlankLeft`, `FlankRight`, `DiamondBox`, `ParallelEscort`, `FreeFollow`, `ParkAndHold`. | **[GTA V ANALOG]** / **[DESIGN]** |
| `formation.slot_role[i]` | enum | `AutoFromPreset` | Per-vehicle escort mode mapped to verified GTA VI `TASK_VEHICLE_ESCORT` `mode` ints. | |
| `formation.min_distance_m` | float `3–80 m` | `8.0` | Passed to `TASK_VEHICLE_ESCORT` / `TASK_VEHICLE_FOLLOW`. Note FiveM caveat: traffic avoidance flags can ignore `minDistance` unless rushed mode is active. | |
| `formation.lateral_offset_m` | float `-15–+15 m` | `0.0` | Custom flank offset rotated by leader heading in **radians**. | / **[DESIGN]** |
| `formation.dynamic_narrow_collapse` | bool | `true` | Collapse flank/box formations to single column at low speed or on narrow urban roads. | **[DESIGN]** |
| `formation.on_foot_mode` | enum | `ParkWait` | `FollowInVehicle` (`TASK_VEHICLE_FOLLOW` player `Entity`), `DisembarkAndFollow`, `ParkAndGuard`, `CircleArea`. | / **[DESIGN]** |
| `catchup.ped_sprint_dist_m` | float `3–30 m` | `8.0` | On-foot guards switch walk → sprint beyond threshold (matches ViceMenu bodyguard fix). | |
| `catchup.acquire_car_enabled` | bool | `true` | When player vehicle is full or guards fall behind on foot, acquire a matching vehicle and drive after you. | |
| `catchup.acquire_car_dist_m` | float `25–200 m` | `55.0` | Distance threshold triggering autonomous vehicle acquisition. | **[DESIGN]** |
| `catchup.warp_enabled` | bool | `false` | Optional emergency teleport catch-up if vehicle exceeds `warp_distance_m` or stalls `> stuck_timeout_s`. | **[DESIGN]** |
| `catchup.warp_distance_m` | float `100–1,000 m` | `300.0` | Distance triggering rubber-band warp onto nearest dry ground/road (ViceHook teleport lesson: dry-ground search within 150 m). | / **[DESIGN]** |
| `catchup.no_roads_distance_m` | float `0–150 m` | `25.0` | Off-road fallback distance analog from GTA V `TASK_VEHICLE_ESCORT` `noRoadsDistance`. | |
| `catchup.stuck_timeout_s` | float `3–30 s` | `8.0` | If displacement `< 1.5 m` while leader moves, trigger reverse nudge (`DF_DriveInReverse` analog), task re-issue, or optional warp. | / **[DESIGN]** |
| `post.radius_m` | float `3–40 m` | `10.0` | Guard post alert/intruder warning radius (heading stored in **radians**). | / **[DESIGN]** |

### 6.3 Driving AI, Speed, and Personal Driver Interop

| Config Key | Type / Range | Default **[DESIGN]** | Behavior / Customization Detail | Basis |
| --- | --- | --- | --- | --- |
| `drive.base_cruise_speed` | float `5–90 m/s` (UI in km/h or mph) | `25.0` | Base speed passed to escort/follow tasks (`SET_DRIVE_TASK_CRUISE_SPEED` analog). | |
| `drive.max_catchup_speed` | float `10–120 m/s` | `55.0` | Boosted cap when lagging (speed-matching to leader + margin). | / **[DESIGN]** |
| `drive.match_leader_speed` | bool | `true` | Scale escort cruise speed dynamically toward player speed to prevent overshooting or brake-checking. | **[DESIGN]** |
| `drive.limit_when_inactive` | bool | `false` | Passes `false` to `SET_VEHICLE_LIMIT_SPEED_WHEN_PLAYER_INACTIVE` (`0x79114035708A6BE3`) so escorts keep moving normally. | |
| `drive.driver_ability` | float `0.0–1.0` | `1.0` | GTA V analog `SetDriverAbility`; verify GTA VI equivalent in Phase 1. | |
| `drive.driver_aggressiveness` | float `0.0–1.0` | `0.5` | GTA V analog `SetDriverAggressiveness`; verify GTA VI equivalent in Phase 1. | |
| `drive.style_preset` | enum | `EscortTactical` | `LawfulTraffic`, `EscortTactical`, `RushedChase`, `OffRoadDirect`, `StealthFollow`, `CustomFlags` (map to verified VI ints after Phase 1). | / **[DESIGN]** |
| `drive.style_raw_int` | int32 / hex | `0` | Direct `drivingStyle` override for live A/B testing of GTA VI bitmasks. | |
| `drive.flag_stop_for_vehicles` | bool | `true` | Expose individual flag toggles **only once mapped** via Phase 1 trace (GTA V reference set: stop for vehicles/peds, avoid vehicles, traffic lights, blinkers, wrong way, reverse, shortest path, reckless/overtake, ignore roads ~200 m, ignore all pathing, avoid highways). | |
| `drive.flag_obey_lights` | bool | `false` | Stop at red lights vs. run lights to hold convoy cohesion. | |
| `drive.flag_ignore_roads` | bool | `false` | Local off-road pathing (~200 m radius analog). | |
| `drive.flag_allow_wrong_way` | bool | `true` | Permit oncoming-lane overtaking when blocked. | |
| `drive.horn_clear_traffic` | bool | `false` | Horn pulse when blocked by ambient traffic (only if verified native exists). | **[DESIGN]** |
| `chauffeur.enabled` | bool | `false` | Player sits as passenger; AI driver routes player car to GPS waypoint. Coordinate with Kerosene Auto Drive (`#229`/`#181`, watching open issues `#351` Aggressive bug & `#333` optional route controller) rather than fighting it. | |
| `chauffeur.arrival_radius_m` | float `3–30 m` | `8.0` | Stopping radius at destination waypoint. | / **[DESIGN]** |

### 6.4 Combat, Rules of Engagement, and Weapons

| Config Key | Type / Range | Default **[DESIGN]** | Behavior / Customization Detail | Basis |
| --- | --- | --- | --- | --- |
| `combat.roe_posture` | enum | `Defensive` | `Passive` (hold fire), `Defensive` (protect player / return fire), `Aggressive` (engage hostiles on sight), `MarkedOnly` (attack marked targets only). | / **[DESIGN]** |
| `combat.all_guards_engage` | bool | `true` | Every guard joins active combat (fixes 1-guard-per-attacker behavior replaced in `persistent-bodyguard` `v1.0.2`). | |
| `combat.friendly_fire` | bool | `false` | Squad-on-squad damage toggle; never allow units to turn on player. | |
| `combat.protect_story_leads` | bool | `true` | Always treat Jason and Lucia as allies; suppress `MARK` on them when companions. | |
| `combat.target_protected_npcs` | bool | `true` | Allow taking down shop staff and protected ambient NPCs when ordered (`persistent-bodyguard` `v1.1.x` feature). | |
| `combat.confirm_kill_on_takedown` | bool | `true` | Ensure ordered takedowns finish targets rather than leaving them alive wounded. | |
| `combat.disembark_policy` | enum | `StayNearVehicle` | `MountedOnly`, `StayNearVehicle`, `FullAssault`, `NeverLeaveDriver` (driver remains as getaway). | **[DESIGN]** |
| `combat.vehicle_driveby` | bool | `true` | Passengers aim/shoot from vehicles (GTA V analogs: `TASK_VEHICLE_AIM_AT_*`, `TASK_VEHICLE_SHOOT_AT_*`, `SET_DRIVEBY_TASK_TARGET`, `SET_MOUNTED_WEAPON_TARGET`). | |
| `combat.chase_hostile_vehicles` | bool | `false` | Designate flank/rear slot to break formation and pursue fleeing enemy vehicles (`TASK_VEHICLE_CHASE` analog). | / **[DESIGN]** |
| `combat.weapon_preset[s]` | enum / `uint64` | `DefaultForArchetype` | Any game weapon per guard/slot; ViceMenu also documents `Standard`, `Rubber` (pistols, ARs), and `NonLethal` (snipers) rounds—expose if equivalent native works on NPCs in Phase 1. | |
| `combat.weapons_holstered` | bool | `false` | Global/per-unit holster/arm toggle (`Y` contextual order analog). | |
| `combat.accuracy` / `range` | float `0–100` / `m` | `75` / `60 m` | Accuracy and engagement leash radius before regrouping. | **[DESIGN]** |

### 6.5 Survivability, Durability, and State Hygiene

| Config Key | Type / Range | Default **[DESIGN]** | Behavior / Customization Detail | Basis |
| --- | --- | --- | --- | --- |
| `survive.ped_godmode` | bool | `false` | Invincible guards/drivers toggle. | |
| `survive.ped_health_mult` | float `0.5–10.0` | `1.5` | HP/armor multiplier for balanced (non-godmode) combat. | **[DESIGN]** |
| `survive.ped_no_knockoff` | bool | `true` | Keep bike/open-top escorts mounted via ViceHook `gameFieldSet("ped.knock_off_vehicle", ...)`. | |
| `survive.veh_indestructible` | bool | `false` | **Kerosene `0.14.2-alpha` lesson:** keep bumpers/parts attached (`#318`) and **explicitly revert on disable/dismiss/unload** so "destroy the vehicle" missions finish (`#275`). | |
| `survive.veh_auto_repair` | bool | `false` | **Kerosene `0.14.2-alpha` lesson:** repair **only when real damage exists** (`#256`)—unconditional repair makes occupants twitch and flickers the phone. | |
| `survive.veh_bulletproof_tires` | bool | `true` | Protect escort tires if verified GTA VI native exists (GTA V static metadata concept: `NO_WHEEL_BURST`, `1 << 25`). | **[GTA V ANALOG]** / **[DESIGN]** |
| `survive.veh_top_speed_mod` | float `0.5–3.0` | `1.0` | Per-escort top speed boost via ViceHook `gameFieldSet("vehicle.top_speed_modifier", ...)`; **always restore `1.0` (Stock)** on exit/dismiss (Kerosene `#320` lesson). | |
| `survive.veh_auto_replace_wrecked` | bool | `false` | Optional respawn timer if an escort vehicle is destroyed. | **[DESIGN]** |
| `survive.veh_replace_delay_s` | float `5–120 s` | `20.0` | Cooldown before dispatching a replacement vehicle. | **[DESIGN]** |
| `survive.force_field_exclude` | bool | `true` | Exclude convoy and recently exited player vehicles from aggressive repulsion (`0.14.2-alpha` lesson). | |

### 6.6 Controls, Orders, HUD Widgets, and Audio Cues

| Config Key | Type / Range | Default **[DESIGN]** | Behavior / Customization Detail | Basis |
| --- | --- | --- | --- | --- |
| `key.deploy_recall` | Addon hotkey / 2-button pad | Unbound (assign in Kerosene) | Deploy saved convoy or dismiss all via `register_hotkey`; never hardcode `F4`, `F5`, `F6`, `F7`, `F9`, `F10`, or `End`. | |
| `key.cycle_formation` | Addon hotkey / 2-button pad | Unbound | Cycle active formation preset (`ColumnTrail` → `WedgeV` → `DiamondBox` → …). | / **[DESIGN]** |
| `key.cycle_roe` | Addon hotkey / 2-button pad | Unbound | Cycle `Passive` / `Defensive` / `Aggressive` / `MarkedOnly`. | / **[DESIGN]** |
| `key.order_stay_follow` | Addon hotkey | `T` / `G` analogs (rebindable) | Order aimed unit or full squad to Stay / Follow (`Settings > Hotkeys > Addon Hotkeys`). | |
| `key.order_holster_arm` | Addon hotkey | `Y` analog | Toggle weapon holster/draw on aimed unit or squad. | |
| `key.order_post` | Addon hotkey | `H` analog | Post guard at player coords/heading or send unit back to post. | |
| `key.order_takedown` | Addon hotkey | `U` analog | Order takedown on aimed target (keyboard fallback documented in `persistent-bodyguard` `v1.1.x` where controller `TAKEDOWN` prompt fails). Do **not** place `MARK` and `TAKEDOWN` adjacent in native prompt menus; provide a controller-safe `register_hotkey` combo. | |
| `key.emergency_regroup` | Addon hotkey | Unbound | Force immediate regroup or warp catch-up. | / **[DESIGN]** |
| `hud.status_strip_enabled` | bool | `true` | Compact HUD widget (1 of 16) showing active vehicles/guards, state tag (`ESCORT`, `FOLLOW`, `COMBAT`, `STUCK`, `POST`, `HOLD`, `WARP`), and HP bars. | / **[DESIGN]** |
| `hud.world_markers_enabled` | bool | `true` | `world_to_screen` chevrons/distance tags on escort vehicles & marked target (primitives `≪ 8,192`/widget). | / **[DESIGN]** |
| `hud.map_blips_enabled` | bool | `true` | Tactical map/minimap markers via ViceHook `mapSpriteAdd` if bundling a loose texture dictionary for `vicerpf`'s mod loader. | / **[DESIGN]** |
| `hud.notifications_enabled` | bool | `true` | State-change notices matching Kerosene style (account for ultrawide scaling per Kerosene `#334`). | / **[DESIGN]** |
| `audio.radio_cues_enabled` | bool | `false` | Optional WAV/MP3 confirmation clips via ViceHook `audioPlay` / `audioPlayAt` (routes through Windows, not the game's mixer). | |
| `audio.cue_volume` | float `0.0–1.0` | `0.5` | Volume scalar for Windows-routed radio cues. | / **[DESIGN]** |

### 6.7 Persistence, Profiles, and Representative INI Layout

Persist scalar switches with `item_set_saved(ctx, item, 1)` (`mods\Kerosene\addons\<addon_id>\values.ini`), and store multi-vehicle presets, outfits, weapons, and guard posts in `convoy_presets.ini` plus `posts.ini` in the same folder. To prevent the pause-menu save-load crash reported in `persistent-bodyguard` `v1.0.2`, defer world re-adoption and respawning until the player ped and frame cadence stabilize after any load event. Add a localization lookup table (English first, extendable to Kerosene's multi-language setup including Chinese and Italian).

```ini
; mods\Kerosene\addons\io.github.<owner>.convoy-escort\convoy_presets.ini
; Sample named preset (overrides global defaults only where noted)
[preset.executive_escort]
display_name=Executive Escort
escort_vehicle_count=2
total_guard_cap=7
formation_preset=DiamondBox          ; overrides global default ColumnTrail
min_distance_m=8.0
lateral_offset_m=0.0
no_roads_distance_m=25.0
drive_style_preset=EscortTactical
drive_style_raw_int=0
base_cruise_speed_mps=25.0
max_catchup_speed_mps=55.0
match_leader_speed=1
limit_when_inactive=0
roe_posture=Defensive
all_guards_engage=1
friendly_fire=0
protect_story_leads=1
target_protected_npcs=1
confirm_kill_on_takedown=1
veh_auto_repair=0
veh_indestructible=0
ped_godmode=0
acquire_car_enabled=1
acquire_car_dist_m=55.0
ped_sprint_dist_m=8.0
warp_enabled=0
warp_distance_m=300.0
stuck_timeout_s=8.0

[preset.executive_escort.slot0]
vehicle_mode=MatchPlayer
vehicle_key=0x0000000000000000
crew_count=2
seat_assignment=Auto
ped_archetype_0=PrivateSecurity
ped_archetype_1=PrivateSecurity
lights_mode=Auto
siren_mode=MatchPlayer
apply_player_vehicle_mods=0
plate_text=

[post.safehouse_gate]
model_key=0x0000000000000000
x=0.0
y=0.0
z=0.0
heading_rad=0.0
radius_m=10.0
weapon_key=0x0000000000000000
roe_posture=Defensive
```

---

## 7. Architecture, State Machine, and Frame-Budget Design

Split the C++17 `.asi` into decoupled modules so native bindings, ViceHook quirks, and Kerosene UI remain isolated and offline-testable (following ViceHook's stand-in `selftest.exe` pattern).

| Source Module | Responsibility | Fiber / Thread Affinity |
| --- | --- | --- |
| `addon_entry.cpp` | `kerosene_addon_info`, `kerosene_addon_init`, `kerosene_addon_shutdown`; ABI and build (`1.0.2.1`) verification; fault guard; clean unregister. | Kerosene lifecycle |
| `config_store.cpp` | `values.ini`, `convoy_presets.ini`, `posts.ini`, `vehicles.txt`, `peds.txt` parsing and atomic writes; migration; localization strings. | Worker fiber (I/O) + immutable snapshots |
| `spawn_manager.cpp` | Async creation queue (`spawnPed`/`spawnVehicle` or `VI_CREATE_*_ASYNC`), `generation_id` cancellation, strong-handle tracking, status `5` polling, `+0x28` extraction, delayed pin release. | Script/menu tick (1–2 task advances/frame **[DESIGN]**) |
| `native_adapter.cpp` | All GTA VI `1.0.2.1` native calls (16-byte `Entity`, 2-cell `Vector3`, radians, 64-bit keys), `gameFieldGet`/`Set`, dynamic flag ownership tracking, fallback logging. | Elected script thread only |
| `convoy_brain.cpp` | Per-unit FSM, formation offset math (radians), stuck detection, speed-matching ramp, vehicle re-acquisition, ROE threat evaluator, post sentry loop. | Menu tick (`< 2 ms` budget **[DESIGN]**) |
| `order_input.cpp` | Kerosene `register_hotkey` bindings, aim-lock target detection, contextual command routing, `input_capture`/`block_key` safety, debouncing. | Menu tick |
| `ui_menu.cpp` | Paginated Kerosene menus (≤ 4,096 rows, ≤ 128 dropdown items), Live Diagnostics / Raw Flags debug page, Turn Everything Off / Reset hooks. | Menu fiber (`< 5 ms` limit) |
| `hud_widgets.cpp` | Up to 16 API 1.3 HUD widgets (status strip, `world_to_screen` chevrons, target indicator), custom fonts/textures, optional `audioPlayAt` cues. | HUD draw callback (`≪ 8,192` prims/widget) |
| `diagnostics.cpp` | Rate-limited event ring buffer (`ViceHook.log`-safe), chapter/layer/version dump, offline parser and radian math `selftest`. | Lock-free / worker flush |

### 7.1 Per-Unit Convoy State Machine

Each convoy slot runs an independent 14-state machine so a single stuck or faulted vehicle never stalls the rest of the escort.

| State | Entry Trigger | Active Action / Native Strategy | Exit Condition(s) |
| --- | --- | --- | --- |
| `UNSPAWNED` | Slot enabled, reset, or wrecked cooldown | Idle | Deploy or auto-respawn timer expires → `SPAWNING` |
| `SPAWNING` | Spawn requested | Enqueue vehicle + crew async tasks with `generation_id`; poll status `5` + pin | All entities valid → `BOARDING` (or `HOLDING_POST`); canceled → cleanup & `UNSPAWNED`; timeout → retry backoff |
| `BOARDING` | Crew outside assigned seat | `TASK_ENTER_VEHICLE` (optional warp after timeout, GTA V `WarpAfterTime` analog) | Seated → `ESCORTING` / `CHAUFFEUR` |
| `ESCORTING` | Player in vehicle, unit seated | `TASK_VEHICLE_ESCORT` (`0xA0CFDBFFF0591B48`) with formation `mode`, speed-matched cruise, `drivingStyle`, `minDistance` | Player exits → `FOLLOWING_ON_FOOT` / `PARK`; threat → `COMBAT_IN_VEHICLE`; stuck → `STUCK_RECOVERY`; lag → `CATCHUP_DRIVE` |
| `FOLLOWING_ON_FOOT` | Player exits vehicle | Per `on_foot_mode`: `TASK_VEHICLE_FOLLOW` (`0xF9D91C4903ABA560`) or disembark & guard follow (sprint `> 8 m`) | Player enters vehicle → `ESCORTING`; threat → `COMBAT_ON_FOOT` / `COMBAT_IN_VEHICLE`; far lag → `CATCHUP_DRIVE` |
| `CHAUFFEUR` | Player in passenger seat + waypoint | Route to GPS waypoint (defer to Kerosene Auto Drive or `DRIVE_TO_COORD_LONGRANGE` analog) | Within `arrival_radius_m` → `PARK`; canceled → `ESCORTING` |
| `HOLDING_POST` | Posted at coords/heading (rad) | Idle facing heading; warn intruder inside `post.radius_m`; fight if ignored; return after clear | Area clear → return to post; recall → `FOLLOWING_ON_FOOT` / `ESCORTING` |
| `COMBAT_IN_VEHICLE` | Hostile detected + `roe != Passive` | Drive-by/turret aim & shoot (`MountedOnly`) or pursue fleeing car (`TASK_VEHICLE_CHASE` analog) | Disembark policy hit → `COMBAT_ON_FOOT`; cleared / out of leash → `ESCORTING` |
| `COMBAT_ON_FOOT` | Dismounted threat engagement | All-guards-engage hostile or marked target; enforce `protect_story_leads` & confirm kill | Threat cleared → `BOARDING` / `FOLLOWING_ON_FOOT` / `HOLDING_POST` |
| `STUCK_RECOVERY` | Displacement `< 1.5 m` for `stuck_timeout_s` | Brief reverse nudge (`DF_DriveInReverse` analog) + task re-issue | Moves freely → previous state; fails twice & `warp_enabled` → `CATCHUP_WARP` |
| `CATCHUP_DRIVE` | Lag `> acquire_car_dist_m` or player car full | Boost to `max_catchup_speed` (acquire matching car if on foot); `limit_when_inactive = false` | Inside formation band → `ESCORTING`; exceeds `warp_distance_m` & `warp_enabled` → `CATCHUP_WARP` |
| `CATCHUP_WARP` | Emergency regroup or warp threshold | Snap to nearest valid road / dry ground (`≤ 150 m` search), preserve heading (rad), zero velocity | Valid placement → `ESCORTING` / `FOLLOWING_ON_FOOT` |
| `DISMISSED` | Dismiss / Reset / Unload / Turn Everything Off | Cancel pending spawns, restore `top_speed_modifier` & `indestructible` flags, delete or release entities | Complete → `UNSPAWNED` |
| `FAULTED` | Repeated native zero returns / invalid entity | Stop ticking unit, log rate-limited error, isolate from other slots | Manual Reset / re-deploy |

Keep runtime overhead strictly inside the game's frame envelope. Never execute synchronous heap scans, blocking sleeps, or bulk weapon/loadout loops on the menu fiber: Kerosene flags callbacks slower than **5 ms**, ViceHook warns at **2 s** and **15 s**, and the game's watchdog kills the process at roughly **25–30 s**. As a **[DESIGN]** target, stagger AI task refreshes round-robin (1 unit per N frames, roughly 4–10 Hz per unit rather than re-issuing `TASK_VEHICLE_ESCORT` to all six vehicles every frame), rate-limit `ViceHook.log` messages even on ViceHook's async logger, and wire Kerosene's **Turn Everything Off**, **Reset**, and **Unload Kerosene** paths (`kerosene_addon_shutdown`) so every modified vehicle boost, indestructible flag, and active task reverts cleanly.

---

## 8. Gemini Antigravity Agent Execution Plan

Execute these eight phases strictly sequentially; do not skip Phase 0 or Phase 1.

1. **Phase 0 — Repository, Header, and License Audit:** Inspect `ACDevkit/Kerosene` (`docs/ADDONS.md`, addon SDK header, `build.bat`, `src/` bodyguard and Auto Drive code — MIT) and `0x000NULL/vicehook` (`docs/SPAWNING.md`, `docs/PLUGINS.md`, `docs/NATIVES.txt`, `natives.h`, `docs/INSTALL.md`, `docs/COMPAT.md` — MIT). Also review `affifuddin-hazam/persistent-bodyguard` (GPL-3.0 — **study mechanics only unless licensing this addon GPL-3.0**) and `Lorkydey/MangoMenu` (check its archive `LICENSE` before reading or adapting anything). Confirm exact API 1.3 struct definitions, full `natives.h` parameter lists for `0xA0CFDBFFF0591B48` (`TASK_VEHICLE_ESCORT`) and `0xF9D91C4903ABA560` (`TASK_VEHICLE_FOLLOW`), seat index conventions, and vehicle-mod/color/plate/weapon native hashes.
2. **Phase 1 — Live Runtime Native Tracing (`v1.0.2.1`):** Launch GTA VI `v1.0.2.1` under ViceHook `0.27.0+` / `0.28.1` and Kerosene `0.14.1-alpha` or `0.14.2-alpha`. Run `trace TASK_VEHICLE*`, `trace SET_DRIVE*`, `trace count 10`, and `trace find` to record GTA VI's real `mode` enum integers, the 7th parameter of `TASK_VEHICLE_FOLLOW`, valid `SET_VEHICLE_LIGHTS` values, real `drivingStyle` bits, drive-by/turret natives, ammo-type compatibility on NPCs, and relationship-group/ally natives. Commit verified results to `docs/NATIVE_FINDINGS_1021.md`.
3. **Phase 2 — Minimal Addon Skeleton & Hot-Reload Smoke Test:** Compile `ConvoyEscort.asi` with MSVC x64 (`/std:c++17 /O2 /EHsc /MT /LD /utf-8 /W3 /Brepro`), export `kerosene_addon_info` (`abi_minor = 3`), `kerosene_addon_init`, and `kerosene_addon_shutdown`, verify `KEROSENE_OK` under Kerosene `0.14.1-alpha` / `0.14.2-alpha`, register one menu page and one conflict-free hotkey, test `Insert` / Rescan hot reload, and add an offline unit-test binary covering INI parsing and radian formation math.
4. **Phase 3 — Async Spawn Queue & Safe Cleanup:** Build `spawn_manager.cpp` using ViceHook `spawnVehicle`/`spawnPed` (or the 6-step pinned task sequence in Section 4.1) with `generation_id` cancellation and clean `DISMISSED` deletion. Verify zero stray spawns and zero heap crashes across 50 rapid deploy/dismiss cycles and multiple story chapters.
5. **Phase 4 — Escort, Follow, Formation & Catch-Up Core:** Build `convoy_brain.cpp` with round-robin ticks, `TASK_VEHICLE_ESCORT`, `TASK_VEHICLE_FOLLOW` (on-foot target), speed matching, `SET_VEHICLE_LIMIT_SPEED_WHEN_PLAYER_INACTIVE(false)`, `STUCK_RECOVERY`, matching-vehicle acquisition, >8 m ped sprint, optional warp-to-dry-ground (`≤ 150 m`), and Personal Driver / Auto Drive interop.
6. **Phase 5 — Combat, ROE, Guard Posts & Contextual Orders:** Add relationship groups (Jason/Lucia always allies, never hostile to player), all-guards-engage logic, protected-NPC targeting toggle, takedown kill confirmation, drive-by/turret support, holster/arm, weapon/ammo selection, and Guard Post patrol/return loop—avoiding adjacent `MARK`/`TAKEDOWN` native prompt entries and binding controller-safe Addon API 1.3 hotkeys.
7. **Phase 6 — Full Customization UI, HUD Widgets & Persistence:** Wire every Section 6 option into paginated Kerosene menus (≤ 4,096 rows, ≤ 128 dropdown items), `vehicles.txt`/`peds.txt` custom loaders (≤ 2,000 entries), atomic `values.ini` + `convoy_presets.ini` + `posts.ini` saves, repositionable HUD status strip and `world_to_screen` markers (≤ 16 widgets, `≪ 8,192` primitives), optional `mapSpriteAdd` blips and `audioPlayAt` cues, plus Auto Repair (real damage only), Indestructible (clean revert), and `top_speed_modifier` (stock revert) hygiene.
8. **Phase 7 — Cross-Layer QA, Fault Testing & Packaging:** Execute Section 9 acceptance checks, ship an explicit `LICENSE` plus `.sha256` checksums, and prepare optional Kerosene Workshop metadata (`docs/WORKSHOP.md`) so updates preserve user settings and presets.

---

## 9. Acceptance Criteria and Verification Checklist

| # | Test Scenario | Pass Criterion |
| --- | --- | --- |
| 1 | Menu Lock-In & Load | Loads as `.asi` inside **Kerosene `0.14.1-alpha` and `0.14.2-alpha`** (`ViceHook 0.27.0` / `0.28.1`); zero duplicate `ViceHook.dll`; appears in Kerosene's addon menu with no switch to ViceMenu or MangoMenu. |
| 2 | Multi-Layer & Input | Tested on primary layer (`VODKA 0.8.1` — verify `worldGetAll` reads peds and objects, `#83` — plus `larp`, `VIctory`, or `darner` as available); zero collision with `F4`/`F5`/`F6`/`F7`/`F9`/`F10`/`End`; DualSense/Xbox pad hotkeys respond. |
| 3 | Frame Budget & Watchdog | Zero Kerosene `5 ms` slow-callback warnings during steady escort; zero ViceHook `2 s`/`15 s` hang logs; zero 25–30 s watchdog kills across a 15 min city + highway run. |
| 4 | Async Spawn & Cleanup | 50 rapid Deploy → Dismiss cycles produce zero delayed stray entities, zero heap-corruption crashes (~2 s post-spawn), and zero leaked strong-handle pins. |
| 5 | Escort / Follow / Catch-Up | Units hold configured formation through urban/highway turns; switch cleanly to `FOLLOWING_ON_FOOT` on exit; sprint `> 8 m`; acquire a matching vehicle when player car is full or left behind; recover from walls/stalls. |
| 6 | Combat & Story Safety | All units join combat; never attack player, Jason, or Lucia; `MARK` suppressed on companions; protected-NPC toggle and takedown kill confirmation work; controller order hotkeys function without relying on the broken native `TAKEDOWN` prompt. |
| 7 | Vehicle State Hygiene | Toggling `veh_indestructible` off allows story "destroy the vehicle" missions to complete; `veh_auto_repair` causes no occupant twitching or phone flicker; `veh_top_speed_mod` reverts to `1.0` on exit/dismiss/unload. |
| 8 | Persistence & Reload Safety | Presets, `values.ini`, and guard posts survive full restart; existing world guards are re-adopted without duplication; loading a save from the pause menu does not crash (regression test against `persistent-bodyguard` `v1.0.2`). |
| 9 | Limits & Fault Isolation | Stays inside all Addon API 1.3 caps (≤ 16 widgets, ≤ 256 textures, ≤ 8,192 prims/widget, ≤ 4,096 rows, ≤ 128 dropdown items, ≤ 2,000 custom entries/category); `Turn Everything Off`, `Reset`, and `Unload Kerosene` revert active effects cleanly. |
| 10 | Story Chapter Coverage | Convoy deployment succeeds across at least 2 story chapters and interior-to-exterior transitions (guarding against `0.13.1` chapter-specific spawn failures). |
| 11 | License Compliance | Shipped `LICENSE` accurately matches code provenance: GPL-3.0 if any `persistent-bodyguard` code is reused, or MIT/custom only if clean-room implemented atop MIT `ViceHook` and `Kerosene`. |