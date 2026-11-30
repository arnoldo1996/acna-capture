#requires -Version 5.1
<#
.SYNOPSIS
    Fetches the pinned JUCE source used by ACNA CAPTURE.

.DESCRIPTION
    Downloads JUCE 8.0.9 as a release archive instead of cloning the full
    repository. Safe to run repeatedly; an existing checkout is left alone.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File scripts/bootstrap.ps1
#>
[CmdletBinding()]
param(
    [string]$Version = "8.0.9",
    [switch]$Force
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$external = Join-Path $root "external"
$juce = Join-Path $external "JUCE"
$archive = Join-Path $external "juce-$Version.zip"
$expanded = Join-Path $external "JUCE-$Version"

if ((Test-Path (Join-Path $juce "CMakeLists.txt")) -and -not $Force) {
    Write-Host "JUCE is already present at $juce"
    exit 0
}

if ($Force -and (Test-Path $juce)) {
    Remove-Item -Recurse -Force $juce
}

New-Item -ItemType Directory -Force $external | Out-Null

$url = "https://github.com/juce-framework/JUCE/archive/refs/tags/$Version.zip"
Write-Host "Downloading JUCE $Version..."
curl.exe -L --fail --retry 3 --retry-delay 2 -o $archive $url
if ($LASTEXITCODE -ne 0) {
    throw "Failed to download JUCE $Version"
}

Write-Host "Expanding..."
Expand-Archive -Path $archive -DestinationPath $external -Force
if (Test-Path $juce) {
    Remove-Item -Recurse -Force $juce
}
Rename-Item $expanded $juce
Remove-Item $archive

Write-Host "JUCE ready at $juce"
