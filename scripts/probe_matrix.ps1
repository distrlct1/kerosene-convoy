# Automated ViceHook control-pipe probe matrix (P0-P8) for GTA VI v1.0.2.1.
# Requires [pipe] on = 1 in ViceHook.ini while GTA VI is running.
# Flushes every command to convoy_probe_results.txt BEFORE sending it (crash-safe last line).
param(
    [ValidateSet("Menu", "P0", "P1", "P2", "P3", "P4", "P5", "P6", "P7", "P8")]
    [string]$Probe = "Menu",
    [string]$OutFile = ""
)
$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $PSScriptRoot
if (-not $OutFile) {
    $OutFile = Join-Path $Root "convoy_probe_results.txt"
}

function Write-ProbeLog {
    param([string]$Line)
    Add-Content -Path $OutFile -Value $Line -Encoding UTF8
    Write-Host $Line
}

function Invoke-VhPipe {
    param([string]$Command)
    # Flush BEFORE call so a game crash still leaves the exact tripping call in the log.
    Write-ProbeLog ("> SEND: " + $Command)
    $pipe = New-Object System.IO.Pipes.NamedPipeClientStream(".", "ViceHook", [System.IO.Pipes.PipeDirection]::InOut)
    try {
        $pipe.Connect(3000)
        $writer = New-Object System.IO.StreamWriter($pipe, [System.Text.Encoding]::UTF8)
        $writer.AutoFlush = $true
        $reader = New-Object System.IO.StreamReader($pipe, [System.Text.Encoding]::UTF8)
        $writer.WriteLine($Command)
        $reply = $reader.ReadLine()
        Write-ProbeLog ("< RECV: " + $reply)
        return $reply
    } finally {
        $pipe.Dispose()
    }
}

function Run-P0 {
    Write-ProbeLog ""
    Write-ProbeLog "=== P0: Heading Units ==="
    $r1 = Invoke-VhPipe "GET_ENTITY_HEADING me"
    Write-Host "Turn approximately 90 degrees right in-game."
    [void](Read-Host "Press ENTER when ready for second heading sample")
    $r2 = Invoke-VhPipe "GET_ENTITY_HEADING me"
    if ($r1 -match '(-?\d+\.\d+)' -and $r2 -match '(-?\d+\.\d+)') {
        # Note: JSON replies may contain numbers; inspect logged values directly for exact delta.
        Write-ProbeLog ("INFO: Compare RECV values above (~1.57 delta = RADIANS, ~90 delta = DEGREES).")
    }
}

function Run-P1 {
    Write-ProbeLog ""
    Write-ProbeLog "=== P1: Seat Index Mapping (Sit in Driver Seat of a 4-Door Car) ==="
    [void](Invoke-VhPipe "GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS veh")
    for ($i = -2; $i -le 8; $i++) {
        [void](Invoke-VhPipe "IS_VEHICLE_SEAT_FREE veh $i")
        [void](Invoke-VhPipe "GET_PED_IN_VEHICLE_SEAT veh $i")
    }
}

function Run-P2 {
    Write-ProbeLog ""
    Write-ProbeLog "=== P2: Spawned vs Parked Seating Timing (Step-Down Safe Order) ==="
    Write-Host "WARNING: Tests SET_PED_INTO_VEHICLE / TASK_WARP_PED_INTO_VEHICLE."
    Write-Host "Log flushes BEFORE each call in case a delay under 1500 ms crashes."
    $delays = @(2000, 1500, 1000, 500, 0)
    foreach ($ms in $delays) {
        $ans = Read-Host "Test delay ${ms}ms? (y/n)"
        if ($ans -ne "y") { continue }
        Write-ProbeLog "--- P2 step delay=${ms}ms ---"
        Start-Sleep -Milliseconds $ms
        [void](Invoke-VhPipe "SET_PED_INTO_VEHICLE me veh -1")
    }
}

function Run-P3 {
    Write-ProbeLog ""
    Write-ProbeLog "=== P3: Empty-Vehicle Escort Test (Zero Ped Entity) ==="
    Write-Host "Stand or sit in your vehicle near an empty vehicle handle saved as `$1, or inspect log output."
    $ans = Read-Host "Send null-ped TASK_VEHICLE_ESCORT guard test? (y/n)"
    if ($ans -eq "y") {
        [void](Invoke-VhPipe "TASK_VEHICLE_ESCORT 0 veh veh -1 20.0 0 8.0")
        Start-Sleep -Seconds 2
        [void](Invoke-VhPipe "GET_ENTITY_SPEED veh")
        [void](Invoke-VhPipe "TASK_VEHICLE_FOLLOW 0 veh me 20.0 0 8 false")
    }
}

