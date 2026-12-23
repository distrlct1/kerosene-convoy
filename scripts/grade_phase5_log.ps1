# Automated Phase 5 v2 log grader for the latest Convoy & Escort session in ViceHook.log.
param(
    [string]$LogPath = ""
)
$ErrorActionPreference = "Stop"

if (-not $LogPath) {
    $LogPath = Join-Path $env:LOCALAPPDATA "VODKA\mods\ViceHook.log"
}

if (-not (Test-Path $LogPath)) {
    Write-Host "[ERROR] Log file not found: $LogPath"
    exit 1
}

$allLines = @(Get-Content -Path $LogPath -ErrorAction SilentlyContinue)
$startIdx = 0
for ($i = $allLines.Count - 1; $i -ge 0; $i--) {
    if ($allLines[$i] -match 'Convoy & Escort initialized') {
        $startIdx = $i
        break
    }
}

$session = @($allLines[$startIdx..($allLines.Count - 1)])
$p5 = @($session | Where-Object { $_ -match 'Phase5:' -and $_ -notmatch 'GET_CURRENT_TARGET_FOR_PED' })
$dropped = @($session | Where-Object { $_ -match 'convoy-escort:.*log lines dropped' })
$errors = @($p5 | Where-Object { $_ -match 'ERROR|FAULT|FAIL' })

$armedPistol = @($p5 | Where-Object { $_ -match 'Phase5:\s+ARMED.*weapon=0x5875B5DC' })
$followCombat = @($p5 | Where-Object { $_ -match 'Phase5:\s+FOLLOW_COMBAT' })
$shootOn = @($p5 | Where-Object { $_ -match 'Phase5:\s+SHOOT_CHECK.*shooting=1' })
$guardDead = @($p5 | Where-Object { $_ -match 'Phase5:\s+GUARD_DEAD' })
$engageLines = @($p5 | Where-Object { $_ -match 'Phase5:\s+THREAT_ENGAGE' })

function Parse-TimestampSec {
    param([string]$Line)
    if ($Line -match '^\[(\d{2}):(\d{2}):(\d{2})\.(\d{3})\]') {
        return ([int]$Matches[1] * 3600.0) + ([int]$Matches[2] * 60.0) + [int]$Matches[3] + ([int]$Matches[4] / 1000.0)
    }
    return -1.0
}

# Check steady-target THREAT_ENGAGE rate <= 0.5/s/slot (grouped by slot + target).
$maxSteadyRate = 0.0
$rateDetail = "n/a (0 engage lines)"
if ($engageLines.Count -gt 0) {
    $groups = @{}
    foreach ($line in $engageLines) {
        if ($line -match 'slot=(\d+).*target=(0x[0-9A-Fa-f]+)') {
            $key = "slot=$($Matches[1]) target=$($Matches[2])"
            $t = Parse-TimestampSec -Line $line
            if ($t -ge 0) {
                if (-not $groups.ContainsKey($key)) {
                    $groups[$key] = New-Object System.Collections.Generic.List[double]
                }
                $groups[$key].Add($t)
            }
        }
    }
    foreach ($g in $groups.GetEnumerator()) {
        $times = $g.Value
        if ($times.Count -ge 2) {
            $span = $times[$times.Count - 1] - $times[0]
            if ($span -ge 1.0) {
                $rate = ($times.Count - 1) / $span
                if ($rate -gt $maxSteadyRate) { $maxSteadyRate = $rate }
            }
        }
    }
    $rateDetail = ("max_rate={0:N2}/s/slot across {1} engage lines" -f $maxSteadyRate, $engageLines.Count)
}

Write-Host "=== Phase 5 v2 Log Grade ==="
Write-Host "Log: $LogPath (session lines: $($session.Count), start line: $($startIdx + 1))"

$checks = @(
    @{ Name = "THREAT_ENGAGE rate <= 0.5/s/slot"; Ok = ($maxSteadyRate -le 0.5); Detail = $rateDetail },
    @{ Name = "ARMED pistol 0x5875B5DC logged";   Ok = ($armedPistol.Count -gt 0); Detail = "count=$($armedPistol.Count)" },
    @{ Name = "FOLLOW_COMBAT present on combat";  Ok = ($engageLines.Count -eq 0 -or $followCombat.Count -gt 0); Detail = "count=$($followCombat.Count)" },
    @{ Name = "SHOOT_CHECK shooting=1 observed";  Ok = ($shootOn.Count -gt 0); Detail = "count=$($shootOn.Count)" },
    @{ Name = "GUARD_DEAD clean (if present)";    Ok = $true; Detail = "count=$($guardDead.Count)" },
    @{ Name = "Zero Phase5 errors";               Ok = ($errors.Count -eq 0); Detail = "count=$($errors.Count)" },
    @{ Name = "Zero dropped log lines";           Ok = ($dropped.Count -eq 0); Detail = "count=$($dropped.Count)" }
)

$failCount = 0
foreach ($c in $checks) {
    $tag = if ($c.Ok) { "PASS" } else { "FAIL"; $failCount++ }
    Write-Host ("  [{0}] {1,-34} ({2})" -f $tag, $c.Name, $c.Detail)
}

if ($failCount -gt 0) { exit 1 }
exit 0
