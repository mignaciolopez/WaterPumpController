<#
.SYNOPSIS
  Installs a firmware on the device over WiFi and waits for the result.

.EXAMPLE
  .\tools\ota.ps1 -Device 192.168.1.50
  .\tools\ota.ps1 -Device 192.168.1.50 -File .\.pio\build\esp32u-devkit\firmware.bin

  The device switches the pump off for 5 minutes, installs the file, restarts and tests the new firmware
  for about 2 minutes. If the test fails it goes back to the previous firmware.
#>
param(
    [Parameter(Mandatory)] [string] $Device,
    [string] $File = (Join-Path $PSScriptRoot '..\.pio\build\esp32u-devkit\firmware.bin'),
    [string] $User = 'admin',        # an update needs a login
    [string] $Password = 'admin'
)

$ErrorActionPreference = 'Stop'
$base = "http://$Device/api/v1"
$File = (Resolve-Path $File).Path

$login = Invoke-RestMethod -Method Post -Uri "$base/login" -ContentType 'application/json' -Body (@{ user = $User; password = $Password } | ConvertTo-Json)
$auth = @{ Authorization = "Bearer $($login.token)" }

$before = Invoke-RestMethod "$base/info"
Write-Host "Running now: $($before.firmware.version) ($($before.firmware.partition))"
Write-Host "Sending $File ($([math]::Round((Get-Item $File).Length / 1KB)) KB)..."

Invoke-RestMethod -Method Post -Uri "$base/firmware" -Headers $auth -ContentType 'application/octet-stream' -InFile $File -TimeoutSec 300 | Out-Null
Write-Host 'Installed. Waiting for the device to restart and test the new firmware...'

Start-Sleep -Seconds 5
$deadline = (Get-Date).AddMinutes(6)
$info = $null
while ((Get-Date) -lt $deadline) {
    Start-Sleep -Seconds 3
    try { $info = Invoke-RestMethod "$base/info" -TimeoutSec 5 } catch { Write-Host '  (not answering)'; continue }
    if ($info.firmware.state -eq 'testing') { Write-Host "  testing $($info.firmware.version): $($info.update.testSecondsLeft) s left"; continue }
    break
}

if (-not $info) { throw 'The device did not come back.' }
Write-Host "Now running: $($info.firmware.version) ($($info.firmware.partition))"
if ($info.update.last -eq 'rolledBack') { Write-Host "ROLLED BACK: $($info.update.reason)" -ForegroundColor Red; exit 1 }
Write-Host 'Update kept.' -ForegroundColor Green
