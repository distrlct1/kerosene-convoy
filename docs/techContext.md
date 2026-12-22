# Tech Context (v0.0.1)

## Stack and Versions
- Language: C++17 (`/std:c++17 /O2 /EHsc /MT /utf-8 /W3 /Brepro`)
- Compiler: MSVC x64 `cl.exe` `14.44.35207`
- Build Tools: CMake `3.31.6`, Windows 10 SDK `10.0.26100.0`, PowerShell `5.1`, Git `2.50.1`
- Host API: Kerosene Addon API `1.3` (`0.13.5+`, `0.14.1-alpha`, `0.14.2-alpha`)
- Script Hook SDK: ViceHook `0.28.1` bundled in Kerosene (`0.27.0+` required)
- Target Build: GTA VI `v1.0.2.1` (`1794606036`)
- System Libraries: `ViceHook.lib` (generated from `ViceHook.def`), `user32.lib`, `gdi32.lib`

## Exact Commands
- Fetch SDKs: `powershell -ExecutionPolicy Bypass -File scripts\fetch_sdks.ps1`
- One-Click Verify: `powershell -ExecutionPolicy Bypass -File scripts\verify.ps1`
- Live Trace Collector: `scripts\collect_trace.bat` (requires `[pipe] on = 1` in `ViceHook.ini`)
- Live Probe Matrix (P0-P8): `scripts\probe_matrix.bat` (writes `convoy_probe_results.txt`)
- Build: `cmd /c build.bat`
- Offline Test: `build\selftest.exe`
- Verify Exports: `dumpbin /nologo /exports build\ConvoyEscort.asi`

## Environment Variable Names
- `INCLUDE`
- `LIB`
- `LOCALAPPDATA`
- `TEMP`
- `VICEHOOK_SDK`

## External Limits
- Kerosene callback warning threshold: 5 ms on UI fiber.
- Kerosene fault limit: 3 crashes within 30 seconds.
- Kerosene menu limits: 4,096 rows per `menu_clear`, 128 options per dropdown, 32 menus (default).
- Kerosene HUD limits: 16 widgets, 256 textures, 8,192 draw elements per widget.
- Kerosene custom catalog limit: 2,000 entries per category (`vehicles.txt`, `peds.txt`).
- ViceHook / game hang watchdog: 2 s / 15 s warnings, 30 s process kill.
- GTA VI `v1.0.2.1` script spawn cap: approximately 98 mission vehicles and 120 mission peds.
