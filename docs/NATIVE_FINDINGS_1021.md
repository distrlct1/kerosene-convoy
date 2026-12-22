# GTA VI `v1.0.2.1` Native Findings

Verified statically against `third_party/vicehook/sdk/inc/natives.h` (build `1794606036`, Xbox Series `1.0.2.1`).
Items marked **[PENDING PHASE 1 LIVE TRACE]** must be captured in-game using ViceHook's native console (`trace TASK_VEHICLE*`, `trace SET_DRIVE*`, `trace count 10`, `trace find <val>`).

---

## 1. Verified `natives.h` Signatures (`v1.0.2.1`)

### Driving, Escort & Follow
| Native | Hash | Exact `natives.h` Signature | Confidence |
| --- | --- | --- | --- |
| `TASK_VEHICLE_ESCORT` | `0xA0CFDBFFF0591B48` | `void (Entity p0, Entity p1, Entity p2, int p3, float p4, Hash p5, float p6)` | corroborated (7 args, vs 9 in GTA V) |
| `TASK_VEHICLE_FOLLOW` | `0xF9D91C4903ABA560` | `void (Entity p0, Entity p1, Entity p2, float p3, Hash p4, int p5, BOOL p6)` | corroborated (7th param is `BOOL p6`) |
| `TASK_VEHICLE_DRIVE_TO_COORD` | `0x9A6288581D5D55D0` | `void (Entity p0, Entity p1, Vector3 p2, float p3, int p4, Hash p5, int p6, float p7, float p8)` | corroborated |
| `TASK_VEHICLE_DRIVE_TO_DESTINATION` | `0xEBCABA7C80DBE5F2` | `void (Entity p0, Entity p1, Vector3 p2, float p3, Hash p4, int p5, float p6, float p7, BOOL p8, BOOL p9)` | corroborated |
| `TASK_VEHICLE_DRIVE_WANDER` | `0x62CC82FFB7FEBD6A` | `void (Entity p0, Entity p1, float p2, Hash p3, BOOL p4)` | corroborated (`0x4000000` follows GPS route) |
| `TASK_VEHICLE_CHASE` | `0xFC9C4CACC3F7571C` | `void (Entity p0, Entity p1, int p2)` | corroborated |
| `TASK_VEHICLE_PARK` | `0x9715C8B1F0C1CB16` | `void (Entity p0, Entity p1, Vector3 p2, float p3, int p4, float p5, BOOL p6)` | corroborated |
| `SET_DRIVE_TASK_CRUISE_SPEED` | `0x82CE26F7A3647B42` | `void (Entity p0, float p1)` | corroborated |
| `SET_DRIVE_TASK_DRIVING_STYLE` | `0x827750982531E41C` | `void (Entity p0, Hash p1)` | corroborated |
| `SET_DRIVE_TASK_MAX_CRUISE_SPEED` | `0x460F48B9BFB5A556` | `void (Entity p0, float p1)` | corroborated |
| `SET_DRIVER_ABILITY` | `0xFBD03A3C4E6A0057` | `void (Entity p0, float p1)` | corroborated |
| `SET_DRIVER_AGGRESSIVENESS` | `0x35EFB1C358CE09F7` | `void (Entity p0, float p1)` | corroborated |
| `SET_TASK_VEHICLE_CHASE_BEHAVIOR_FLAG` | `0xC9F2CE183399A553` | `void (Entity p0, int p1, BOOL p2)` | corroborated |
| `SET_TASK_VEHICLE_CHASE_IDEAL_PURSUIT_DISTANCE` | `0x5341B1229C649BD0` | `void (Entity p0, float p1)` | corroborated |
| `GET_CLOSEST_VEHICLE_NODE_WITH_HEADING` | `0x34DBCCABDC3002B3` | `BOOL (Vector3 p0, Any p1, Any p2, int p3, float p4, BOOL p5)` | corroborated |

