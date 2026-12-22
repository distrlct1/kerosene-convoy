# Connects to ViceHook control pipe (\\.\pipe\ViceHook) and collects Phase 1 trace data.
# Requires [pipe] on = 1 in ViceHook.ini while GTA VI v1.0.2.1 is running.
param(
    [string]$ModsDir = "",
    [string]$OutFile = ""
)
$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $PSScriptRoot
if (-not $OutFile) {
    $OutFile = Join-Path $Root "phase1_report.txt"
}

function Send-VicePipeCommand {
    param([string]$Command)
    $pipe = New-Object System.IO.Pipes.NamedPipeClientStream(".", "ViceHook", [System.IO.Pipes.PipeDirection]::InOut)
    try {
        $pipe.Connect(3000)
        $writer = New-Object System.IO.StreamWriter($pipe, [System.Text.Encoding]::UTF8)
        $writer.AutoFlush = $true
        $reader = New-Object System.IO.StreamReader($pipe, [System.Text.Encoding]::UTF8)
        $writer.WriteLine($Command)
        return $reader.ReadLine()
    } finally {
        $pipe.Dispose()
    }
}

$report = New-Object System.Collections.Generic.List[string]
$report.Add("# Convoy & Escort Phase 1 Live Trace Report")
$report.Add("collected_at=$((Get-Date).ToString('o'))")
$report.Add("")

try {
    $snapshotCmds = @("perf", "pools", "GET_ENTITY_MODEL me")
    $report.Add("[initial_snapshot]")
    foreach ($cmd in $snapshotCmds) {
        $reply = Send-VicePipeCommand -Command $cmd
        $report.Add("> $cmd")
        $report.Add($reply)
        Write-Host "[trace] $cmd -> $reply"
    }

    $traceCmds = @(
        "trace TASK_VEHICLE*",
        "trace SET_DRIVE*",
        "trace SET_VEHICLE_LIGHTS",
        "trace SET_RELATIONSHIP*"
    )
    $report.Add("")
    $report.Add("[trace_arm]")
    foreach ($cmd in $traceCmds) {
        $reply = Send-VicePipeCommand -Command $cmd
        $report.Add("> $cmd")
        $report.Add($reply)
        Write-Host "[trace] Armed: $cmd"
    }

    Write-Host ""
    Write-Host "Drive around, test convoy deploy/escort/follow, or trigger a chase in GTA VI."
    [void](Read-Host "Press ENTER when ready to stop tracing and save phase1_report.txt")

    $stopReply = Send-VicePipeCommand -Command "untrace"
    $report.Add("")
    $report.Add("[trace_stop]")
    $report.Add("> untrace")
    $report.Add($stopReply)
} catch {
    $report.Add("")
    $report.Add("[pipe_error]")
    $report.Add($_.Exception.Message)
    Write-Host "[WARN] ViceHook control pipe unavailable. Ensure GTA VI is running with [pipe] on = 1 in ViceHook.ini."
}

# Attach ViceTrace.log if ModsDir exists
if ($ModsDir -and (Test-Path $ModsDir)) {
    $traceLog = Join-Path $ModsDir "ViceTrace.log"
    if (Test-Path $traceLog) {
        $report.Add("")
        $report.Add("[ViceTrace.log]")
        Get-Content $traceLog -Tail 300 | ForEach-Object { $report.Add($_) }
    }
}

$report | Set-Content -Path $OutFile -Encoding UTF8
Write-Host "[OK] Saved report to $OutFile"
