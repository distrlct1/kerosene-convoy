@echo off
setlocal EnableExtensions
cd /d "%~dp0"

set "KEROSENE_SDK=%~dp0third_party\Kerosene"
set "VICEHOOK_SDK=%KEROSENE_SDK%\sdk\vicehook"

where cl >nul 2>&1
if errorlevel 1 (
    echo [ERROR] MSVC cl.exe not found on PATH. Open an x64 Native Tools Command Prompt.
    exit /b 1
)

if not exist "%KEROSENE_SDK%\include\kerosene_addon.h" (
    echo [ERROR] Kerosene SDK not found. Run: powershell -File scripts\fetch_sdks.ps1
    exit /b 1
)

if not exist build mkdir build

echo [1/4] Generating build\ViceHook.lib from ViceHook.def...
lib /nologo /machine:x64 /def:"%VICEHOOK_SDK%\ViceHook.def" /out:build\ViceHook.lib
if errorlevel 1 exit /b 1

echo [2/4] Building build\selftest.exe...
cl /nologo /std:c++17 /O2 /EHsc /MT /utf-8 /W3 /Brepro /D_CRT_SECURE_NO_WARNINGS ^
    /Isrc /Fobuild\ ^
    tests\selftest.cpp ^
    src\convoy_types.cpp ^
    src\convoy_math.cpp ^
    src\diagnostics.cpp ^
    src\driving_trace.cpp ^
    src\file_io.cpp ^
    src\preset_store.cpp ^
    src\saved_fleet_store.cpp ^
    src\catalog_loader.cpp ^
    src\spawn_manager.cpp ^
    src\driving_controller.cpp ^
    src\combat_controller.cpp ^
    src\fleet_regroup.cpp ^
    src\saved_fleet_spawner.cpp ^
    src\fleet_manager.cpp ^
    src\convoy_brain.cpp ^
    src\ui_strings.cpp ^
    src\convoy_controller.cpp ^
    src\vehicle_catalog.cpp ^
    /Fe:build\selftest.exe
if errorlevel 1 exit /b 1

echo [3/4] Building build\ConvoyEscort.asi...
cl /nologo /std:c++17 /O2 /EHsc /MT /LD /utf-8 /W3 /Brepro /D_CRT_SECURE_NO_WARNINGS /DCONVOY_WITH_VICEHOOK ^
    /Isrc /I"%KEROSENE_SDK%\include" /I"%VICEHOOK_SDK%\inc" /Fobuild\ ^
    src\addon_entry.cpp ^
    src\convoy_types.cpp ^
    src\convoy_math.cpp ^
    src\diagnostics.cpp ^
    src\driving_trace.cpp ^
    src\file_io.cpp ^
    src\preset_store.cpp ^
    src\saved_fleet_store.cpp ^
    src\catalog_loader.cpp ^
    src\spawn_manager.cpp ^
    src\driving_controller.cpp ^
    src\combat_controller.cpp ^
    src\fleet_regroup.cpp ^
    src\saved_fleet_spawner.cpp ^
    src\fleet_manager.cpp ^
    src\convoy_brain.cpp ^
    src\ui_strings.cpp ^
    src\convoy_controller.cpp ^
    src\vehicle_catalog.cpp ^
    src\vicehook_spawner.cpp ^
    src\vicehook_hygiene.cpp ^
    src\vicehook_world.cpp ^
    src\vicehook_adapter.cpp ^
    src\order_input.cpp ^
    src\hud_widgets.cpp ^
    src\ui_menu.cpp ^
    /link /Brepro /IMPLIB:build\ConvoyEscort.lib /LIBPATH:"%~dp0build" ViceHook.lib user32.lib gdi32.lib /OUT:build\ConvoyEscort.asi
if errorlevel 1 exit /b 1

echo [4/4] Running post-build tests (build\selftest.exe)...
build\selftest.exe
if errorlevel 1 exit /b 1

echo [OK] Built build\selftest.exe and build\ConvoyEscort.asi; post-build tests passed.
exit /b 0
