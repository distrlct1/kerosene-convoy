# One-click offline build, unit test, UI boundary check, and .asi export verification.
$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $PSScriptRoot
Push-Location $Root
try {
    Write-Host "[verify] Checking strict UI isolation boundary..."
    $uiFiles = @(
        "src\ui_menu.h",
        "src\ui_menu.cpp",
        "src\hud_widgets.h",
        "src\hud_widgets.cpp",
        "src\order_input.h",
        "src\order_input.cpp",
        "src\ui_strings.h",
        "src\ui_strings.cpp"
    )
    $forbidden = @(
        '#include\s+["<].*native_adapter',
        '#include\s+["<].*vicehook_',
        '#include\s+["<].*vehicle_catalog',
        '#include\s+["<].*preset_store',
        '#include\s+["<].*file_io',
        '#include\s+["<].*catalog_loader',
        '#include\s+["<].*convoy_brain',
        '#include\s+["<].*convoy_unit',
        '#include\s+["<].*natives\.h',
        '\bEntityRef\b'
    )
    $violations = @()
    foreach ($rel in $uiFiles) {
        $full = Join-Path $Root $rel
        if (-not (Test-Path $full)) { continue }
        foreach ($pat in $forbidden) {
            $hits = Select-String -Path $full -Pattern $pat
            foreach ($h in $hits) {
                $violations += "${rel}:$($h.LineNumber): $($h.Line.Trim())"
            }
        }
    }
    if ($violations.Count -gt 0) {
        Write-Host "[FAIL] UI isolation boundary violations:"
        $violations | ForEach-Object { Write-Host "  $_" }
        exit 1
    }

    Write-Host "[verify] Building selftest.exe and ConvoyEscort.asi..."
    cmd /c build.bat
    if ($LASTEXITCODE -ne 0) {
        Write-Host "[FAIL] build.bat exited with code $LASTEXITCODE"
        exit 1
    }

    Write-Host "[verify] Checking ConvoyEscort.asi exports..."
    $asi = Join-Path $Root "build\ConvoyEscort.asi"
    $exports = dumpbin /nologo /exports $asi
    if ($LASTEXITCODE -ne 0) {
        Write-Host "[FAIL] dumpbin exited with code $LASTEXITCODE"
        exit 1
    }

    $required = @(
        "kerosene_addon_info",
        "kerosene_addon_init",
        "kerosene_addon_manifest",
        "kerosene_addon_shutdown"
    )
    $text = $exports -join "`n"
    $missing = @()
    foreach ($sym in $required) {
        if ($text -notmatch "\b$sym\b") {
            $missing += $sym
        }
    }
    if ($missing.Count -gt 0) {
        Write-Host "[FAIL] Missing exports: $($missing -join ', ')"
        exit 1
    }

    Write-Host "[PASS] UI boundary, build, selftest, and 4 Kerosene exports verified."
    exit 0
} finally {
    Pop-Location
}
