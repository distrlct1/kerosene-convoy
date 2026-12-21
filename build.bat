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

echo [1/3] Generating build\ViceHook.lib from ViceHook.def...
lib /nologo /machine:x64 /def:"%VICEHOOK_SDK%\ViceHook.def" /out:build\ViceHook.lib
if errorlevel 1 exit /b 1

echo [2/3] Building build\selftest.exe...
cl /nologo /std:c++17 /O2 /EHsc /MT /utf-8 /W3 /Brepro /D_CRT_SECURE_NO_WARNINGS ^
    /Isrc /Fobuild\ ^
    tests\selftest.cpp ^
    src\convoy_math.cpp ^
    src\config_store.cpp ^
    src\diagnostics.cpp ^
    src\spawn_manager.cpp ^
    src\convoy_brain.cpp ^
    /Fe:build\selftest.exe
if errorlevel 1 exit /b 1

echo [3/3] Building build\ConvoyEscort.asi...
cl /nologo /std:c++17 /O2 /EHsc /MT /LD /utf-8 /W3 /Brepro /D_CRT_SECURE_NO_WARNINGS /DCONVOY_WITH_VICEHOOK ^
    /Isrc /I"%KEROSENE_SDK%\include" /I"%VICEHOOK_SDK%\inc" /Fobuild\ ^
    src\addon_entry.cpp ^
    src\convoy_math.cpp ^
    src\config_store.cpp ^
    src\diagnostics.cpp ^
    src\spawn_manager.cpp ^
    src\convoy_brain.cpp ^
    src\native_adapter.cpp ^
    src\order_input.cpp ^
    src\hud_widgets.cpp ^
    src\ui_menu.cpp ^
    /link /Brepro /IMPLIB:build\ConvoyEscort.lib /LIBPATH:"%~dp0build" ViceHook.lib user32.lib gdi32.lib /OUT:build\ConvoyEscort.asi
if errorlevel 1 exit /b 1

echo [OK] Built build\selftest.exe and build\ConvoyEscort.asi
exit /b 0
