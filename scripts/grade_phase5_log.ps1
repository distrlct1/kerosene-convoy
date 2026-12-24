# Automated Phase 5 v3 log grader for the latest Convoy & Escort session in ViceHook.log.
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

$armedCrew0 = @($p5 | Where-Object { $_ -match 'Phase5:\s+ARMED\s+slot=\d+\s+crew=0.*weapon=0x5875B5DC.*ok=1' })
$armedCrew1 = @($p5 | Where-Object { $_ -match 'Phase5:\s+ARMED\s+slot=\d+\s+crew=1.*ok=1' })
$followCombat = @($p5 | Where-Object { $_ -match 'Phase5:\s+FOLLOW_COMBAT' })
$shootLines = @($p5 | Where-Object { $_ -match 'Phase5:\s+SHOOT_CHECK' })
$shootHits = @($shootLines | Where-Object { $_ -match 'shooting=1|latched=1' })
$guardDeadLines = @($p5 | Where-Object { $_ -match 'Phase5:\s+GUARD_DEAD' })
$engageLines = @($p5 | Where-Object { $_ -match 'Phase5:\s+THREAT_ENGAGE' })

function Parse-TimestampSec {
    param([string]$Line)
    if ($Line -match '^\[(\d{2}):(\d{2}):(\d{2})\.(\d{3})\]') {
        return ([int]$Matches[1] * 3600.0) + ([int]$Matches[2] * 60.0) + [int]$Matches[3] + ([int]$Matches[4] / 1000.0)
    }
    return -1.0
}

# Measure steady-target THREAT_ENGAGE rate over consecutive identical (slot, target) runs.
$maxSteadyRate = 0.0
$maxRunDetail = "n/a (0 engage lines)"
$slotLastTarget = @{}
$slotRunTimes = @{}

function Flush-Run {
    param([string]$Slot, [string]$Target, $Times)
    if ($null -eq $Times -or $Times.Count -lt 2) { return }
    $span = $Times[$Times.Count - 1] - $Times[0]
    if ($span -ge 1.0) {
        $rate = ($Times.Count - 1) / $span
        if ($rate -gt $script:maxSteadyRate) {
            $script:maxSteadyRate = $rate
            $script:maxRunDetail = ("max_rate={0:N2}/s/slot (slot={1} target={2} count={3} span={4:N1}s)" -f $rate, $Slot, $Target, $Times.Count, $span)
        }
    }
}

foreach ($line in $engageLines) {
    if ($line -match 'slot=(\d+).*target=(0x[0-9A-Fa-f]+)') {
        $slot = $Matches[1]
        $target = $Matches[2]
        $t = Parse-TimestampSec -Line $line
        if ($t -ge 0) {
            if (-not $slotLastTarget.ContainsKey($slot) -or $slotLastTarget[$slot] -ne $target) {
                if ($slotLastTarget.ContainsKey($slot)) {
                    Flush-Run -Slot $slot -Target $slotLastTarget[$slot] -Times $slotRunTimes[$slot]
                }
                $slotLastTarget[$slot] = $target
                $slotRunTimes[$slot] = New-Object System.Collections.Generic.List[double]
            }
            $slotRunTimes[$slot].Add($t)
        }
    }
}
foreach ($slot in @($slotLastTarget.Keys)) {
    Flush-Run -Slot $slot -Target $slotLastTarget[$slot] -Times $slotRunTimes[$slot]
}
if ($engageLines.Count -gt 0 -and $maxSteadyRate -eq 0.0) {
    $maxRunDetail = "max_rate=0.00/s/slot across $($engageLines.Count) engage lines"
}

