#Requires -Version 5.1
<#
.SYNOPSIS
    Checks build dependencies for galactose-wrapper, optionally installs them,
    builds the project, and creates Desktop / Start Menu shortcuts.
#>

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

# ── helpers ───────────────────────────────────────────────────────────────────

function Ask-YN([string]$Question) {
    $r = (Read-Host "$Question [Y/n]").Trim()
    return ($r -eq '' -or $r -match '^[Yy]')
}

function Write-Ok([string]$msg)      { Write-Host "  [OK]      $msg" -ForegroundColor Green  }
function Write-Missing([string]$msg) { Write-Host "  [MISSING] $msg" -ForegroundColor Yellow }
function Write-Info([string]$msg)    { Write-Host "            $msg" -ForegroundColor DarkGray }
function Write-Sep([string]$title)   { Write-Host ""; Write-Host "=== $title ===" -ForegroundColor Cyan; Write-Host "" }

function Find-Msys2Root {
    @(
        'C:\msys64',
        'C:\msys2',
        "$env:LOCALAPPDATA\msys64",
        "$env:ProgramFiles\MSYS2"
    ) | Where-Object { Test-Path "$_\usr\bin\bash.exe" } | Select-Object -First 1
}

function Has-Winget {
    return $null -ne (Get-Command winget -ErrorAction SilentlyContinue)
}

function Invoke-Pacman([string]$Msys2Root, [string]$Packages) {
    $env:MSYSTEM = 'UCRT64'
    & "$Msys2Root\usr\bin\bash.exe" -lc "pacman -S --noconfirm $Packages"
}

function Create-Shortcut([string]$TargetExe, [string]$LinkPath, [string]$Desc) {
    $ws = New-Object -ComObject WScript.Shell
    $lnk = $ws.CreateShortcut($LinkPath)
    $lnk.TargetPath      = $TargetExe
    $lnk.WorkingDirectory = Split-Path $TargetExe
    $lnk.Description     = $Desc
    $lnk.IconLocation    = "$TargetExe,0"
    $lnk.Save()
}

# ── header ────────────────────────────────────────────────────────────────────

Write-Host ""
Write-Host "=============================================" -ForegroundColor Cyan
Write-Host "  galactose-wrapper -- dependency check + build" -ForegroundColor Cyan
Write-Host "=============================================" -ForegroundColor Cyan

# ── 1. MSYS2 ──────────────────────────────────────────────────────────────────

Write-Sep "1/4  MSYS2"

$msys2 = Find-Msys2Root

if (-not $msys2) {
    Write-Missing "MSYS2"
    Write-Host ""
    if (Has-Winget) {
        if (Ask-YN "  Install MSYS2 via winget?") {
            winget install --id MSYS2.MSYS2 --silent --accept-package-agreements --accept-source-agreements
            $msys2 = Find-Msys2Root
            if (-not $msys2) { $msys2 = 'C:\msys64' }

            Write-Info "Initialising package database (first run -- takes ~1 minute)..."
            $env:MSYSTEM = 'UCRT64'
            & "$msys2\usr\bin\bash.exe" -lc 'pacman -Syu --noconfirm'
            & "$msys2\usr\bin\bash.exe" -lc 'pacman -Su  --noconfirm'
        } else {
            Write-Host "  Install MSYS2 from https://www.msys2.org/ then re-run." -ForegroundColor Yellow
            exit 1
        }
    } else {
        Write-Host "  MSYS2 not found and winget is unavailable." -ForegroundColor Red
        Write-Host "  Install MSYS2 from https://www.msys2.org/ then re-run." -ForegroundColor Yellow
        exit 1
    }
} else {
    Write-Ok "MSYS2 at $msys2"
}

$ucrt = "$msys2\ucrt64"

# ── 2. MSYS2 UCRT64 packages ──────────────────────────────────────────────────

Write-Sep "2/4  Build tools (MSYS2 UCRT64)"

$packages = @(
    [PSCustomObject]@{ Name = 'GCC (C++ compiler)'; Bin = "$ucrt\bin\g++.exe";    Pkg = 'mingw-w64-ucrt-x86_64-gcc'      }
    [PSCustomObject]@{ Name = 'CMake';              Bin = "$ucrt\bin\cmake.exe";   Pkg = 'mingw-w64-ucrt-x86_64-cmake'    }
    [PSCustomObject]@{ Name = 'Ninja';              Bin = "$ucrt\bin\ninja.exe";   Pkg = 'mingw-w64-ucrt-x86_64-ninja'    }
    [PSCustomObject]@{ Name = 'Qt6';                Bin = "$ucrt\bin\qmake6.exe";  Pkg = 'mingw-w64-ucrt-x86_64-qt6-base' }
)

