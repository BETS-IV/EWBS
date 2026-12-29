# Run in Windows PowerShell: .\tools\build-verify-install.ps1 -GameDir 'F:\Steam\steamapps\common\DoorKickers2'
param([string]$GameDir = 'F:\Steam\steamapps\common\DoorKickers2')
$ErrorActionPreference = 'Stop'
if (Get-Process -Name DoorKickers2,DoorKickers2_sandbox -ErrorAction SilentlyContinue) {
    throw 'Close Door Kickers 2 (including sandbox) first.'
}
& (Join-Path $PSScriptRoot 'verify-native.ps1') -GameDir $GameDir
& (Join-Path $PSScriptRoot 'build.ps1') -Config Release
# install.ps1 runs the real PDB/plugin init dry run and stops on failure.
& (Join-Path $PSScriptRoot 'install.ps1') -GameDir $GameDir
Write-Host 'Enable EWBS in Mods, restart the game, and follow README.md (probe first).'
