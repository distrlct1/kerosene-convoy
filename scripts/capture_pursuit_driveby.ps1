# Manual ViceHook trace capture, stop helper, and parser for GTA VI pursuit, combat, and drive-by calls.
# Uses ViceConsole.run (does not require ViceHook.ini or \\.\pipe\ViceHook).
# Never calls or traces GET_CURRENT_TARGET_FOR_PED (known fault source).
param(
    [ValidateSet("Manual", "Parse", "Stop")]
    [string]$Mode = "Manual",
    [string]$TracePath = "",
    [string]$ViceHookDir = ""
)
$ErrorActionPreference = "Stop"

# Auto-detect ViceHook folder using the same convention as capture_game_driving_ai.ps1.
if (-not $ViceHookDir -and -not ($Mode -eq "Parse" -and $TracePath)) {
    $candidates = @(
        (Join-Path $env:LOCALAPPDATA "VODKA\mods"),
        (Join-Path $env:LOCALAPPDATA "VODKA")
    )
    foreach ($c in $candidates) {
        if (Test-Path (Join-Path $c "ViceHook.dll") -ErrorAction SilentlyContinue) {
            $ViceHookDir = $c
            break
        }
    }
}

$RunFile    = if ($ViceHookDir) { Join-Path $ViceHookDir "ViceConsole.run" } else { "" }
$TraceLog   = if ($ViceHookDir) { Join-Path $ViceHookDir "ViceTrace.log" } else { "" }
$ConsoleLog = if ($ViceHookDir) { Join-Path $ViceHookDir "ViceConsole.log" } else { "" }
$HookLog    = if ($ViceHookDir) { Join-Path $ViceHookDir "ViceHook.log" } else { "" }
$OutSlice   = if ($ViceHookDir) { Join-Path $ViceHookDir "trace_pursuit_driveby.log" } else { "" }

# 19 filter tokens covering 39 natives in natives.h (well under ViceHook's 1,000-native cap).
# Uses exact SET_TASK_VEHICLE_CHASE_BEHAVIOR_FLAG instead of SET_TASK_VEHICLE_CHASE_* because
# SET_TASK_VEHICLE_CHASE_IDEAL_PURSUIT_DISTANCE is unbound in ViceHook 0.27.0 and triggers a skip warning.
# Omits TASK_CAR* because in natives.h it only matches TASK_CARRIABLE.
# Excludes high-frequency pollers IS_LAW_INCIDENT_ACTIVE and IS_INCIDENT_VALID.
# Never includes GET_CURRENT_TARGET_FOR_PED (known fault source).
$FilterTokens = @(
    "TASK_COMBAT*",
    "TASK_SHOOT*",
    "TASK_DRIVE_BY",
    "TASK_VEHICLE_*",
    "SET_TASK_VEHICLE_CHASE_BEHAVIOR_FLAG",
    "SET_RELATIONSHIP_BETWEEN_GROUPS",
    "ADD_RELATIONSHIP_GROUP",
    "GET_RELATIONSHIP_BETWEEN_PEDS",
    "SET_PED_RELATIONSHIP_GROUP*",
    "SET_RELATIONSHIP_GROUP_AFFECTS_WANTED_LEVEL",
    "SET_VEHICLE_INFLUENCES_WANTED_LEVEL",
    "REGISTER_TARGET",
    "_CREATE_LAW_DISPATCH_RESPONSE_FOR_COORDS",
    "_ENABLE_DISPATCH_LAW_2",
    "_FORCE_LAW_ON_LOCAL_PLAYER_IMMEDIATELY",
    "_GET_CRIME_DISPATCH_TYPE_FOR_PLAYER",
    "_HAS_PLAYER_BEEN_FOUND_BY_LAW_ACTIVE_SEARCH",
    "_SET_CUSTOM_LAW_DISPATCH_RESPONSE",
    "_SET_PED_LAW_BEHAVIOUR"
)
$TraceCmd = "trace " + ($FilterTokens -join " ")

function Get-LineCount {
    param([string]$Path)
    if (-not $Path -or -not (Test-Path $Path)) { return 0 }
    return @(Get-Content -Path $Path -ErrorAction SilentlyContinue).Count
}