### Vehicle State, Durability & Lights
| Native | Hash | Exact `natives.h` Signature | Confidence |
| --- | --- | --- | --- |
| `SET_VEHICLE_LIGHTS` | `0x6AD351829D60F5F1` | `void (Entity p0, int p1)` | corroborated |
| `SET_VEHICLE_FULLBEAM` | `0x9408EC238C9C66B2` | `void (Entity p0, BOOL p1)` | inferred-medium |
| `SET_VEHICLE_SIREN` | `0x1B9107B9A2DDFF65` | `void (Entity p0, BOOL p1)` | inferred-high |
| `SET_VEHICLE_HAS_MUTED_SIRENS` | `0xA8F21F3C1960BF50` | `void (Entity p0, BOOL p1)` | inferred-high |
| `SET_VEHICLE_LIMIT_SPEED_WHEN_PLAYER_INACTIVE` | `0x79114035708A6BE3` | `void (Entity p0, BOOL p1)` | corroborated |
| `SET_VEHICLE_STOP_INSTANTLY_WHEN_PLAYER_INACTIVE` | `0xB7AF8A9837B1EC7B` | `void (Entity p0, BOOL p1)` | corroborated |
| `SET_VEHICLE_FIXED` | `0x562E51A9867EED7D` | `void (Entity p0)` | corroborated |
| `GET_VEHICLE_ENGINE_HEALTH` | `0xBC4DDF7E6F240053` | `float (Entity p0)` | corroborated |
| `SET_VEHICLE_ENGINE_HEALTH` | `0x74B9AB107423A466` | `void (Entity p0, float p1)` | corroborated |
| `GET_VEHICLE_BODY_HEALTH` | `0x81CC3E91BDEEC47A` | `float (Entity p0)` | corroborated |
| `SET_VEHICLE_BODY_HEALTH` | `0x0D73985FAA33551B` | `void (Entity p0, float p1)` | corroborated |
| `SET_VEHICLE_TYRES_CAN_BURST` | `0xCAEF901A142F5B16` | `void (Entity p0, BOOL p1)` | corroborated |
| `SET_VEHICLE_WHEELS_CAN_BREAK` | `0xFD8A04887C6EC83B` | `void (Entity p0, BOOL p1)` | corroborated |
| `SET_VEHICLE_STRONG` | `0x36077FC254CEAAEA` | `void (Entity p0, BOOL p1)` | corroborated |
| `SET_VEHICLE_ON_GROUND_PROPERLY` | `0xFE1F80AD8D9CCCDA` | `BOOL (Entity p0, BOOL p1, int p2, BOOL p3)` | corroborated |
| `GET_PED_IN_VEHICLE_SEAT` | `0x8F49AC9944BF22DD` | `Entity (Entity p0, int p1)` | corroborated |
| `IS_VEHICLE_SEAT_FREE` | `0x355B131B1FAD3E4E` | `BOOL (Entity p0, int p1)` | corroborated |
| `IS_VEHICLE_DRIVEABLE` | `0xF09D8C864792D64E` | `BOOL (Entity p0, BOOL p1, BOOL p2)` | corroborated |
| `DELETE_VEHICLE` | `0x73B58F071DF56F62` | `void (Any p0)` | corroborated |