$toInstall = @()
foreach ($p in $packages) {
    if (Test-Path $p.Bin) { Write-Ok $p.Name }
    else                  { Write-Missing $p.Name; $toInstall += $p.Pkg }
}

if ($toInstall.Count -gt 0) {
    $pkgList = $toInstall -join ' '
    Write-Host ""
    if (Ask-YN "  Install missing packages via pacman? ($pkgList)") {
        Invoke-Pacman $msys2 $pkgList
    } else {
        Write-Host "  Cannot build without these. Exiting." -ForegroundColor Red
        exit 1
    }
}

# ── 3. Ollama (runtime) ───────────────────────────────────────────────────────

Write-Sep "3/4  Ollama (runtime)"

if (Get-Command ollama -ErrorAction SilentlyContinue) {
    Write-Ok "Ollama"
} else {
    Write-Missing "Ollama  (the app won't connect without it)"
    Write-Host ""
    if (Has-Winget) {
        if (Ask-YN "  Install Ollama via winget?") {
            winget install --id Ollama.Ollama --accept-package-agreements --accept-source-agreements
            Write-Info "Done. Pull a model later with: ollama pull llama3.2"
        } else {
            Write-Info "Skipping. Install later: winget install Ollama.Ollama"
        }
    } else {
        Write-Info "winget not available. Download Ollama from https://ollama.com/"
    }
}

# ── 4. Build ──────────────────────────────────────────────────────────────────

Write-Sep "4/4  Build"

$projectRoot = if ($PSScriptRoot) { $PSScriptRoot } else { "$PWD" }
$exe         = Join-Path $projectRoot 'build\galactose-wrapper.exe'

$savedPath  = $env:PATH
$env:PATH   = "$ucrt\bin;$msys2\usr\bin;$env:PATH"

try {
    Push-Location $projectRoot

    Write-Info "Configuring..."
    & "$ucrt\bin\cmake.exe" -B build -G Ninja `
        -DCMAKE_BUILD_TYPE=Release `
        -DCMAKE_PREFIX_PATH=$ucrt
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed (exit $LASTEXITCODE)." }

    Write-Host ""
    Write-Info "Compiling..."
    & "$ucrt\bin\cmake.exe" --build build
    if ($LASTEXITCODE -ne 0) { throw "CMake build failed (exit $LASTEXITCODE)." }

} catch {
    Write-Host ""
    Write-Host "  [FAILED] $_" -ForegroundColor Red
    exit 1
} finally {
    $env:PATH = $savedPath
    Pop-Location
}

Write-Host ""
Write-Ok "Built: $exe"

# ── windeployqt6 ──────────────────────────────────────────────────────────────

Write-Host ""
Write-Host "  windeployqt6 copies the Qt DLLs next to the .exe so it runs" -ForegroundColor DarkGray
Write-Host "  outside of MSYS2 (double-click, shortcuts, etc.)." -ForegroundColor DarkGray
if (Ask-YN "  Run windeployqt6 now?") {
    $env:PATH = "$ucrt\bin;$env:PATH"
    & "$ucrt\bin\windeployqt6.exe" $exe
    $env:PATH = $savedPath
    Write-Ok "Qt DLLs deployed."
}

# ── shortcuts ─────────────────────────────────────────────────────────────────

Write-Host ""
$desc = "Galactose Wrapper -- Ollama Qt6 GUI"

if (Ask-YN "  Create a Desktop shortcut?") {
    $lnk = Join-Path ([Environment]::GetFolderPath('Desktop')) 'Galactose Wrapper.lnk'
    Create-Shortcut $exe $lnk $desc
    Write-Ok "Desktop shortcut: $lnk"
}

if (Ask-YN "  Add to Start Menu (Programs)?") {
    $startMenu = Join-Path ([Environment]::GetFolderPath('Programs')) 'Galactose Wrapper.lnk'
    Create-Shortcut $exe $startMenu $desc
    Write-Ok "Start Menu entry: $startMenu"
}

# ── done ──────────────────────────────────────────────────────────────────────

Write-Host ""
Write-Host "=============================================" -ForegroundColor Green
Write-Host "  Done." -ForegroundColor Green
Write-Host "  Launch: .\build\galactose-wrapper.exe" -ForegroundColor Green
Write-Host "=============================================" -ForegroundColor Green
Write-Host ""
