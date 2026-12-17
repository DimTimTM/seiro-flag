<#
.SYNOPSIS
  One-time setup of the SEIRO FLAG build environment on this PC:
  writes build_env\arduino-cli.yaml (paths of this machine) and installs the pinned FastLED 3.6.0
  into build_env\sketchbook\libraries. Needs Arduino IDE 2.x (arduino-cli) with Arduino AVR Boards 1.8.6.
#>
param([string]$Cli = 'C:\Program Files\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe')
$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$be   = Join-Path $Root 'build_env'
$data = ("$env:LOCALAPPDATA\Arduino15") -replace '\\', '/'
$user = ("$be\sketchbook") -replace '\\', '/'
$yaml = "directories:`n  data: $data`n  downloads: $data/staging`n  user: $user`nlibrary:`n  enable_unsafe_install: false`n"
[IO.File]::WriteAllText((Join-Path $be 'arduino-cli.yaml'), $yaml, (New-Object Text.UTF8Encoding $false))
& $Cli --config-file (Join-Path $be 'arduino-cli.yaml') core install arduino:avr@1.8.6
& $Cli --config-file (Join-Path $be 'arduino-cli.yaml') lib install 'FastLED@3.6.0'
Write-Host 'Build environment ready. Next: tools\build.ps1' -ForegroundColor Green