### Entity, Ped, Seating, Combat & Relationships
| Native | Hash | Exact `natives.h` Signature | Confidence |
| --- | --- | --- | --- |
| `PLAYER_PED_ID` | `0x6471F11FF69D8A77` | `Entity ()` | corroborated |
| `DOES_ENTITY_EXIST` | `0xD1F0E9882BD42914` | `BOOL (Entity p0)` | corroborated |
| `IS_ENTITY_DEAD` | `0x18AFB44582A4E077` | `BOOL (Entity p0)` | corroborated |
| `GET_ENTITY_COORDS` | `0x6C660BB25792A4F5` | `Vector3 (Entity p0, BOOL p1)` | corroborated |
| `SET_ENTITY_COORDS_NO_OFFSET` | (see `natives.h:1156`) | `void (Entity p0, Vector3 p1, BOOL p2, BOOL p3, BOOL p4, float p5)` | corroborated |
| `GET_ENTITY_HEADING` | `0x91D0AAF83DCF226A` | `float (Entity p0)` | corroborated |
| `SET_ENTITY_HEADING` | `0xBA3B9AE430D463F9` | `void (Entity p0, float p1)` | corroborated |
| `GET_ENTITY_SPEED` | `0x5ACC207E04945AEF` | `float (Entity p0)` | corroborated |
| `SET_ENTITY_VELOCITY` | `0x91692E90E3664484` | `void (Entity p0, Vector3 p1)` | corroborated |
| `GET_ENTITY_HEALTH` | `0x158C3F087DC97878` | `int (Entity p0)` | corroborated |
| `GET_ENTITY_MAX_HEALTH` | `0x92E8F3C3EA28A89F` | `int (Entity p0, BOOL p1)` | corroborated |
| `SET_ENTITY_HEALTH` | (see `natives.h:1164`) | `void (Entity p0, int p1, Entity p2, BOOL p3, BOOL p4)` | corroborated |
| `SET_ENTITY_INVINCIBLE` | `0x3BD903475A3C78C9` | `void (Entity p0, BOOL p1)` | corroborated |
| `SET_ENTITY_PROOFS` | `0x9076F4470511F663` | `void (Entity p0, int p1, BOOL p2)` | corroborated |
| `GET_ENTITY_MODEL` | `0x6DEF2C9A2589560C` | `Hash (Entity p0)` | corroborated |
| `DELETE_ENTITY` | `0x42E65B68B32C7387` | `void (Any p0)` | corroborated |
| `DELETE_PED` | `0x066C9A3A33F10EBF` | `void (Any p0)` | corroborated |
| `GET_VEHICLE_PED_IS_USING` | `0xE5D157829F6B52FE` | `Entity (Entity p0, BOOL p1)` | corroborated |
| `IS_PED_IN_ANY_VEHICLE` | (see `natives.h:3579`) | `BOOL (Entity p0, BOOL p1, BOOL p2, BOOL p3)` | corroborated |
| `TASK_ENTER_VEHICLE` | `0xB92F63573DF1AF55` | `void (Entity p0, Entity p1, int p2, int p3, float p4, int p5)` | corroborated |
| `TASK_LEAVE_VEHICLE` | `0x5B6F41FD2C24319E` | `void (Entity p0, Entity p1, int p2, Entity p3, Any p4, int p5)` | corroborated |
| `TASK_WARP_PED_INTO_VEHICLE` | `0xEE3A097B6582F6EB` | `void (Entity p0, Entity p1, int p2)` | corroborated |
| `TASK_FOLLOW_TO_OFFSET_OF_ENTITY` | `0xCA847381CFB51BD1` | `void (Entity p0, Entity p1, Vector3 p2, float p3, int p4, float p5, BOOL p6, BOOL p7, BOOL p8, BOOL p9, BOOL p10)` | corroborated |
| `TASK_COMBAT_PED` | `0xF8453B7B0E991B7B` | `void (Entity p0, Entity p1, Hash p2, int p3, int p4, int p5)` | corroborated |
| `TASK_DRIVE_BY` | `0xD88C5E8ED0750F17` | `void (Entity p0, Entity p1, Entity p2, Vector3 p3, float p4, int p5, BOOL p6, Hash p7)` | corroborated |
| `TASK_VEHICLE_AIM_AT_PED` | `0xD4F74F681BE77AA6` | `void (Entity p0, Entity p1)` | corroborated |
| `TASK_VEHICLE_SHOOT_AT_PED` | `0x778DEB27EF54EF84` | `void (Entity p0, Entity p1, float p2)` | corroborated |
| `SET_MOUNTED_WEAPON_TARGET` | `0xD392D44633276DE6` | `void (Entity p0, Entity p1, Entity p2, Vector3 p3)` | corroborated |
| `TASK_GUARD_CURRENT_POSITION` | `0x8D1C034BB5A75B85` | `void (Entity p0, float p1, float p2, BOOL p3)` | corroborated |
| `CLEAR_PED_TASKS` | `0xE9500D321E10C3ED` | `void (Entity p0, BOOL p1, BOOL p2)` | corroborated |
| `SET_PED_ACCURACY` | `0xE2B62149851047A3` | `void (Entity p0, int p1)` | corroborated |
| `SET_PED_COMBAT_ABILITY` | `0xC94D0257389DD3F2` | `void (Entity p0, int p1)` | corroborated |
| `SET_PED_COMBAT_ATTRIBUTES` | `0xF86A1FE660886B8C` | `void (Entity p0, int p1, BOOL p2)` | corroborated |
| `SET_PED_COMBAT_RANGE` | `0x4DC1B684C39F98B8` | `void (Entity p0, int p1)` | corroborated |
| `SET_PED_KEEP_TASK` | `0xF043FD1068E2C789` | `void (Entity p0, BOOL p1)` | corroborated |
| `SET_BLOCKING_OF_NON_TEMPORARY_EVENTS` | `0x9268240B607556B2` | `void (Entity p0, BOOL p1)` | corroborated |
| `SET_CURRENT_PED_WEAPON` | (see `natives.h:8065`) | `void (Entity p0, Hash p1, BOOL p2, int p3, BOOL p4, BOOL p5, int p6)` | corroborated |
| `ADD_RELATIONSHIP_GROUP` | `0xD6A6DBC9C781CF9A` | `BOOL (int p0, Any p1)` | corroborated |
| `SET_RELATIONSHIP_BETWEEN_GROUPS` | (see `natives.h:3847`) | `void (int p0, Hash p1, Hash p2)` | corroborated |
| `SET_PED_RELATIONSHIP_GROUP_HASH` | `0x7D62226D37F58B53` | `void (Entity p0, Hash p1)` | corroborated |
| `GET_ENTITY_PLAYER_IS_FREE_AIMING_AT` | `0xF47CF152597E83EE` | `BOOL (int p0, Any p1)` | corroborated |
| `GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD` | `0x9CE61954D5D63565` | `BOOL (Vector3 p0, Any p1, Any p2)` | corroborated |

