# Project Brief (v0.0.1)

## Purpose
Convoy & Escort (`io.github.distrlct1.convoy-escort`) is a native C++17 Kerosene Addon API 1.3 plugin (`.asi`).
It provides configurable vehicle convoys, armed escorts, chauffeurs, and bodyguards for GTA VI `v1.0.2.1` offline story mode.

## v0.0.1 Scope
- Initialize Git repository with MIT license and SDK fetch script (`scripts/fetch_sdks.ps1`).
- Complete Phase 0 audit of MIT-licensed `ACDevkit/Kerosene` and `0x000NULL/vicehook`.
- Implement decoupled C++17 addon modules with `INativeAdapter` isolation.
- Provide offline `selftest.exe` and compile `ConvoyEscort.asi` with 4 required exports.

## Non-Goals
- Do not replace Kerosene with ViceMenu or MangoMenu.
- Do not write Lua scripts under `ViceLua.asi`.
- Do not copy code from GPL-3.0 `persistent-bodyguard` or `MangoMenu`.
- Do not support online or multiplayer modes.

## Definition of Done (v0.0.1)
`build.bat` compiles with zero errors, `selftest.exe` passes, `ConvoyEscort.asi` exports 4 Kerosene symbols, and `/docs/` matches code.
