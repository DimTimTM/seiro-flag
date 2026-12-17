<#
.SYNOPSIS
  SEIRO FLAG - production flashing station (Windows PowerShell 5.1+).

.DESCRIPTION
  For each unit: finds the board (new blank Pro Micro, Arduino-flashed board or a SEIRO FLAG with older
  firmware), optionally saves its current flash, jumps into the Caterina bootloader (1200-baud touch),
  writes and verifies the firmware with avrdude, waits for the device to come back, runs the
  automatic self-test (tools\seiro_tool.py selftest), optionally stores the orientation, and appends
  a line to the production log.

  Close SimHub first: the COM port is exclusive.

.EXAMPLE
  .\flash_seiro_flag.ps1                       # flash one unit with release\SEIRO_FLAG_v1.0.0.hex
.EXAMPLE
  .\flash_seiro_flag.ps1 -Rotation 1 -Loop     # series: same orientation for every unit, next unit after Enter
.EXAMPLE
  .\flash_seiro_flag.ps1 -Port COM20 -Backup   # explicit port, read the old firmware to release\backups first
#>
[CmdletBinding()]
param(
  [string]$HexFile,
  [string]$Port,
  [ValidateRange(-1, 3)][int]$Rotation = -1,   # -1 = keep the firmware default / stored value
  [switch]$Backup,
  [switch]$SkipSelfTest,
  [switch]$Loop,
  [string]$LogCsv
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
if (-not $HexFile) { $HexFile = Join-Path $Root 'release\SEIRO_FLAG_v1.0.0.hex' }
if (-not $LogCsv)  { $LogCsv  = Join-Path $Root 'release\production_log.csv' }
$Tool    = Join-Path $PSScriptRoot 'seiro_tool.py'
$AvrDude = Join-Path $PSScriptRoot 'bin\avrdude.exe'
$AvrConf = Join-Path $PSScriptRoot 'bin\avrdude.conf'
if (-not (Test-Path $AvrDude)) {   # not in the public repo (GPL tool): use the one from Arduino IDE / arduino-cli
  $ad = Get-ChildItem "$env:LOCALAPPDATA\Arduino15\packages\arduino\tools\avrdude" -Directory -ErrorAction SilentlyContinue |
        Sort-Object Name -Descending | Select-Object -First 1
  if ($ad) { $AvrDude = Join-Path $ad.FullName 'bin\avrdude.exe'; $AvrConf = Join-Path $ad.FullName 'etc\avrdude.conf' }
}

# USB identities (keep in sync with boards.txt / seiro_tool.py)
$AppIds        = @('VID_1209&PID_0001')                                   # SEIRO FLAG firmware
$ForeignAppIds = @('VID_2341&PID_8037','VID_2341&PID_8036','VID_1B4F&PID_9206','VID_1B4F&PID_9204','VID_2A03&PID_8036','VID_2A03&PID_8037')
$BootIds       = @('VID_2341&PID_0036','VID_2341&PID_0037','VID_1B4F&PID_9205','VID_1B4F&PID_9203','VID_2A03&PID_0036','VID_2A03&PID_0037')

function Write-Step($t) { Write-Host "==> $t" -ForegroundColor Cyan }
function Fail($t) { Write-Host "FAIL: $t" -ForegroundColor Red; throw $t }

function Get-ComPorts {
  Get-CimInstance Win32_PnPEntity -Filter "Name LIKE '%(COM%'" | ForEach-Object {
    if ($_.Name -match '\((COM\d+)\)') {
      $com = $Matches[1]
      $id = ''
      if ($_.PNPDeviceID -match '(VID_[0-9A-F]{4}&PID_[0-9A-F]{4})') { $id = $Matches[1] }
      [pscustomobject]@{ Port = $com; Id = $id; Name = $_.Name }
    }
  }
}

function Wait-Port([string[]]$Ids, [int]$TimeoutSec, [string[]]$Exclude = @()) {
  $deadline = (Get-Date).AddSeconds($TimeoutSec)
  while ((Get-Date) -lt $deadline) {
    $p = Get-ComPorts | Where-Object { $Ids -contains $_.Id -and $Exclude -notcontains $_.Port } | Select-Object -First 1
    if ($p) { return $p }
    Start-Sleep -Milliseconds 200
  }
  return $null
}

function Send-Unlock([string]$ComPort) {
  # SimHub standard command "unloc": lifts the upload protection of SEIRO FLAG firmware.
  try {
    $sp = New-Object System.IO.Ports.SerialPort $ComPort, 115200
    $sp.DtrEnable = $true; $sp.RtsEnable = $true; $sp.ReadTimeout = 500
    $sp.Open(); Start-Sleep -Milliseconds 150
    $bytes = [byte[]](0xFF,0xFF,0xFF,0xFF,0xFF,0xFF) + [Text.Encoding]::ASCII.GetBytes('unloc')
    $sp.Write($bytes, 0, $bytes.Length)
    Start-Sleep -Milliseconds 200
    $sp.Close()
  } catch { Write-Warning "unlock on ${ComPort}: $($_.Exception.Message)" }
}

function Invoke-Touch1200([string]$ComPort) {
  $sp = New-Object System.IO.Ports.SerialPort $ComPort, 1200
  $sp.DtrEnable = $true
  $sp.Open(); Start-Sleep -Milliseconds 100
  $sp.DtrEnable = $false
  Start-Sleep -Milliseconds 100
  $sp.Close()
}

function Invoke-AvrDude([string]$ComPort, [string[]]$Ops) {
  $avrArgs = @('-C', $AvrConf, '-p', 'atmega32u4', '-c', 'avr109', '-P', $ComPort, '-b', '57600', '-D') + $Ops
  $ErrorActionPreference = 'Continue'      # avrdude reports progress on stderr
  & $AvrDude @avrArgs 2>&1 | ForEach-Object { "$_" } | Out-Host
  if ($LASTEXITCODE -ne 0) { Fail "avrdude exit code $LASTEXITCODE" }
}

function Flash-One {
  $started = Get-Date
  if (-not (Test-Path $HexFile)) { Fail "firmware not found: $HexFile" }
  if (Get-Process SimHubWPF -ErrorAction SilentlyContinue) { Fail 'SimHub is running - close it first (it keeps the COM port open).' }

  Write-Step 'Looking for the board'
  $all = Get-ComPorts
  if ($Port) { $dev = $all | Where-Object Port -eq $Port }
  else { $dev = $all | Where-Object { ($AppIds + $ForeignAppIds + $BootIds) -contains $_.Id } | Select-Object -First 1 }
  if (-not $dev) { Fail 'no Pro Micro / SEIRO FLAG found. Plug the unit in (or use -Port COMx).' }
  Write-Host "    $($dev.Port)  $($dev.Id)  $($dev.Name)"

  if ($BootIds -contains $dev.Id) {
    $boot = $dev
  } else {
    if ($AppIds -contains $dev.Id) { Write-Step 'Unlocking upload protection'; Send-Unlock $dev.Port }
    Write-Step "Entering the bootloader (1200-baud reset on $($dev.Port))"
    $before = (Get-ComPorts).Port
    Invoke-Touch1200 $dev.Port
    $boot = Wait-Port -Ids $BootIds -TimeoutSec 10
    if (-not $boot) {
      # unknown bootloader identity: take any new port
      $deadline = (Get-Date).AddSeconds(5)
      while (-not $boot -and (Get-Date) -lt $deadline) {
        $boot = Get-ComPorts | Where-Object { $before -notcontains $_.Port } | Select-Object -First 1
        Start-Sleep -Milliseconds 200
      }
    }
    if (-not $boot) { Fail 'bootloader port did not appear (replug the unit and run again within 8 s)' }
  }
  Write-Host "    bootloader on $($boot.Port) ($($boot.Id))"

  $ops = @()
  if ($Backup) {
    $bdir = Join-Path $Root 'release\backups'; New-Item -ItemType Directory -Force $bdir | Out-Null
    $stamp = "{0:yyyyMMdd_HHmmss}" -f (Get-Date)
    $bfile = Join-Path $bdir "flash_$stamp.hex"
    $efile = Join-Path $bdir "eeprom_$stamp.hex"
    $ops += @('-U', "flash:r:${bfile}:i", '-U', "eeprom:r:${efile}:i")
    Write-Host "    old firmware -> $bfile"
    Write-Host "    old EEPROM   -> $efile"
  }
  $ops += @('-U', "flash:w:${HexFile}:i")    # avrdude verifies after writing
  Write-Step 'Writing and verifying firmware'
  Invoke-AvrDude $boot.Port $ops

  Write-Step 'Waiting for SEIRO FLAG to start'
  $app = Wait-Port -Ids $AppIds -TimeoutSec 20
  if (-not $app) { Fail 'device did not re-enumerate as SEIRO FLAG' }
  Write-Host "    $($app.Port)  $($app.Name)"
  Start-Sleep -Seconds 4   # let the welcome animation (3.45 s) finish

  if ($Rotation -ge 0) {
    Write-Step "Storing rotation $($Rotation * 90) deg"
    & python -P $Tool --port $app.Port set rot $Rotation --save | Out-Host
    if ($LASTEXITCODE -ne 0) { Fail 'could not store rotation' }
  }

  $result = 'FLASHED'; $serial = ''
  if (-not $SkipSelfTest) {
    Write-Step 'Self-test'
    $json = Join-Path $env:TEMP 'seiro_selftest.json'
    & python -P $Tool --port $app.Port selftest --json $json | Out-Host
    $rc = $LASTEXITCODE
    if (Test-Path $json) { $r = Get-Content $json -Raw | ConvertFrom-Json; $serial = $r.serial }
    $result = if ($rc -eq 0) { 'PASS' } else { 'FAIL' }
  }

  $line = [pscustomobject]@{
    Date = (Get-Date -Format s); Serial = $serial; Port = $app.Port; Firmware = (Split-Path $HexFile -Leaf)
    HexSHA256 = (Get-FileHash $HexFile -Algorithm SHA256).Hash; Rotation = $Rotation; Result = $result
    Seconds = [int]((Get-Date) - $started).TotalSeconds
  }
  $line | Export-Csv -Path $LogCsv -Append -NoTypeInformation -Encoding UTF8
  $color = if ($result -eq 'FAIL') { 'Red' } else { 'Green' }
  Write-Host ("RESULT: {0}  serial {1}  ({2} s)" -f $result, $serial, $line.Seconds) -ForegroundColor $color
  if ($result -eq 'FAIL') { throw 'self-test failed' }
}

if (-not (Test-Path $AvrDude)) { throw "avrdude not found at $AvrDude" }
do {
  try { Flash-One } catch { Write-Host $_.Exception.Message -ForegroundColor Red; if (-not $Loop) { exit 1 } }
  if ($Loop) { Read-Host 'Unplug the unit, plug the next one and press Enter (Ctrl+C to stop)' | Out-Null }
} while ($Loop)
exit 0


