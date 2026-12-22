# Runs two separate targeted ViceHook `trace` captures via ViceConsole.run and splits each clip
# into its own log file (`trace_args_follow.log` and `trace_args_rydeme.log`).
# Checks ViceConsole.log after arming to report any unmatched or skipped natives.
param(
    [string]$ViceHookDir = ""
)
$ErrorActionPreference = "Stop"

if (-not $ViceHookDir) {
    $candidates = @(
        (Join-Path $env:LOCALAPPDATA "VODKA\mods"),
        (Join-Path $env:LOCALAPPDATA "VODKA")
    )
    foreach ($c in $candidates) {
        if (Test-Path (Join-Path $c "ViceHook.dll")) {
            $ViceHookDir = $c
            break
        }
    }
}

if (-not $ViceHookDir -or -not (Test-Path $ViceHookDir)) {
    Write-Host "[ERROR] Could not find folder containing ViceHook.dll."
    Write-Host "Pass it explicitly: scripts\capture_game_driving_ai.bat -ViceHookDir ""C:\path\to\ViceHook\folder"""
    exit 1
}

$RunFile    = Join-Path $ViceHookDir "ViceConsole.run"
$TraceLog   = Join-Path $ViceHookDir "ViceTrace.log"
$ConsoleLog = Join-Path $ViceHookDir "ViceConsole.log"
$OutFollow  = Join-Path $ViceHookDir "trace_args_follow.log"
$OutRydeme  = Join-Path $ViceHookDir "trace_args_rydeme.log"

# 20 targeted natives from Clip A/B trace count diff (named + 0x... hex without leading '_').
$TraceCmd = "trace CREATE_GROUP SET_PED_AS_GROUP_LEADER SET_PED_AS_GROUP_MEMBER SET_GROUP_FORMATION SET_PED_KEEP_TASK SET_DRIVE_TASK_DRIVING_STYLE SET_VEHICLE_IS_RACING TASK_VEHICLE_CHASE SET_TRANSPORT_CONFIG_FLAG _CLEAR_VEHICLE_TASKS STOP_BRINGING_VEHICLE_TO_HALT TASK_PERSISTENT_CHARACTER _RETASK_PERSISTENT_CHARACTER 0xB79C24D385DE0363 0x71D00491649F6893 0x7BB997E1B75ED3F8 0xA012FE5FF833DC7F 0xA270090D76B26A72 0x8604DA1A956F997C 0x92D2F165D48A28BA"

function Get-LineCount {
    param([string]$Path)
    if (-not (Test-Path $Path)) { return 0 }
    return (Get-Content -Path $Path -ErrorAction SilentlyContinue).Count
}

function Invoke-ArgsClip {
    param(
        [string]$ClipName,
        [string]$OutPath,
        [string]$Instruction
    )

    Write-Host ""
    Write-Host "=== $ClipName ==="
    Write-Host $Instruction
    [void](Read-Host "Press ENTER to arm the 20-native trace for this clip")

    $startTraceLine   = Get-LineCount -Path $TraceLog
    $startConsoleLine = Get-LineCount -Path $ConsoleLog

    Set-Content -Path $RunFile -Value @(
        "# $ClipName",
        "untrace",
        "wait 500",
        $TraceCmd
    ) -Encoding ASCII

    Start-Sleep -Milliseconds 1200

    if (Test-Path $ConsoleLog) {
        $consoleLines = @(Get-Content -Path $ConsoleLog -ErrorAction SilentlyContinue)
        if ($consoleLines.Count -gt $startConsoleLine) {
            $newConsole = $consoleLines[$startConsoleLine..($consoleLines.Count - 1)]
            $issues = @($newConsole | Where-Object { $_ -match 'no native matches|skipped|failed|error' })
            $lastTrace = $newConsole | Where-Object { $_ -match 'tracing \d+ natives' } | Select-Object -Last 1
            if ($lastTrace) { Write-Host "[OK] $lastTrace" }
            foreach ($iss in $issues) { Write-Host "[WARN] $iss" }
        }
    }

    Write-Host "[ARMED] Perform the action now (~20 s)."
    [void](Read-Host "Press ENTER when finished to STOP tracing and save $OutPath")

    Set-Content -Path $RunFile -Value @("untrace") -Encoding ASCII
    Start-Sleep -Milliseconds 1000

    if (Test-Path $TraceLog) {
        $finalLines = @(Get-Content -Path $TraceLog -ErrorAction SilentlyContinue)
        if ($finalLines.Count -gt $startTraceLine) {
            $clipLines = $finalLines[$startTraceLine..($finalLines.Count - 1)]
            Set-Content -Path $OutPath -Value $clipLines -Encoding UTF8
            Write-Host "[OK] Saved $($clipLines.Count) lines to: $OutPath"
            return
        }
    }
    Write-Host "[WARN] No new lines found in ViceTrace.log for $ClipName."
}

Invoke-ArgsClip `
    -ClipName "Clip A: Jason/Lucia Follow (args)" `
    -OutPath $OutFollow `
    -Instruction "Get in your car with Jason/Lucia ready in a second vehicle. Arm trace, command them to follow, and drive through traffic for ~20 s."

Invoke-ArgsClip `
    -ClipName "Clip B: RydeMe/Taxi Hurry (args)" `
    -OutPath $OutRydeme `
    -Instruction "Get inside a moving RydeMe/Taxi. Arm trace, trigger 'hurry / drive faster', and ride through traffic for ~20 s."

Write-Host ""
Write-Host "[DONE] Separate argument traces saved:"
Write-Host "  Clip A: $OutFollow"
Write-Host "  Clip B: $OutRydeme"
Write-Host "Reply 'Done' so the assistant can decode both files."