function Normalize-Args {
    param([string]$ArgText)
    if ([string]::IsNullOrWhiteSpace($ArgText)) { return "" }
    return ($ArgText -replace 'entity\s+[0-9a-fA-F]+:[0-9a-fA-F]+', '<entity>')
}

function Split-CallArgs {
    param([string]$ArgText)
    if ([string]::IsNullOrWhiteSpace($ArgText)) { return @() }
    return @($ArgText -split '\s*,\s*')
}

function Invoke-ParseTrace {
    param([string]$Path)

    if (-not $Path -or -not (Test-Path $Path)) {
        Write-Host "[ERROR] Trace file not found: $Path"
        exit 1
    }

    $lines = @(Get-Content -Path $Path -ErrorAction SilentlyContinue)
    $callRegex = '^\[[^\]]+\]\s+thread\s+(\d+)\s+([A-Za-z0-9_]+)\(([^)]*)\)(?:\s*->\s*(.*))?$'
    $countRegex = '^\[\d{2}:\d{2}:\d{2}\.\d+\]\s+(\d+)\s+[\d\.]+/s\s+([A-Za-z0-9_]+)\s*$'

    $byThreadNative = @{}
    $byNativePatterns = @{}
    $byNativeSamples = @{}
    $byNativeCount = @{}
    $countHits = New-Object System.Collections.Generic.List[string]
    $totalCalls = 0

    $highlights = @{
        "TASK_DRIVE_BY" = New-Object System.Collections.Generic.List[string]
        "TASK_VEHICLE_CHASE" = New-Object System.Collections.Generic.List[string]
        "SET_TASK_VEHICLE_CHASE_BEHAVIOR_FLAG" = New-Object System.Collections.Generic.List[string]
        "TASK_COMBAT_SHOOT" = New-Object System.Collections.Generic.List[string]
        "RELATIONSHIP" = New-Object System.Collections.Generic.List[string]
    }

    $targetCountPattern = '^(TASK_DRIVE_BY|TASK_COMBAT|TASK_SHOOT|TASK_VEHICLE_|SET_TASK_VEHICLE_CHASE_|.*RELATIONSHIP.*|REGISTER_TARGET|.*LAW_DISPATCH.*|.*_LAW_.*)$'

    foreach ($line in $lines) {
        if ($line -match $callRegex) {
            $totalCalls++
            $threadId = $Matches[1]
            $nativeName = $Matches[2]
            $rawArgs = $Matches[3]
            $normArgs = Normalize-Args -ArgText $rawArgs

            $tnKey = "thread $threadId :: $nativeName"
            if (-not $byThreadNative.ContainsKey($tnKey)) { $byThreadNative[$tnKey] = 0 }
            $byThreadNative[$tnKey]++

            if (-not $byNativeCount.ContainsKey($nativeName)) { $byNativeCount[$nativeName] = 0 }
            $byNativeCount[$nativeName]++

            if (-not $byNativePatterns.ContainsKey($nativeName)) { $byNativePatterns[$nativeName] = @{} }
            if (-not $byNativePatterns[$nativeName].ContainsKey($normArgs)) { $byNativePatterns[$nativeName][$normArgs] = 0 }
            $byNativePatterns[$nativeName][$normArgs]++

            if (-not $byNativeSamples.ContainsKey($nativeName)) {
                $byNativeSamples[$nativeName] = New-Object System.Collections.Generic.List[string]
            }
            if ($byNativeSamples[$nativeName].Count -lt 5) {
                $byNativeSamples[$nativeName].Add($line)
            }

            $parts = Split-CallArgs -ArgText $rawArgs
            if ($nativeName -eq "TASK_DRIVE_BY") {
                $highlights["TASK_DRIVE_BY"].Add("thread $threadId ($rawArgs)")
            } elseif ($nativeName -eq "TASK_VEHICLE_CHASE") {
                $p2 = if ($parts.Count -ge 3) { $parts[2] } else { "<missing>" }
                $highlights["TASK_VEHICLE_CHASE"].Add("thread $threadId p2=$p2 | ($rawArgs)")
            } elseif ($nativeName -eq "SET_TASK_VEHICLE_CHASE_BEHAVIOR_FLAG") {
                $flag = if ($parts.Count -ge 2) { $parts[1] } else { "<missing>" }
                $val  = if ($parts.Count -ge 3) { $parts[2] } else { "<missing>" }
                $highlights["SET_TASK_VEHICLE_CHASE_BEHAVIOR_FLAG"].Add("thread $threadId flag=$flag val=$val | ($rawArgs)")
            } elseif ($nativeName -match '^(TASK_COMBAT|TASK_SHOOT)') {
                $highlights["TASK_COMBAT_SHOOT"].Add("thread $threadId $nativeName($rawArgs)")
            } elseif ($nativeName -match 'RELATIONSHIP') {
                $highlights["RELATIONSHIP"].Add("thread $threadId $nativeName($rawArgs)")
            }
        } elseif ($line -match $countRegex) {
            $cNative = $Matches[2]
            if ($cNative -match $targetCountPattern) {
                $countHits.Add($line.Trim())
            }
        }
    }

    Write-Host "=== Pursuit & Drive-By Trace Parse ==="
    Write-Host "File: $Path ($($lines.Count) lines, $totalCalls call lines)"

    Write-Host ""
    Write-Host "--- Thread x Native Counts ---"
    if ($byThreadNative.Count -eq 0) {
        Write-Host "(none)"
    } else {
        $byThreadNative.GetEnumerator() | Sort-Object Name | ForEach-Object {
            Write-Host ("  {0,-60} {1}" -f $_.Name, $_.Value)
        }
    }

    Write-Host ""
    Write-Host "--- Distinct Argument Patterns & Samples (max 5/native) ---"
    if ($byNativePatterns.Count -eq 0) {
        Write-Host "(none)"
    } else {
        foreach ($native in ($byNativePatterns.Keys | Sort-Object)) {
            $patterns = $byNativePatterns[$native]
            Write-Host "[$native] total=$($byNativeCount[$native]) distinct=$($patterns.Count)"
            foreach ($p in ($patterns.GetEnumerator() | Sort-Object Value -Descending)) {
                Write-Host "  pattern (x$($p.Value)): ($($p.Key))"
            }
            foreach ($s in $byNativeSamples[$native]) {
                Write-Host "  sample: $s"
            }
        }
    }

    Write-Host ""
    Write-Host "--- Highlights ---"
    foreach ($hKey in @("TASK_DRIVE_BY", "TASK_VEHICLE_CHASE", "SET_TASK_VEHICLE_CHASE_BEHAVIOR_FLAG", "TASK_COMBAT_SHOOT", "RELATIONSHIP")) {
        $items = $highlights[$hKey]
        Write-Host "  $hKey ($($items.Count) calls):"
        $show = $items | Select-Object -First 5
        foreach ($item in $show) {
            Write-Host "    $item"
        }
    }

    if ($countHits.Count -gt 0) {
        Write-Host ""
        Write-Host "--- trace count Hits (target natives) ---"
        foreach ($hit in $countHits) {
            Write-Host "  $hit"
        }
    }
}

