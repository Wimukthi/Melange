# Builds MelangeSetup-VERSION-x64.exe from the last build of the program (check.cmd app).  To release a version: raise
# MELANGE_VERSION in src\app\version.h, run check.cmd app and this, and put the installer on a GitHub release tagged
# vVERSION; GitHub adds the SHA-256 the updater checks.
param([string]$BuildDir = 'C:\QwenProjects\Melange-build')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
if ((Get-Content "$root\src\app\version.h" -Raw) -notmatch 'MELANGE_VERSION "([\d.]+)"') { throw 'version.h names no version' }
$version = $Matches[1]
$built = (Get-Item "$BuildDir\Melange.exe").VersionInfo.ProductVersion
if ($built -ne $version) { throw "Melange.exe is version $built, version.h says ${version}: run check.cmd app first" }
$iscc = @("$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe", "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $iscc) { throw 'Inno Setup 6 is not installed' }
& $iscc /Q "/DAppVersion=$version" "/DBuildDir=$BuildDir" "$PSScriptRoot\Melange.iss"
if ($LASTEXITCODE -ne 0) { throw "ISCC failed ($LASTEXITCODE)" }
Get-Item "$BuildDir\installer\MelangeSetup-$version-x64.exe" | Select-Object FullName, Length
