[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',
    [string]$BuildFolder = 'build-ninja'
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$workspaceRoot = Split-Path -Parent $projectRoot
$buildPath = Join-Path $projectRoot $BuildFolder
$portableCmake = Join-Path $workspaceRoot '.tools\cmake-3.31.8-windows-x86_64\bin\cmake.exe'
$cmakeCommand = Get-Command cmake -ErrorAction SilentlyContinue
$cmake = if ($cmakeCommand) { $cmakeCommand.Source } elseif (Test-Path -LiteralPath $portableCmake) { $portableCmake } else { $null }
if (-not $cmake) { throw 'CMake was not found. Install CMake 3.24+ and add it to PATH.' }

$vswhere = 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere)) { throw 'Visual Studio 2022 Build Tools were not found.' }
$visualStudio = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $visualStudio) { throw 'The Visual Studio C++ workload was not found.' }
$vcvars = Join-Path $visualStudio 'VC\Auxiliary\Build\vcvars64.bat'
$ninja = Join-Path $visualStudio 'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
if (-not (Test-Path -LiteralPath $ninja)) { throw 'Ninja was not found in the Visual Studio installation.' }

$configure = 'call "{0}" && "{1}" -S "{2}" -B "{3}" -G Ninja -DCMAKE_BUILD_TYPE={4} -DCMAKE_MAKE_PROGRAM="{5}"' -f $vcvars, $cmake, $projectRoot, $buildPath, $Configuration, $ninja
$compile = 'call "{0}" && "{1}" --build "{2}" --parallel' -f $vcvars, $cmake, $buildPath
& cmd.exe /d /s /c $configure
if ($LASTEXITCODE -ne 0) { throw 'CMake configuration failed.' }
& cmd.exe /d /s /c $compile
if ($LASTEXITCODE -ne 0) { throw 'Compilation failed.' }
& (Join-Path (Split-Path -Parent $cmake) 'ctest.exe') --test-dir $buildPath --output-on-failure
if ($LASTEXITCODE -ne 0) { throw 'Native tests failed.' }

Write-Host "Artifacts: $buildPath\Zoetrope_artefacts\$Configuration"