---

## 2. Live Probe Results (`VODKA`, ViceHook `0x1b00`, GTA VI `1794606036`, `2026-12-21`)

- All 16/16 probed convoy natives returned `exists=1`: `TASK_VEHICLE_ESCORT`, `TASK_VEHICLE_FOLLOW`, `TASK_VEHICLE_DRIVE_TO_COORD`, `TASK_VEHICLE_DRIVE_WANDER`, `TASK_VEHICLE_CHASE`, `SET_VEHICLE_LIGHTS`, `SET_VEHICLE_SIREN`, `SET_VEHICLE_LIMIT_SPEED_WHEN_PLAYER_INACTIVE`, `TASK_ENTER_VEHICLE`, `TASK_WARP_PED_INTO_VEHICLE`, `GET_PED_IN_VEHICLE_SEAT`, `IS_VEHICLE_SEAT_FREE`, `IS_ENTITY_A_VEHICLE`, `GET_GAMEPLAY_CAM_COORD`, `GET_GAMEPLAY_CAM_ROT`, `SET_RELATIONSHIP_BETWEEN_GROUPS` (`0xC8A5C85240DA1476`).
- All 3/3 dynamic `game_fields` returned `status=1`:
  - `vehicle.top_speed_modifier`: float at `+0x460` of vehicle component.
  - `vehicle.siren.state`: byte at `+0x60` of vehicle component.
  - `ped.knock_off_vehicle`: bits at `+0xB08` of ped component.
- World pool counts observed: `vehicles=420`, `peds=324` (size `worldGetAll` buffers dynamically).
- **Seat indices verified:** `seat_-1` = driver (`free=0, occupied=1, is_player=1`); `seat_0..seat_4` = passenger seats (`free=1`).
- **`GET_GAMEPLAY_CAM_ROT(2)` verified in radians:** `(-0.360009, 1.64029e-08, -1.36659)`.
- **64-bit model key confirmed:** `get_entity_model64` returned full player key `0x6B13B6B43F959856` (re-run probe `2026-12-21`, `vehicles=458`, `peds=311`).
- **Bug fixed:** `ENTITY::GET_ENTITY_MODEL` in `natives.h` returns 32-bit `Hash`, truncating 64-bit model keys (player returned `0x000000003F959856`). Call `vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, ent)` directly.

---

## 3. [PENDING PHASE 1 LIVE TRACE] Items

Trace in-game under ViceHook `0.27.0+` / `0.28.1` on GTA VI `v1.0.2.1` and replace remaining placeholders in `src/native_adapter.cpp`:

1. **`TASK_VEHICLE_ESCORT` `p3` (escort mode enum ints)** — confirm left/right/behind/ahead integers.
2. **`TASK_VEHICLE_FOLLOW` `p6` (`BOOL`)** — confirm semantics of the 7th parameter (GTA V had 6 params).
3. **`SET_VEHICLE_LIGHTS` `p1` (light mode ints)** — confirm Auto / Off / On / HighBeam values.
4. **`drivingStyle` bitmask (`Hash`)** — GTA V flags (`786603`, `786468`, `1074528293`, etc.) are unverified on GTA VI except `0x4000000` (GPS route follow on `TASK_VEHICLE_DRIVE_WANDER`). Use **Advanced / Debug > Raw Driving Style Int** for live A/B testing.
5. **`SET_RELATIONSHIP_BETWEEN_GROUPS` relationship ints** — confirm Companion / Respect / Hate integer constants.
6. **Rubber / Non-lethal ammo support on NPCs** — verify whether ViceHook/native ammo overrides apply to AI squad members.
7. **Jason & Lucia 64-bit model keys** — re-read with 64-bit `get_entity_model64` (lower 32 bits of player key confirmed `0x3F959856`).