function Run-P4 {
    Write-ProbeLog ""
    Write-ProbeLog "=== P4: Ghost Driver Attribute Probes (Player in Vehicle) ==="
    $ans = Read-Host "Toggle invisibility/alpha briefly on player for visual check? (y/n)"
    if ($ans -ne "y") { return }
    [void](Invoke-VhPipe "SET_ENTITY_VISIBLE me false")
    Start-Sleep -Seconds 2
    [void](Invoke-VhPipe "IS_ENTITY_VISIBLE me")
    [void](Invoke-VhPipe "SET_ENTITY_VISIBLE me true")
    [void](Invoke-VhPipe "SET_ENTITY_ALPHA me 0 false")
    Start-Sleep -Seconds 2
    [void](Invoke-VhPipe "RESET_ENTITY_ALPHA me")
}

function Run-P5 {
    Write-ProbeLog ""
    Write-ProbeLog "=== P5: Trace TASK_VEHICLE_ESCORT / Driving Style Live ==="
    [void](Invoke-VhPipe "trace TASK_VEHICLE*")
    [void](Invoke-VhPipe "trace SET_DRIVE*")
    [void](Invoke-VhPipe "trace SET_VEHICLE_LIGHTS")
    Write-Host "Trigger a chase, companion drive, or escort in GTA VI now."
    [void](Read-Host "Press ENTER to stop trace")
    [void](Invoke-VhPipe "untrace")
}

function Run-P6 {
    Write-ProbeLog ""
    Write-ProbeLog "=== P6: Mission Entity & Pool Check ==="
    [void](Invoke-VhPipe "pools")
    [void](Invoke-VhPipe "IS_ENTITY_A_MISSION_ENTITY veh")
}

function Run-P7 {
    Write-ProbeLog ""
    Write-ProbeLog "=== P7: CLEAR_PED_TASKS & Door Lock Probe ==="
    for ($m = 0; $m -le 4; $m++) {
        $ans = Read-Host "Test SET_VEHICLE_DOORS_LOCKED veh $m? (y/n)"
        if ($ans -eq "y") {
            [void](Invoke-VhPipe "SET_VEHICLE_DOORS_LOCKED veh $m")
        }
    }
    [void](Invoke-VhPipe "SET_VEHICLE_DOORS_LOCKED veh 0")
}

function Run-P8 {
    Write-ProbeLog ""
    Write-ProbeLog "=== P8: Perf & Pool Stability Snapshot ==="
    [void](Invoke-VhPipe "perf")
    [void](Invoke-VhPipe "pools")
}

if ($Probe -eq "Menu") {
    Write-Host "Select Probe to Run (requires GTA VI running with [pipe] on = 1 in ViceHook.ini):"
    Write-Host "  P0 - Heading units (radians vs degrees)"
    Write-Host "  P1 - Seat index mapping (-2..8)"
    Write-Host "  P2 - Spawned vs parked seating timing (safe step-down)"
    Write-Host "  P3 - Empty-vehicle escort guard test"
    Write-Host "  P4 - Ghost driver visibility/alpha test"
    Write-Host "  P5 - Trace TASK_VEHICLE* / SET_DRIVE* / SET_VEHICLE_LIGHTS"
    Write-Host "  P6 - Mission entity & pool check"
    Write-Host "  P7 - CLEAR_PED_TASKS & door lock enum test"
    Write-Host "  P8 - Perf & pool stability snapshot"
    $Probe = (Read-Host "Enter P0-P8").ToUpper()
}

Write-ProbeLog ("# Probe Matrix Run: " + $Probe + " @ " + (Get-Date).ToString("o"))

try {
    switch ($Probe) {
        "P0" { Run-P0 }
        "P1" { Run-P1 }
        "P2" { Run-P2 }
        "P3" { Run-P3 }
        "P4" { Run-P4 }
        "P5" { Run-P5 }
        "P6" { Run-P6 }
        "P7" { Run-P7 }
        "P8" { Run-P8 }
        default { Write-Host "Unknown probe: $Probe" }
    }
} catch {
    Write-ProbeLog ("ERROR: " + $_.Exception.Message)
    Write-Host "[WARN] ViceHook control pipe unavailable. Check GTA VI is running with [pipe] on = 1 in ViceHook.ini."
}

Write-Host "[OK] Results appended to $OutFile"