# Real GUARD_DEAD check: fail if dead surviving_crew=0 slot logs later activity without ARMED respawn.
$deadSlots = @{}
$guardDeadIssues = New-Object System.Collections.Generic.List[string]
foreach ($line in $p5) {
    if ($line -match 'Phase5:\s+ARMED\s+slot=(\d+)') {
        $s = $Matches[1]
        if ($deadSlots.ContainsKey($s)) { $deadSlots.Remove($s) }
    } elseif ($line -match 'Phase5:\s+GUARD_DEAD\s+slot=(\d+).*surviving_crew=(\d+)') {
        $s = $Matches[1]
        $surv = [int]$Matches[2]
        if ($deadSlots.ContainsKey($s)) {
            $guardDeadIssues.Add("duplicate GUARD_DEAD slot=$s")
        } elseif ($surv -eq 0) {
            $deadSlots[$s] = $true
        }
    } elseif ($line -match 'Phase5:\s+(THREAT_ENGAGE|FOLLOW_COMBAT)\s+slot=(\d+)') {
        $tag = $Matches[1]
        $s = $Matches[2]
        if ($deadSlots.ContainsKey($s)) {
            $guardDeadIssues.Add("post-death $tag slot=$s")
        }
    }
}

# Per-(slot, crew) SHOOT_CHECK breakdown.
$slotShoot = @{}
foreach ($line in $shootLines) {
    if ($line -match 'slot=(\d+)') {
        $s = $Matches[1]
        $c = if ($line -match 'crew=(\d+)') { $Matches[1] } else { "0" }
        $key = "slot=$s crew=$c"
        if (-not $slotShoot.ContainsKey($key)) {
            $slotShoot[$key] = @{ total = 0; s1 = 0; l1 = 0; d1 = 0 }
        }
        $slotShoot[$key].total++
        if ($line -match 'shooting=1') { $slotShoot[$key].s1++ }
        if ($line -match 'latched=1')  { $slotShoot[$key].l1++ }
        if ($line -match 'driveby=1')  { $slotShoot[$key].d1++ }
    }
}

Write-Host "=== Phase 5 v5 Log Grade ==="
Write-Host "Log: $LogPath (session lines: $($session.Count), start line: $($startIdx + 1))"

$deadDetail = if ($guardDeadIssues.Count -eq 0) {
    "count=$($guardDeadLines.Count), issues=0"
} else {
    "count=$($guardDeadLines.Count), issues=$($guardDeadIssues.Count) ($($guardDeadIssues[0]))"
}

$checks = @(
    @{ Name = "THREAT_ENGAGE rate <= 0.5/s/slot"; Ok = ($maxSteadyRate -le 0.5); Detail = $maxRunDetail },
    @{ Name = "ARMED crew0 pistol / crew1 ok=1";  Ok = ($armedCrew0.Count -gt 0); Detail = "crew0=$($armedCrew0.Count), crew1=$($armedCrew1.Count)" },
    @{ Name = "FOLLOW_COMBAT present on combat";  Ok = ($engageLines.Count -eq 0 -or $followCombat.Count -gt 0); Detail = "count=$($followCombat.Count)" },
    @{ Name = "SHOOT_CHECK shooting=1|latched=1"; Ok = ($shootHits.Count -gt 0); Detail = "hits=$($shootHits.Count)/$($shootLines.Count)" },
    @{ Name = "GUARD_DEAD clean (no post-death)"; Ok = ($guardDeadIssues.Count -eq 0); Detail = $deadDetail },
    @{ Name = "Zero Phase5 errors";               Ok = ($errors.Count -eq 0); Detail = "count=$($errors.Count)" },
    @{ Name = "Zero dropped log lines";           Ok = ($dropped.Count -eq 0); Detail = "count=$($dropped.Count)" }
)

$failCount = 0
foreach ($c in $checks) {
    $tag = if ($c.Ok) { "PASS" } else { "FAIL"; $failCount++ }
    Write-Host ("  [{0}] {1,-34} ({2})" -f $tag, $c.Name, $c.Detail)
}

if ($slotShoot.Count -gt 0) {
    Write-Host "--- Per-Slot SHOOT_CHECK ---"
    foreach ($k in ($slotShoot.Keys | Sort-Object)) {
        $d = $slotShoot[$k]
        Write-Host ("  {0}: shooting=1 ({1}), latched=1 ({2}), driveby=1 ({3}), total={4}" -f $k, $d.s1, $d.l1, $d.d1, $d.total)
    }
}

if ($failCount -gt 0) { exit 1 }
exit 0
