# Build, stage, zip and install ACNA CAPTURE for Windows x64.
# Usage: powershell -ExecutionPolicy Bypass -File scripts\package.ps1
#        powershell -ExecutionPolicy Bypass -File scripts\package.ps1 -SkipBuild

param(
    [switch]$SkipBuild,
    [switch]$SkipTests
)

$ErrorActionPreference = 'Stop'
$root      = Split-Path -Parent $PSScriptRoot
$build     = Join-Path $root 'build'
$dist      = Join-Path $root 'dist'
$stage     = Join-Path $build 'package'
$version   = '0.1.0'
$product   = 'ACNA CAPTURE'
$vst3Name  = 'ACNA CAPTURE.vst3'

function Step($text) { Write-Host "`n== $text ==" -ForegroundColor Cyan }

if (-not $SkipBuild) {
    Step 'Configure'
    cmake -S $root -B $build -G "Visual Studio 17 2022" -A x64
    if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed' }

    Step 'Build Release'
    cmake --build $build --config Release --parallel 8
    if ($LASTEXITCODE -ne 0) { throw 'Build failed' }

    if (-not $SkipTests) {
        Step 'Tests'
        ctest --test-dir $build -C Release --output-on-failure
        if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }
    }
}

$release   = Join-Path $build 'ACNACapture_artefacts\Release'
$standalone = Join-Path $release "Standalone\$product.exe"
$vst3      = Join-Path $release "VST3\$vst3Name"
if (-not (Test-Path $standalone)) { throw "Standalone not found: $standalone" }
if (-not (Test-Path $vst3))       { throw "VST3 bundle not found: $vst3" }

Step 'Stage package'
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force -Path $stage, (Join-Path $stage 'Documentation'), (Join-Path $stage 'VST3') | Out-Null
Copy-Item $standalone (Join-Path $stage "$product.exe")
Copy-Item -Recurse $vst3 (Join-Path $stage "VST3\$vst3Name")
Copy-Item (Join-Path $root 'README.md') (Join-Path $stage 'Documentation\README.md')
Get-ChildItem (Join-Path $root 'docs') -File |
    Where-Object { $_.Extension -in '.md', '.docx' } |
    Copy-Item -Destination (Join-Path $stage 'Documentation')

$install = @"
$product $version - Windows x64
================================

Standalone
  Run "ACNA CAPTURE.exe" from this folder. No installation is required.

VST3 plug-in
  Copy the "VST3\$vst3Name" folder to:
    C:\Program Files\Common Files\VST3\
  Then rescan plug-ins in your DAW.

Recommended
  Use the installer (ACNA_CAPTURE_${version}_Setup.exe). It writes the VST3
  to the shared VST3 folder, creates shortcuts and registers an uninstaller.

Documentation
  See the Documentation folder for the user manual, README and validation notes.

(c) 2026 ACNA Audio. The installer is unsigned; Windows SmartScreen may warn.
"@
$install | Set-Content -LiteralPath (Join-Path $stage 'INSTALL.txt') -Encoding UTF8

Step 'Portable ZIP'
New-Item -ItemType Directory -Force -Path $dist | Out-Null
$zip = Join-Path $dist "ACNA_CAPTURE_${version}_Windows_x64.zip"
if (Test-Path $zip) { Remove-Item -Force $zip }
Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip -CompressionLevel Optimal
Write-Host "  $zip"

Step 'Installer'
$makensis = (Get-Command makensis -ErrorAction SilentlyContinue).Source
if (-not $makensis) {
    $candidate = "${env:ProgramFiles(x86)}\NSIS\makensis.exe"
    if (Test-Path $candidate) { $makensis = $candidate }
}
if (-not $makensis) { throw 'NSIS (makensis.exe) not found. Install NSIS or use the portable ZIP.' }
Push-Location (Join-Path $root 'installer')
try {
    & $makensis 'installer.nsi'
    if ($LASTEXITCODE -ne 0) { throw 'NSIS build failed' }
} finally {
    Pop-Location
}

Step 'Checksums'
Get-ChildItem $dist -File | Where-Object { $_.Extension -in '.exe', '.zip' } |
    ForEach-Object { "{0}  {1}" -f (Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLower(), $_.Name } |
    Set-Content -LiteralPath (Join-Path $dist 'SHA256SUMS.txt') -Encoding ASCII

Step 'Done'
Get-ChildItem $dist -File | Select-Object Name, @{n = 'MB'; e = { [math]::Round($_.Length / 1MB, 2) } } |
    Format-Table -AutoSize
