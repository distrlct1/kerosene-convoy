# Fetches MIT-licensed upstream SDK repositories into third_party/
$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $PSScriptRoot
$ThirdParty = Join-Path $Root "third_party"

if (-not (Test-Path $ThirdParty)) {
    New-Item -ItemType Directory -Path $ThirdParty | Out-Null
}

function Fetch-Repo {
    param(
        [string]$Name,
        [string]$Url,
        [string]$Dest
    )
    if (Test-Path $Dest) {
        Write-Host "[fetch_sdks] $Name already present at $Dest"
    } else {
        Write-Host "[fetch_sdks] Cloning $Name from $Url ..."
        git clone --depth 1 $Url $Dest
        if ($LASTEXITCODE -ne 0) {
            throw "Failed to clone $Name ($Url)"
        }
    }
}

Fetch-Repo -Name "Kerosene (MIT)" -Url "https://github.com/ACDevkit/Kerosene.git" -Dest (Join-Path $ThirdParty "Kerosene")
Fetch-Repo -Name "ViceHook (MIT)" -Url "https://github.com/0x000NULL/vicehook.git" -Dest (Join-Path $ThirdParty "vicehook")

Write-Host "[fetch_sdks] Done."
