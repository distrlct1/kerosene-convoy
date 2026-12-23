# Kerosene Convoy — Phases 4–7 Roadmap & Locked Decisions

> Planned design and verified GTA VI `v1.0.2.1` constraints.
> Do not treat items here as implemented; implemented truth lives in `docs/architecture.md` and `docs/progress.md`.

## 1. Locked Core Architecture & Product Rules

- **Mode separation (driven by who holds the wheel — no "Getaway Mode" menu toggle):**
  - **VIP Chauffeur (Phase 6):** AI drives, player is passenger, calm trips only.
  - **Cruise Escort (Base + Phase 4):** Player drives, no wanted level / no gunfire; fleet follows and auto-switches `Calm` / `Cut-Up`.
  - **Hot Getaway (Phase 5 + Phase 7):** Player drives while wanted or under fire; fleet automatically engages pursuers and stands ready for the `Distract Law` decoy breakoff.
- **Explicitly rejected ideas (do not build):**
  - No walk-up door-intercept / seat-shuffle getaway system (avoids carjack animation traps and musical chairs under fire).
  - No waypointless AI flee loop as a primary escape mechanic (flee AI loops endlessly instead of losing cops).
  - Never fight Rockstar's built-in companion follow AI by forcing the inactive protagonist into a separate fleet car.
- **Protagonist detection:** Always detect the active player dynamically (never hardcode Jason or Lucia).
- **UI hard limits:** `KEROSENE_MAX_MENUS = 32`, no `menu_destroy()`, no menu-back API; strict UI isolation in `src/ui_menu.cpp`.

---

## 2. Phase 4 — Standstill Gap & Auto Traffic Mood (`Calm` / `Cut-Up`)

- **Goal:** Prevent bumper-nudging at stops and let Clip A adapt smoothly between relaxed cruising and aggressive traffic weaving.
- **Confirmed signals only:** `GET_ENTITY_SPEED` (`speed_mps`) and wrapped heading delta from `GET_ENTITY_HEADING`.
- **Standstill gap:** Enter when `in_vehicle && speed_mps < 1.0` for `>= 0.5 s`; exit at `speed_mps >= 2.5`. Add `+3.0 m` relative offset on top of each car's target pursuit distance and force `SET_VEHICLE_IS_RACING(false)`.
- **Mood switching (all values in named constants for easy tuning):**
  - `Calm -> CutUp`: `speed_mps >= 20.0` OR (`speed_mps >= 10.0` AND yaw-rate sign reversal `> 0.25 rad/s` within `2.5 s` — single steady 90° turns stay `Calm`).
  - `CutUp -> Calm`: `speed_mps <= 14.0` AND no weaving burst, after `>= 3.0 s` dwell.
- **Actuation:** Clip A only (`SET_VEHICLE_IS_RACING` + `SET_TASK_VEHICLE_CHASE_IDEAL_PURSUIT_DISTANCE`, `+2.0 m` buffer in `Calm`, `0.0 m` in `CutUp`). Preserve per-slot pack offsets; never re-dispatch `TASK_VEHICLE_CHASE`.
- **Reset:** Clear mood, weaving history, and standstill state on hold, dismiss, player leaving vehicle, or respawn.

---

## 3. Phase 5 — Combat Escort (Idea 3)

- **Goal:** Automatic combat support when the player is wanted or attacked — fleet shoots and rams cops/gangs with clean safe-targeting.
- **Verified `v1.0.2.1` building blocks (from Kerosene `bodyguards.cpp` / `engine_vicehook.cpp` / `weapons.cpp`):**
  - `SET_PED_RELATIONSHIP_GROUP_HASH`, `SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH`, `SET_PED_COMBAT_ATTRIBUTES`, `SET_PED_COMBAT_MOVEMENT`, `TASK_COMBAT_PED`.
  - Arm NPCs item-by-item via `VI_GIVE_ITEM_TO_PED_ASYNC` on a worker fiber.
