[CmdletBinding()]
param([switch]$SystemWide)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$sourceVst = Join-Path $projectRoot 'build-ninja\Zoetrope_artefacts\Release\VST3\Zoetrope.vst3'
$vstRoot = if ($SystemWide) { 'C:\Program Files\Common Files\VST3' } else { Join-Path $env:LOCALAPPDATA 'Programs\Common\VST3' }
$targetVst = Join-Path $vstRoot 'Zoetrope.vst3'

if (-not (Test-Path -LiteralPath $sourceVst)) { throw "Built VST3 not found at $sourceVst. Run scripts/build.ps1 first." }
New-Item -ItemType Directory -Path $vstRoot -Force | Out-Null
if (Test-Path -LiteralPath $targetVst) { Remove-Item -LiteralPath $targetVst -Recurse -Force }
Copy-Item -LiteralPath $sourceVst -Destination $targetVst -Recurse
Write-Host "Installed VST3: $targetVst"