if ($Mode -eq "Parse") {
    $targetPath = if ($TracePath) { $TracePath } else { $OutSlice }
    Invoke-ParseTrace -Path $targetPath
    exit 0
}

if (-not $ViceHookDir -or -not (Test-Path $ViceHookDir)) {
    Write-Host "[ERROR] Could not find folder containing ViceHook.dll."
    Write-Host "Pass -ViceHookDir ""C:\path\to\VODKA\mods""."
    exit 1
}

if ($Mode -eq "Stop") {
    $startConsoleLine = Get-LineCount -Path $ConsoleLog
    Set-Content -Path $RunFile -Value @("untrace") -Encoding ASCII
    Start-Sleep -Milliseconds 800
    if (Test-Path $ConsoleLog) {
        $cLines = @(Get-Content -Path $ConsoleLog -ErrorAction SilentlyContinue)
        if ($cLines.Count -gt $startConsoleLine) {
            $newC = @($cLines[$startConsoleLine..($cLines.Count - 1)])
            $confirm = $newC | Where-Object { $_ -match 'stopped tracing|nothing is traced' } | Select-Object -Last 1
            if ($confirm) { Write-Host "[OK] $confirm"; exit 0 }
        }
    }
    Write-Host "[OK] Sent untrace to $RunFile"
    exit 0
}

