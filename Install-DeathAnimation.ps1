# Build, verify, and optionally install EWBS 0.5.3 and the companion Euphoria DLL.
# Example: .\Install-DeathAnimation.ps1 -GameDir 'G:\...\DoorKickers2' -RagdollModDir 'G:\...\ragdoll'
param(
 [Parameter(Mandatory=$true)][string]$GameDir,
 [string]$RagdollModDir,
 [switch]$BuildOnly
)
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
$ewbs=Join-Path $root 'ewbs'
$euphoria=Join-Path $root 'euphoria'
if(Get-Process -Name DoorKickers2,DoorKickers2_sandbox -ErrorAction SilentlyContinue){throw 'Close Door Kickers 2 first.'}
if(-not (Test-Path (Join-Path $GameDir 'DoorKickers2.pdb'))){throw 'Missing game PDB in GameDir.'}
if(-not $BuildOnly){
 if(-not $RagdollModDir){throw 'Specify -RagdollModDir (folder containing existing Euphoria mod.xml and native DLL), or use -BuildOnly.'}
 $ragDLL=Join-Path $RagdollModDir 'native\dk2_euphoria.dll'
 if(-not (Test-Path $ragDLL) -or -not (Test-Path (Join-Path $RagdollModDir 'mod.xml'))){throw 'Expected an existing Euphoria folder with native\dk2_euphoria.dll and mod.xml; no files changed.'}
 if((Get-Content (Join-Path $RagdollModDir 'mod.xml') -Raw) -notmatch 'Euphoria Ragdolls'){throw 'RagdollModDir is not an Euphoria Ragdolls mod folder.'}
}
& (Join-Path $ewbs 'tools\verify-native.ps1') -GameDir $GameDir
& (Join-Path $ewbs 'tools\build.ps1') -Config Release
$vswhere="${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs=& $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if(-not $vs){throw 'MSVC x64 Build Tools not found.'}
$vcvars=Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
$build=Join-Path $euphoria 'build'
$headers=Join-Path $ewbs 'dk2ml'
cmd /c "`"$vcvars`" >nul && cmake -S `"$euphoria`" -B `"$build`" -G Ninja -DCMAKE_BUILD_TYPE=Release -DDK2ML_INCLUDE=`"$headers`" && cmake --build `"$build`""
if($LASTEXITCODE -ne 0){throw 'Companion Euphoria build failed; nothing installed.'}
$bridgeDLL=Join-Path $build 'dk2_euphoria.dll'
$ewbsDLL=Join-Path $ewbs 'build\ewbs.dll'
$symtest=Join-Path $ewbs 'tools\symtest.exe'
foreach($dll in @($ewbsDLL,$bridgeDLL)){
 if(-not (Test-Path $dll)){throw "Expected DLL missing: $dll"}
 & $symtest $GameDir $dll | Write-Host
 if($LASTEXITCODE -ne 0){throw "Symbol dry-run failed for $dll; no installation."}
}
if($BuildOnly){Write-Host "Built and verified: $ewbsDLL and $bridgeDLL. Nothing installed.";exit 0}
# Back up both installed native mods before replacing anything. Keep backups outside the mods directory.
$backup=Join-Path $env:LOCALAPPDATA ("KillHouseGames\DoorKickers2\EWBS_backups\"+(Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory -Force $backup | Out-Null
Copy-Item -LiteralPath $ragDLL -Destination (Join-Path $backup 'dk2_euphoria.dll')
$target=Join-Path $env:LOCALAPPDATA 'KillHouseGames\DoorKickers2\mods_upload\ewbs'
if(Test-Path $target){Copy-Item -LiteralPath $target -Destination (Join-Path $backup 'ewbs') -Recurse}
# Install EWBS first; if copy fails, companion is not changed.
& (Join-Path $ewbs 'tools\install.ps1') -GameDir $GameDir
Copy-Item -LiteralPath $bridgeDLL -Destination $ragDLL -Force
Write-Host "Installed both. Backup: $backup"
Write-Host 'Enable EWBS and the existing Euphoria mod only (do not load a second copy of Euphoria). Test F8 first.'
