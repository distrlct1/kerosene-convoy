# Phase 0 — SDK, Header, and License Audit

Audit completed against MIT-licensed upstream repositories fetched via `scripts/fetch_sdks.ps1` (excluded from Git via `.gitignore`):

| Repository | License | Bundled ViceHook Version | Key Files Audited |
| --- | --- | --- | --- |
| `ACDevkit/Kerosene` | **MIT** | `0.28.1` (`sdk/vicehook/VERSION`) | `include/kerosene_addon.h`, `build.bat`, `examples/example-addon/example_addon.cpp`, `src/autodrive.cpp`, `src/engine_vicehook.cpp`, `sdk/vicehook/ViceHook.def` |
| `0x000NULL/vicehook` | **MIT** (NativeDB names CC BY 4.0) | Latest HEAD | `sdk/inc/main.h`, `sdk/inc/types.h`, `sdk/inc/natives.h`, `sdk/inc/nativecaller.h` |

> **License Compliance (Clean-Room):** Only `ACDevkit/Kerosene` (MIT) and `0x000NULL/vicehook` (MIT) were cloned and audited. No code was cloned, inspected, or copied from `affifuddin-hazam/persistent-bodyguard` (GPL-3.0) or `Lorkydey/MangoMenu`. This addon is licensed under **MIT**.

---

## 1. Verified Kerosene Addon API 1.3 Contract

Header: `third_party/Kerosene/include/kerosene_addon.h` (`KEROSENE_ADDON_ABI_MAJOR = 1u`, `KEROSENE_ADDON_ABI_MINOR = 3u`).

### Exact Export Signatures
```cpp
KEROSENE_ADDON_MANIFEST("io.github.distrlct1.convoy-escort", "Convoy & Escort", "0.1.0", 3);

extern "C" {
    KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out);
    KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api);
    KEROSENE_EXPORT void    KEROSENE_CALL kerosene_addon_shutdown(void);
}
```

### Notable Differences from `spec.md` Conceptual Sketch
- `kerosene_addon_info` returns `int32_t` (`KEROSENE_OK`), **not** `void`.
- `KeroseneAddonInfoV1` uses fixed `char[]` arrays (`id[65]`, `name[97]`, `version[33]`) plus `size`, `abi_major`, `abi_minor`, `flags` — **not** `const char*` pointers.
- `kerosene_addon_shutdown` takes `(void)`.
- `KEROSENE_ADDON_MANIFEST` exports a static `KeroseneAddonManifestV1` (`magic = 0x314D414B`, `"KAM1"`) checked by Kerosene and `kws inspect`.
- `api->spawn_vehicle`, `api->spawn_ped`, and `api->spawn_object` **must** run inside a `post_job` worker fiber (otherwise they return `KEROSENE_NOT_IN_JOB`). `api->delete_spawned` may be called from anywhere.
- Always guard optional/newer fields with `KEROSENE_API_HAS(api, field)`.

### Verified API 1.3 Constants & Limits
| Constant | Value |
| --- | --- |
| `KEROSENE_MAX_ID` | `64` |
| `KEROSENE_MAX_LABEL` | `96` |
| `KEROSENE_MAX_DESCRIPTION` | `512` |
| `KEROSENE_MAX_OPTION` | `96` |
| `KEROSENE_MAX_OPTIONS` | `128` |
| `KEROSENE_MAX_MENUS` | `32` (default; user-configurable) |
| `KEROSENE_MAX_ITEMS_PER_MENU` | `128` (default; user-configurable) |
| `KEROSENE_MAX_TEXT` | `128` |
| `KEROSENE_MAX_SUBSCRIPTIONS` | `32` |
| `KEROSENE_MAX_REQUIRE` / `KEROSENE_MAX_REQUIRES` | `128` / `32` |
| Colors | `0xRRGGBBAA` (alpha `0xFF` opaque) |
| HUD Coordinates | Units = pixels of a 1080p window at 100% scale |

---

## 2. Verified ViceHook SDK & Linking Mechanism

- **Import Library Generation (no prebuilt `.lib` needed):**
  `third_party/Kerosene/sdk/vicehook/ViceHook.def` exports all required functions including `nativeInit`, `nativePush64`, `nativeCall`, `nativeExists`, `spawnVehicle`, `spawnPed`, `spawnObject`, `giveWeapon`, `worldGetAll`, `gameFieldGet`, `gameFieldSet`, `vehicleHandlingSet`/`Get`/`Reset`, `mapMarkerAdd`/`AddForEntity`/`Remove`, `audioPlay`/`audioPlayAt`/`audioStop`, `getGameVersion`, and `logLine`.
  `build.bat` generates `build\ViceHook.lib` via:
  ```bat
  lib /nologo /machine:x64 /def:"third_party\Kerosene\sdk\vicehook\ViceHook.def" /out:build\ViceHook.lib
  ```
- **VM Type Sizes (`sdk/inc/types.h`):**
  - `sizeof(Entity) == 16` (`uint64_t a, b`)
  - `sizeof(Vector3) == 16` (`float x, y, z, _w`)
  - Headings in **radians** (facing heading `h`: ahead is `(-sin(h), cos(h))`, right is `(cos(h), sin(h))`).
- **Spawn Pool Insight (`sdk/inc/main.h`):**
  On `1.0.2.1`, a script's mission-entity ownership caps `spawnVehicle` at ~98 and `spawnPed` at ~120 unless entities are deleted or released with `SET_*_AS_NO_LONGER_NEEDED`.
- **Auto-Drive Insight (`Kerosene/src/autodrive.cpp`):**
  `TASK_VEHICLE_DRIVE_WANDER` (`0x62CC82FFB7FEBD6A`) with driving flag `0x4000000` follows the player's GPS route on `1.0.2.1` (verified in Kerosene `0.14.0+`, credited to D-E-N-U `#229`).
- **Note on Linking Style:**
  `ConvoyEscort.asi` links `ViceHook.lib user32.lib gdi32.lib` and uses `third_party/Kerosene/include/kerosene_addon.h` + `third_party/Kerosene/sdk/vicehook/inc/{main,types,nativecaller,natives}.h`.