- **Known `v1.0.2.1` blockers / gaps to verify before coding:**
  - `GIVE_WEAPON_TO_PED`, `SET_PED_CAN_DO_DRIVE_BY`, and `SET_PED_AS_COP` are **ABSENT** from `natives.h`.
  - `_GIVE_WEAPON_COLLECTION_TO_PED` gives NPCs nothing.
  - Police ped models (`joaat("COP")`) turn hostile when wanted — block or warn against using cop ped models as escort guards.
  - `TASK_DRIVE_BY`, `GET_ENTITY_PLAYER_IS_FREE_AIMING_AT`, and ramming flags on `SET_TASK_VEHICLE_CHASE_BEHAVIOR_FLAG` are **UNCONFIRMED**.

---

## 4. Phase 6 — VIP Motorcade / Rydeme Chauffeur (Idea 2)

- **Goal:** Calm `Lead -> VIP -> Tail` motorcade with waypoint drive, hold `A` confirm, speed up/slow down controls, and free Skip Travel.
- **Locked Solo / Duo seat rule:**
  - **Solo:** Any fleet vehicle with `>= 2` seats works (coupe = front passenger, 4-seater = rear).
  - **Duo (both protagonists active):** Auto-select a `>= 4` seat fleet vehicle as the VIP car (both sit in back). If the entire fleet is 2-seaters, block Chauffeur with a plain notice (`"Duo Chauffeur requires a 4-seat vehicle"`).
- **Mid-ride attack rule (default):** Lead and Tail cars defend (Phase 5) while VIP keeps driving; player can bail out to drive themselves.
- **Verified `v1.0.2.1` building blocks (from Kerosene `autodrive.cpp`):**
  - `IS_WAYPOINT_ACTIVE`, `_GET_WAYPOINT_COORDS`, `TASK_VEHICLE_DRIVE_TO_COORD`, `TASK_VEHICLE_DRIVE_WANDER` (GPS bit `0x4000000`), `SET_DRIVE_TASK_CRUISE_SPEED`, `SET_PED_INTO_VEHICLE`.
- **Known `v1.0.2.1` blockers / gaps to verify before coding:**
  - `DO_SCREEN_FADE_OUT` / `DO_SCREEN_FADE_IN` and `GET_FIRST_BLIP_INFO_ID` are **ABSENT** from `natives.h`. For Skip Travel fade, use Kerosene `draw_poly` black fade overlay (or trace native Rydeme calls via ViceHook `ViceTrace.log`).
  - `TASK_ENTER_VEHICLE` flags and `_TASK_VEHICLE_DRIVE_TO_DESTINATION_2` are **UNCONFIRMED**.

---

## 5. Phase 7 — Fleet "Distract Law" Decoy (Idea 1)

- **Goal:** Separate decoy mechanics from visuals; one-button / hold-wheel command breaks off decoy unit(s) to draw police away, followed by off-screen connected-road regroup avoiding cul-de-sacs.
- **Verified `v1.0.2.1` building blocks (from Kerosene `addons.cpp` / `input.cpp` / `player.cpp`):**
  - Custom radial hold prompt via Kerosene API 1.3 `api_pad_state`, `input_capture`/`block_key`, and `draw_circle`/`draw_arc`/`draw_poly`/`draw_text` (no native HUD wheel hook exists).
  - Wanted suppression: `CLEAR_PLAYER_WANTED_LEVEL`, `SET_MAX_WANTED_LEVEL`, `_SET_DISABLE_PLAYER_WANTED_LEVEL`.
  - Closest road node: `GET_CLOSEST_VEHICLE_NODE_WITH_HEADING`.
- **Known `v1.0.2.1` blockers / gaps to verify before coding:**
  - `SET_PLAYER_WANTED_LEVEL`, native `DISTRACT`/`DECOY`/`EVADE`, and `GET_NTH_CLOSEST_VEHICLE_NODE_WITH_HEADING` are **ABSENT** from `natives.h`.
  - `IS_SPHERE_VISIBLE`, `IS_ENTITY_ON_SCREEN`, road-node cul-de-sac bitmasks (`GET_VEHICLE_NODE_PROPERTIES`), `PAD` D-Pad/RB/A hashes, `SET_POLICE_IGNORE_PLAYER`, `REPORT_CRIME`, and `_HAS_PLAYER_BEEN_FOUND_BY_LAW_ACTIVE_SEARCH` are **UNCONFIRMED**.
