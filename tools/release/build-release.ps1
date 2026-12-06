<#
Kanguru Fridge Buddy - official (signed) release build on Windows.

What it does:
  1. Loads the ESP-IDF environment.
  2. Copies the signing key into firmware\ for the duration of the build only.
  3. Builds firmware\build-release with sdkconfig.defaults + sdkconfig.release.
  4. Creates the single-file image for USB install (merge-bin).
  5. Deletes the key from firmware\ again, even if the build fails.
  6. Copies the two release files with versioned names to OutDir\v<version>\
     and writes SHA256SUMS.txt next to them.

The key never goes into the repository. See docs/release.md.

Usage:
  powershell -ExecutionPolicy Bypass -File tools\release\build-release.ps1 -Key C:\path\kfb_signing_key.pem
  (or set the KFB_SIGNING_KEY environment variable instead of -Key)

Options:
  -OutDir     where the versioned files go (default: firmware\dist)
  -IdfProfile ESP-IDF PowerShell profile (default: newest C:\Espressif\tools\Microsoft.v*.PowerShell_profile.ps1)
  -Clean      delete firmware\build-release first (full rebuild)
#>
param(
    [string]$Key = $env:KFB_SIGNING_KEY,
    [string]$OutDir = "",
    [string]$IdfProfile = "",
    [switch]$Clean
)

$ErrorActionPreference = "Stop"

function Fail([string]$msg) {
    Write-Host ""
    Write-Host "HATA: $msg" -ForegroundColor Red
    exit 1
}

function Step([string]$msg) {
    Write-Host ""
    Write-Host "==> $msg" -ForegroundColor Cyan
}

$Repo = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$Fw = Join-Path $Repo "firmware"
$KeyInFw = Join-Path $Fw "kfb_signing_key.pem"
$Build = Join-Path $Fw "build-release"

if (-not (Test-Path (Join-Path $Fw "sdkconfig.release"))) {
    Fail "firmware\sdkconfig.release not found. Is this script inside the project? ($Repo)"
}

# --- version from firmware\CMakeLists.txt -----------------------------------
$cm = Get-Content (Join-Path $Fw "CMakeLists.txt") -Raw
if ($cm -notmatch 'set\(PROJECT_VER\s+"([^"]+)"\)') {
    Fail "PROJECT_VER not found in firmware\CMakeLists.txt"
}
$Version = $Matches[1]

# --- signing key -------------------------------------------------------------
if ([string]::IsNullOrWhiteSpace($Key)) {
    Fail "No signing key given. Use -Key <path> or set KFB_SIGNING_KEY."
}
if (-not (Test-Path $Key -PathType Leaf)) {
    Fail "Signing key not found: $Key"
}
$Key = (Resolve-Path $Key).Path
if ($Key.StartsWith($Repo, [System.StringComparison]::OrdinalIgnoreCase)) {
    Fail "The signing key must be kept OUTSIDE the project folder: $Key"
}

# --- output folder -----------------------------------------------------------
if ([string]::IsNullOrWhiteSpace($OutDir)) {
    $OutDir = Join-Path $Fw "dist"
}
$Dest = Join-Path $OutDir "v$Version"

# --- ESP-IDF -----------------------------------------------------------------
if ([string]::IsNullOrWhiteSpace($IdfProfile)) {
    $cand = Get-ChildItem "C:\Espressif\tools\Microsoft.v*.PowerShell_profile.ps1" -ErrorAction SilentlyContinue |
        Sort-Object Name -Descending | Select-Object -First 1
    if ($null -eq $cand) {
        Fail "ESP-IDF profile not found under C:\Espressif\tools. Give it with -IdfProfile <path>."
    }
    $IdfProfile = $cand.FullName
}

Write-Host "Kanguru Fridge Buddy imzali surum derlemesi" -ForegroundColor Green
Write-Host "  Surum   : $Version"
Write-Host "  Proje   : $Repo"
Write-Host "  ESP-IDF : $IdfProfile"
Write-Host "  Cikti   : $Dest"

