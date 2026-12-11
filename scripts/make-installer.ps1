[CmdletBinding()]
param(
    [switch]$SkipBuild,
    [string]$BuildFolder = 'build-ninja'
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$workspaceRoot = Split-Path -Parent $projectRoot

if (-not $SkipBuild) {
    & (Join-Path $PSScriptRoot 'build.ps1') -Configuration Release -BuildFolder $BuildFolder
}

$artefacts = Join-Path $projectRoot "$BuildFolder\Zoetrope_artefacts\Release"
foreach ($needed in 'VST3\Zoetrope.vst3', 'Standalone\Zoetrope.exe') {
    if (-not (Test-Path -LiteralPath (Join-Path $artefacts $needed))) { throw "$needed was not found in $artefacts. Run without -SkipBuild." }
}

$version = (Select-String -Path (Join-Path $projectRoot 'CMakeLists.txt') -Pattern 'project\(Zoetrope VERSION ([0-9.]+)').Matches[0].Groups[1].Value
if (-not $version) { throw 'The version was not found in CMakeLists.txt.' }

$candidates = @(
    (Get-Command iscc -ErrorAction SilentlyContinue | ForEach-Object Source),
    (Join-Path $workspaceRoot '.tools\innosetup7\ISCC.exe'),
    'C:\Program Files (x86)\Inno Setup 6\ISCC.exe',
    (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 7\ISCC.exe'),
    (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe')
) | Where-Object { $_ -and (Test-Path -LiteralPath $_) }
$iscc = $candidates | Select-Object -First 1
if (-not $iscc) { throw 'Inno Setup was not found. Install it from https://jrsoftware.org/isdl.php (6.6 or later).' }

& $iscc /Q "/DAppVersion=$version" "/DArtefacts=$artefacts" (Join-Path $projectRoot 'installer\Zoetrope.iss')
if ($LASTEXITCODE -ne 0) { throw 'Inno Setup failed.' }
Write-Host "Installer: $projectRoot\dist\Zoetrope-$version-Setup.exe"
