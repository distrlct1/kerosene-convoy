# Runs two separate ViceHook `trace count` captures via ViceConsole.run and splits each report
# into its own log file so Clip A (Jason/Lucia follow) and Clip B (RydeMe/Taxi hurry) never mix.
param(
    [string]$ViceHookDir = "",
    [int]$DurationSeconds = 15
)
$ErrorActionPreference = "Stop"

if ($DurationSeconds -lt 1) { $DurationSeconds = 1 }
if ($DurationSeconds -gt 300) { $DurationSeconds = 300 }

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
    Write-Host "Pass it explicitly: scripts\capture_trace_count.bat -ViceHookDir ""C:\path\to\ViceHook\folder"""
    exit 1
}

$RunFile  = Join-Path $ViceHookDir "ViceConsole.run"
$TraceLog = Join-Path $ViceHookDir "ViceTrace.log"
$OutFollow = Join-Path $ViceHookDir "trace_count_follow.log"
$OutRydeme = Join-Path $ViceHookDir "trace_count_rydeme.log"

function Get-LineCount {
    param([string]$Path)
    if (-not (Test-Path $Path)) { return 0 }
    return (Get-Content -Path $Path -ErrorAction SilentlyContinue).Count
}

function Invoke-TraceCountClip {
    param(
        [string]$ClipName,
        [string]$OutPath,
        [string]$Instruction
    )

    Write-Host ""
    Write-Host "=== $ClipName ($DurationSeconds s) ==="
    Write-Host $Instruction
    [void](Read-Host "Press ENTER right before you trigger the action")

    $startLine = Get-LineCount -Path $TraceLog
    Set-Content -Path $RunFile -Value @("# $ClipName", "trace count $DurationSeconds") -Encoding ASCII
    Write-Host "[OK] Counting ALL game-script natives for $DurationSeconds s..."

    $deadline = (Get-Date).AddSeconds($DurationSeconds + 15)
    $foundReport = $false
    while ((Get-Date) -lt $deadline) {
        Start-Sleep -Milliseconds 500
        if (Test-Path $TraceLog) {
            $lines = @(Get-Content -Path $TraceLog -ErrorAction SilentlyContinue)
            if ($lines.Count -gt $startLine) {
                $newLines = $lines[$startLine..($lines.Count - 1)]
                if ($newLines | Where-Object { $_ -match 'count over ' }) {
                    $foundReport = $true
                    break
                }
            }
        }
    }

    if (-not $foundReport) {
        Set-Content -Path $RunFile -Value @("untrace") -Encoding ASCII
        Write-Host "[WARN] Timed out waiting for count report. Wrote 'untrace' to ViceConsole.run."
        return
    }

    # Wait briefly so all countReport() lines flush into ViceTrace.log.
    Start-Sleep -Milliseconds 1000
    $finalLines = @(Get-Content -Path $TraceLog -ErrorAction SilentlyContinue)
    if ($finalLines.Count -gt $startLine) {
        $clipLines = $finalLines[$startLine..($finalLines.Count - 1)]
        Set-Content -Path $OutPath -Value $clipLines -Encoding UTF8
        Write-Host "[OK] Saved $($clipLines.Count) lines to: $OutPath"
    } else {
        Write-Host "[WARN] No new lines found in ViceTrace.log for $ClipName."
    }
}

Invoke-TraceCountClip `
    -ClipName "Clip A: Jason/Lucia Follow" `
    -OutPath $OutFollow `
    -Instruction "Get in your car with Jason/Lucia ready in a second vehicle. Press ENTER, then command them to follow and drive through traffic for $DurationSeconds s."

Invoke-TraceCountClip `
    -ClipName "Clip B: RydeMe/Taxi Hurry" `
    -OutPath $OutRydeme `
    -Instruction "Get inside a moving RydeMe/Taxi. Press ENTER, then trigger 'hurry / drive faster' and ride through traffic for $DurationSeconds s."

Write-Host ""
Write-Host "[DONE] Separate count reports saved:"
Write-Host "  Clip A: $OutFollow"
Write-Host "  Clip B: $OutRydeme"
Write-Host "Reply 'Done' so the assistant can compare both logs."