Step "ESP-IDF ortami yukleniyor"
$here = Get-Location
. $IdfProfile
Set-Location $here
if (-not (Get-Command idf.py -ErrorAction SilentlyContinue)) {
    Fail "idf.py not available after loading the ESP-IDF profile."
}

Push-Location $Fw
$buildError = $null
try {
    # A build folder made for another copy of the project (e.g. the folder was
    # moved) makes idf.py stop; such a folder is useless, so start it again.
    $cache = Join-Path $Build "CMakeCache.txt"
    if (-not $Clean -and (Test-Path $cache)) {
        $line = Select-String -Path $cache -Pattern '^CMAKE_HOME_DIRECTORY:INTERNAL=(.*)$' | Select-Object -First 1
        if ($null -ne $line) {
            $was = $line.Matches[0].Groups[1].Value.Replace('/', '\').TrimEnd('\')
            if ($was -ne $Fw.TrimEnd('\')) {
                Write-Host "build-release baska bir klasor icin olusturulmus ($was); yeniden olusturulacak." -ForegroundColor Yellow
                $Clean = $true
            }
        }
    }
    if ($Clean -and (Test-Path $Build)) {
        Step "build-release siliniyor (temiz derleme)"
        Remove-Item $Build -Recurse -Force
    }

    Step "Anahtar gecici olarak kopyalaniyor"
    Copy-Item $Key $KeyInFw -Force

    Step "Imzali derleme (idf.py build)"
    idf.py -B build-release -D SDKCONFIG=build-release/sdkconfig -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.release" build
    if ($LASTEXITCODE -ne 0) { throw "build failed (exit $LASTEXITCODE)" }

    Step "Tek parca USB dosyasi (merge-bin)"
    idf.py -B build-release merge-bin -o kanguru-fridge-buddy-full.bin
    if ($LASTEXITCODE -ne 0) { throw "merge-bin failed (exit $LASTEXITCODE)" }
}
catch {
    $buildError = $_
}
finally {
    if (Test-Path $KeyInFw) {
        Remove-Item $KeyInFw -Force
    }
    Pop-Location
}

if (Test-Path $KeyInFw) {
    Fail "Could not delete $KeyInFw - delete it by hand before using git!"
}
Write-Host ""
Write-Host "Anahtar firmware klasorunden silindi." -ForegroundColor Green
if ($null -ne $buildError) {
    Fail "$buildError"
}

# --- collect the files -------------------------------------------------------
$ota = Join-Path $Build "kanguru_fridge_buddy.bin"
$full = Join-Path $Build "kanguru-fridge-buddy-full.bin"
if (-not (Test-Path $full)) { $full = Join-Path $Fw "kanguru-fridge-buddy-full.bin" }
if (-not (Test-Path $ota)) { Fail "OTA image not found: $ota" }
if (-not (Test-Path $full)) { Fail "Full image not found (looked in build-release and firmware)" }

New-Item -ItemType Directory -Force -Path $Dest | Out-Null
$otaOut = Join-Path $Dest "kanguru-fridge-buddy-$Version-ota.bin"
$fullOut = Join-Path $Dest "kanguru-fridge-buddy-$Version-full.bin"
Copy-Item $ota $otaOut -Force
Copy-Item $full $fullOut -Force

$sums = foreach ($f in @($fullOut, $otaOut)) {
    $h = (Get-FileHash $f -Algorithm SHA256).Hash.ToLower()
    "$h  $(Split-Path $f -Leaf)"
}
$sums | Set-Content (Join-Path $Dest "SHA256SUMS.txt") -Encoding ASCII

Write-Host ""
Write-Host "TAMAM - surum $Version hazir:" -ForegroundColor Green
Write-Host "  $otaOut   (panel > Guncelleme)"
Write-Host "  $fullOut  (USB ile temiz kurulum, adres 0x0)"
Write-Host ""
Write-Host "SHA-256:"
$sums | ForEach-Object { Write-Host "  $_" }