---

## 4. P0 Extended Native Audit (`natives.h` + Kerosene MIT, `2026-12-21`)

| Native | Hash | Exact `natives.h` Signature | Key Finding |
| --- | --- | --- | --- |
| `AUDIO::SET_SIREN_WITH_NO_DRIVER` | `0x4691430DE010F97C` | `void (Entity p0, BOOL p1)` | Confirmed in local `natives.h:145`. |
| `VEHICLE::SET_VEHICLE_ENGINE_ON` | `0x3465D18749B305EB` | `void (Entity p0, BOOL p1, BOOL p2, BOOL p3)` | 4 params (`natives.h:7306`). |
| `VEHICLE::SET_VEHICLE_DOORS_LOCKED` | `0xF8A2AA2669087595` | `void (Entity p0, int p1)` | State `1` = unlocked (`Kerosene/src/nokey.cpp:9,26`). |
| `VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS` | `0xB0DB962C379802EB` | `int (Entity p0)` | `0`/`1` = unlocked, `>= 2` = locked (`natives.h:7070`). |
| `VEHICLE::GET_VEHICLE_DOORS_LOCKED_FOR_PLAYER` | `0xBE533EC3A71E2B6E` | `BOOL (Entity p0, Entity p1)` | Confirmed (`natives.h:7068`). |
| `VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS` | `0xEA19D1F9563AA0E3` | `int (Entity p0)` | 1 param (`natives.h:7084`). |
| `PED::SET_PED_INTO_VEHICLE` | `0x61E3F9C208A4F29D` | `void (Entity p0, Entity p1, int p2)` | Wait ~1.5 s after fresh spawn (probe P2). |
| `PED::SET_PED_CONFIG_FLAG` | `0x40BE3B9CE6EC01B3` | `void (Entity p0, int p1, BOOL p2)` | Flag IDs mostly unmapped. |
| `ENTITY::SET_ENTITY_VISIBLE` | `0x37B27ED0E86B4B03` | `void (Entity p0, BOOL p1)` | 2 params (no GTA V 3rd bool). |
| `ENTITY::IS_ENTITY_VISIBLE` | `0x805BFB3500369134` | `BOOL (Entity p0)` | Confirmed (`natives.h:1106`). |
| `ENTITY::SET_ENTITY_ALPHA` | `0xE2618458F20896D4` | `void (Entity p0, int p1, BOOL p2)` | Ghost-driver option (probe P4). |
| `ENTITY::RESET_ENTITY_ALPHA` | `0xB88626548BB4610B` | `void (Entity p0)` | Cleanup after `SET_ENTITY_ALPHA`. |
| `ENTITY::SET_ENTITY_COMPLETELY_DISABLE_COLLISION` | `0xB7EC78A51FA7F137` | `void (Entity p0, BOOL p1, BOOL p2)` | Test `keepPhysics` in P4. |
| `ENTITY::SET_ENTITY_AS_MISSION_ENTITY` | `0xF7D1A79123E63D77` | `void (Entity p0, BOOL p1, BOOL p2)` | Check `IS_ENTITY_A_MISSION_ENTITY` first. |
| `ENTITY::IS_ENTITY_A_MISSION_ENTITY` | `0xB24B442EEC7E6F09` | `BOOL (Entity p0)` | Confirmed (`natives.h:1076`). |
| `ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED` | `0xE9D4698BB68E2D07` | `void (Any p0)` | **Pointer `&ref` confirmed** (`Kerosene/src/game.cpp:379`). |
| `VEHICLE::SET_VEHICLE_AS_NO_LONGER_NEEDED` | `0xBE729DC69D64058B` | `void (Any p0)` | Pass pointer `&ref` like `SET_ENTITY_AS_NO_LONGER_NEEDED`. |
| `TASK::GET_SCRIPT_TASK_STATUS` | `0x79CD772A880E4147` | `int (Entity p0, Hash p1, BOOL p2)` | **3 params** (`natives.h:6210`). |
| `TASK::CLEAR_PED_TASKS` | `0xE9500D321E10C3ED` | `void (Entity p0, BOOL p1, BOOL p2)` | **3 params** (`natives.h:6166`). |

- **Heading-unit note:** Live VODKA probes recorded `heading_rad=1.49471` and `0.984841` (radians). `scripts\probe_matrix.bat -Probe P0` confirms a 90° turn live (`~1.57 rad` vs `~90 deg`).
