# EWBS 0.5.3 only; for an already installed 0.5.1 compatible Euphoria companion.
param(
 [Parameter(Mandatory=$true)][string]$GameDir,
 [switch]$BuildOnly
)
$ErrorActionPreference='Stop'
if(Get-Process -Name DoorKickers2,DoorKickers2_sandbox -ErrorAction SilentlyContinue){throw 'Close Door Kickers 2 first.'}
$ewbs=Join-Path $PSScriptRoot 'ewbs'
$target=Join-Path $env:LOCALAPPDATA 'KillHouseGames\DoorKickers2\mods_upload\ewbs'
if(-not (Test-Path (Join-Path $GameDir 'DoorKickers2.pdb'))){throw 'Missing game PDB in GameDir.'}
if(-not $BuildOnly -and -not (Test-Path (Join-Path $target 'native\ewbs.dll'))){throw 'Existing EWBS install not found. Use Install-DeathAnimation.ps1 for first install.'}
& (Join-Path $ewbs 'tools\verify-native.ps1') -GameDir $GameDir
& (Join-Path $ewbs 'tools\build.ps1') -Config Release
if($BuildOnly){
 & (Join-Path $ewbs 'tools\symtest.exe') $GameDir (Join-Path $ewbs 'build\ewbs.dll') | Write-Host
 if($LASTEXITCODE -ne 0){throw 'EWBS symbol dry-run failed.'}
 Write-Host 'Build and symbol verification complete. Nothing installed.'
 exit 0
}
$backup=Join-Path $env:LOCALAPPDATA ("KillHouseGames\DoorKickers2\EWBS_backups\smooth-"+(Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory -Force $backup | Out-Null
Copy-Item -LiteralPath $target -Destination (Join-Path $backup 'ewbs') -Recurse
& (Join-Path $ewbs 'tools\install.ps1') -GameDir $GameDir
Write-Host "Updated EWBS only. Existing Euphoria companion unchanged. Backup: $backup"
