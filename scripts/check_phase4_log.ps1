param(
    [string]$LogPath = 'C:\Users\Syukr\AppData\Local\VODKA\mods\ViceHook.log'
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

if (-not (Test-Path -LiteralPath $LogPath)) {
    Write-Host "[FAIL] Log file not found: $LogPath" -ForegroundColor Red
    exit 1
}

$allLines = @(Get-Content -LiteralPath $LogPath)
$sessionStart = 0
for ($i = $allLines.Count - 1; $i -ge 0; $i--) {
    if ($allLines[$i] -match 'convoy-escort.*(init|loaded|started)' -or $allLines[$i] -match 'ViceHook.*(init|start|loaded)') {
        $sessionStart = $i
        break
    }
}

$sessionLines = $allLines[$sessionStart..($allLines.Count - 1)]
$metricLines = @($sessionLines | Where-Object { $_ -match 'Phase4Metric:' })

if ($metricLines.Count -eq 0) {
    Write-Host "[WARN] No Phase4Metric: lines found in latest session ($LogPath, lines $($sessionStart + 1)..$($allLines.Count))." -ForegroundColor Yellow
    Write-Host "Drive in GTA VI with an escort fleet, then re-run this script."
    exit 0
}

function Parse-MetricLine([string]$line) {
    if ($line -notmatch 'Phase4Metric:\s+(\S+)\s*(.*)$') {
        return $null
    }
    $obj = [ordered]@{ Event = $Matches[1] }
    $rest = $Matches[2]
    foreach ($m in [regex]::Matches($rest, '([a-zA-Z_]+)=([^\s]+)')) {
        $obj[$m.Groups[1].Value] = $m.Groups[2].Value
    }
    return [pscustomobject]$obj
}

$enters = New-Object System.Collections.Generic.List[object]
$exits = New-Object System.Collections.Generic.List[object]
$moods = New-Object System.Collections.Generic.List[object]
$summaries = New-Object System.Collections.Generic.List[object]

foreach ($line in $metricLines) {
    $rec = Parse-MetricLine $line
    if ($null -eq $rec) { continue }
    switch ($rec.Event) {
        'STANDSTILL_ENTER' { $enters.Add($rec) }
        'STANDSTILL_EXIT'  { $exits.Add($rec) }
        'MOOD_CHANGE'      { $moods.Add($rec) }
        'DRIVE_SUMMARY'    { $summaries.Add($rec) }
    }
}

$results = New-Object System.Collections.Generic.List[object]

# 1. Standstill enter delay (~0.5 s: 0.45..0.80 s)
if ($enters.Count -eq 0) {
    $results.Add([pscustomobject]@{ Check = 'Standstill enter delay'; Status = 'WARN'; Detail = 'No STANDSTILL_ENTER samples' })
} else {
    $bad = @($enters | Where-Object { $w = [double]$_.wait_s; ($w -lt 0.45) -or ($w -gt 0.80) })
    if ($bad.Count -eq 0) {
        $results.Add([pscustomobject]@{ Check = 'Standstill enter delay'; Status = 'PASS'; Detail = "$($enters.Count) samples within 0.45..0.80 s" })
    } else {
        $sample = $bad[0].wait_s
        $results.Add([pscustomobject]@{ Check = 'Standstill enter delay'; Status = 'FAIL'; Detail = "$($bad.Count)/$($enters.Count) out of range (sample wait_s=$sample)" })
    }
}

# 2. Standstill exit speed (>= 2.5 m/s)
if ($exits.Count -eq 0) {
    $results.Add([pscustomobject]@{ Check = 'Standstill exit speed'; Status = 'WARN'; Detail = 'No STANDSTILL_EXIT samples' })
} else {
    $bad = @($exits | Where-Object { [double]$_.player_speed_mps -lt 2.5 })
    if ($bad.Count -eq 0) {
        $results.Add([pscustomobject]@{ Check = 'Standstill exit speed'; Status = 'PASS'; Detail = "$($exits.Count) exits >= 2.5 m/s" })
    } else {
        $results.Add([pscustomobject]@{ Check = 'Standstill exit speed'; Status = 'FAIL'; Detail = "$($bad.Count)/$($exits.Count) exited below 2.5 m/s" })
    }
}

# 3. Standstill min escort distance vs min_config_dist_m
if ($exits.Count -eq 0) {
    $results.Add([pscustomobject]@{ Check = 'Standstill min distance'; Status = 'WARN'; Detail = 'No STANDSTILL_EXIT samples' })
} else {
    $validDist = @($exits | Where-Object { [double]$_.min_dist_m -ge 0.0 })
    if ($validDist.Count -eq 0) {
        $results.Add([pscustomobject]@{ Check = 'Standstill min distance'; Status = 'WARN'; Detail = 'No active escort distances recorded' })
    } else {
        $tooClose = @($validDist | Where-Object { [double]$_.min_dist_m -lt ([double]$_.min_config_dist_m * 0.5) })
        if ($tooClose.Count -eq 0) {
            $results.Add([pscustomobject]@{ Check = 'Standstill min distance'; Status = 'PASS'; Detail = "$($validDist.Count) stops stayed >= 50% of min_config_dist_m" })
        } else {
            $s = $tooClose[0]
            $results.Add([pscustomobject]@{ Check = 'Standstill min distance'; Status = 'WARN'; Detail = "$($tooClose.Count)/$($validDist.Count) tight stops (sample min=$($s.min_dist_m) cfg=$($s.min_config_dist_m))" })
        }
    }
}

# 4. Zero WEAVE triggers with has_reversal=0
$badWeave = @($moods | Where-Object { $_.reason -eq 'WEAVE' -and $_.has_reversal -eq '0' })
if ($badWeave.Count -eq 0) {
    $weaveCnt = @($moods | Where-Object { $_.reason -eq 'WEAVE' }).Count
    $results.Add([pscustomobject]@{ Check = 'Weave requires reversal'; Status = 'PASS'; Detail = "0 bad WEAVE triggers ($weaveCnt total WEAVE)" })
} else {
    $results.Add([pscustomobject]@{ Check = 'Weave requires reversal'; Status = 'FAIL'; Detail = "$($badWeave.Count) WEAVE trigger(s) with has_reversal=0" })
}

# 5. Cut-Up -> Calm cooldown dwell >= 3.0 s and speed <= 14.0 m/s
$cooldowns = @($moods | Where-Object { $_.from -eq 'Cut-Up' -and $_.to -eq 'Calm' -and $_.reason -eq 'COOLDOWN' })
if ($cooldowns.Count -eq 0) {
    $results.Add([pscustomobject]@{ Check = 'Cut-Up -> Calm cooldown'; Status = 'WARN'; Detail = 'No COOLDOWN return samples' })
} else {
    $badCd = @($cooldowns | Where-Object { ([double]$_.dwell_s -lt 3.0) -or ([double]$_.player_speed_mps -gt 14.0) })
    if ($badCd.Count -eq 0) {
        $results.Add([pscustomobject]@{ Check = 'Cut-Up -> Calm cooldown'; Status = 'PASS'; Detail = "$($cooldowns.Count) returns met dwell>=3.0s and speed<=14.0" })
    } else {
        $s = $badCd[0]
        $results.Add([pscustomobject]@{ Check = 'Cut-Up -> Calm cooldown'; Status = 'FAIL'; Detail = "$($badCd.Count)/$($cooldowns.Count) invalid (sample dwell=$($s.dwell_s) spd=$($s.player_speed_mps))" })
    }
}

# 6. Zero first-tick bogus Cut-Up
$badFirst = @($moods | Where-Object { $_.to -eq 'Cut-Up' -and $_.first_tick -eq '1' })
if ($badFirst.Count -eq 0) {
    $results.Add([pscustomobject]@{ Check = 'No first-tick Cut-Up'; Status = 'PASS'; Detail = '0 bogus first-tick Cut-Up triggers' })
} else {
    $results.Add([pscustomobject]@{ Check = 'No first-tick Cut-Up'; Status = 'FAIL'; Detail = "$($badFirst.Count) first-tick Cut-Up trigger(s)" })
}

# 7. Zero mood-caused TASK_VEHICLE_CHASE re-dispatches
$redispatches = 0
foreach ($s in $summaries) {
    $redispatches += [int]$s.mood_chase_redispatches
}
if ($redispatches -eq 0) {
    $results.Add([pscustomobject]@{ Check = 'Mood chase re-dispatches'; Status = 'PASS'; Detail = "0 re-dispatches across $($summaries.Count) summary line(s)" })
} else {
    $results.Add([pscustomobject]@{ Check = 'Mood chase re-dispatches'; Status = 'FAIL'; Detail = "$redispatches mood-caused re-dispatch(es)" })
}

Write-Host "`nPhase 4 Log Audit ($LogPath)"
Write-Host "Metrics parsed: enter=$($enters.Count) exit=$($exits.Count) mood=$($moods.Count) summary=$($summaries.Count)`n"
$results | Format-Table -AutoSize

Write-Host "Cleanup instructions once Phase 4 is accepted:"
Write-Host "  1. Remove all blocks marked '// TEMPORARY Phase 4 diagnostic metrics' in src/driving_controller.h and src/driving_controller.cpp."
Write-Host "  2. Delete scripts/check_phase4_log.ps1."
Write-Host "  3. Run scripts\verify.ps1 to confirm clean build and tests."
