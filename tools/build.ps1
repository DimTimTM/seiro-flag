<#
.SYNOPSIS
  Build SEIRO FLAG firmware into release\SEIRO_FLAG_v<version>.hex (reproducible: pinned core + FastLED).
  Needs arduino-cli (bundled with Arduino IDE 2.x) and the arduino:avr 1.8.6 core installed.
#>
param([string]$Cli = 'C:\Program Files\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe')
$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$cfg  = Join-Path $Root 'build_env\arduino-cli.yaml'
$sk   = Join-Path $Root 'firmware\SEIRO_FLAG'
$ver  = ([regex]'#define FW_VERSION\s+"([^"]+)"').Match((Get-Content "$sk\config.h" -Raw)).Groups[1].Value
if (-not $ver) { throw 'FW_VERSION not found in config.h' }

$ErrorActionPreference = 'Continue'
$out = & $Cli --config-file $cfg compile --fqbn seiro:avr:flag --warnings all `
        --output-dir "$Root\build\out" --build-path "$Root\build\tmp" $sk 2>&1 | ForEach-Object { "$_" }
$rc = $LASTEXITCODE
$ErrorActionPreference = 'Stop'
$out | Select-String 'SEIRO_FLAG\\[A-Za-z_]+\.(h|ino):\d+:\d+: (warning|error)' | ForEach-Object { $_.Line }
$out | Select-Object -Last 2
if ($rc -ne 0) { throw "build failed ($rc)" }

New-Item -ItemType Directory -Force "$Root\release" | Out-Null
$hex = "$Root\release\SEIRO_FLAG_v$ver.hex"
Copy-Item "$Root\build\out\SEIRO_FLAG.ino.hex" $hex -Force
Copy-Item "$Root\build\out\SEIRO_FLAG.ino.elf" "$Root\release\SEIRO_FLAG_v$ver.elf" -Force
$sha = (Get-FileHash $hex -Algorithm SHA256).Hash
"$sha  $(Split-Path $hex -Leaf)" | Set-Content "$hex.sha256" -Encoding ASCII
Write-Host "OK  $hex`n    SHA256 $sha"