# --- Manual mode (default) ---
$startTraceLine   = Get-LineCount -Path $TraceLog
$startConsoleLine = Get-LineCount -Path $ConsoleLog
$startHookLine    = Get-LineCount -Path $HookLog

Write-Host "[INFO] Filter tokens: $($FilterTokens.Count)"
Write-Host "[INFO] Snapshots: ViceTrace=$startTraceLine, ViceConsole=$startConsoleLine, ViceHook=$startHookLine"

$aborted = $false

try {
    Set-Content -Path $RunFile -Value @(
        "# Pursuit & Drive-By Capture (Manual)",
        "untrace",
        "wait 500",
        $TraceCmd
    ) -Encoding ASCII

    Start-Sleep -Milliseconds 1500

    if (Test-Path $ConsoleLog) {
        $consoleLines = @(Get-Content -Path $ConsoleLog -ErrorAction SilentlyContinue)
        if ($consoleLines.Count -gt $startConsoleLine) {
            $newConsole = @($consoleLines[$startConsoleLine..($consoleLines.Count - 1)])
            $issues = @($newConsole | Where-Object { $_ -match 'over 1000|skipped|no native matches' })
            $lastTrace = $newConsole | Where-Object { $_ -match 'tracing \d+ natives' } | Select-Object -Last 1
            if ($lastTrace) { Write-Host "[OK] $lastTrace" }
            if ($issues.Count -gt 0) {
                $aborted = $true
                Write-Host "[ERROR] ViceConsole.log reported filter issues:"
                foreach ($iss in $issues) { Write-Host "  $iss" }
                throw "Aborting capture due to ViceConsole.log filter issues."
            }
        }
    }

    Write-Host ""
    Write-Host "Tracing active. Play normally, then press ENTER here to stop."
    [void](Read-Host)
} finally {
    $stopConsoleLine = Get-LineCount -Path $ConsoleLog
    if ($RunFile) {
        Set-Content -Path $RunFile -Value @("untrace") -Encoding ASCII
        Start-Sleep -Milliseconds 1000
        $confirmed = $null
        if (Test-Path $ConsoleLog) {
            $cLines = @(Get-Content -Path $ConsoleLog -ErrorAction SilentlyContinue)
            if ($cLines.Count -gt $stopConsoleLine) {
                $newC = @($cLines[$stopConsoleLine..($cLines.Count - 1)])
                $confirmed = $newC | Where-Object { $_ -match 'stopped tracing|nothing is traced' } | Select-Object -Last 1
            }
        }
        if ($confirmed) {
            Write-Host "[OK] $confirmed"
        } else {
            Write-Host "[INFO] Sent untrace to $RunFile"
        }
    }
}

if (-not $aborted) {
    if (Test-Path $TraceLog) {
        $finalLines = @(Get-Content -Path $TraceLog -ErrorAction SilentlyContinue)
        if ($finalLines.Count -gt $startTraceLine) {
            $slice = @($finalLines[$startTraceLine..($finalLines.Count - 1)])
            Set-Content -Path $OutSlice -Value $slice -Encoding UTF8
            Write-Host "[OK] Saved $($slice.Count) lines to $OutSlice"
            Invoke-ParseTrace -Path $OutSlice
        } else {
            Write-Host "[WARN] No new lines written to ViceTrace.log."
        }
    }

    if (Test-Path $HookLog) {
        $hookLines = @(Get-Content -Path $HookLog -ErrorAction SilentlyContinue)
        if ($hookLines.Count -gt $startHookLine) {
            $newHook = @($hookLines[$startHookLine..($hookLines.Count - 1)])
            $p5New = @($newHook | Where-Object { $_ -match 'Phase5:' })
            Write-Host ""
            Write-Host "--- New ViceHook.log Phase5 Summary ---"
            Write-Host "  Total new Phase5 lines: $($p5New.Count)"
            if ($p5New.Count -gt 0) {
                $groups = $p5New | ForEach-Object {
                    if ($_ -match 'Phase5:\s+(\S+)') { $Matches[1] } else { "OTHER" }
                } | Group-Object | Sort-Object Name
                foreach ($g in $groups) {
                    Write-Host ("    {0,-20} {1}" -f $g.Name, $g.Count)
                }
            }
        }
    }
}

Write-Host ""
[void](Read-Host "Press ENTER to close")
if ($aborted) { exit 1 }
