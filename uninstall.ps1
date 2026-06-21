#Requires -Version 5.1
<#
.SYNOPSIS
    Removes galactose-wrapper — shortcuts, build output, and app data.
    Does NOT touch MSYS2, its packages, or Ollama (shared tools you may use elsewhere).
#>

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

# ── helpers ───────────────────────────────────────────────────────────────────

function Ask-YN([string]$Question) {
    $r = (Read-Host "$Question [Y/n]").Trim()
    return ($r -eq '' -or $r -match '^[Yy]')
}

function Remove-IfExists([string]$Path, [string]$Label) {
    if (Test-Path $Path) {
        Remove-Item -Recurse -Force $Path
        Write-Host "  [REMOVED] $Label" -ForegroundColor Green
    } else {
        Write-Host "  [SKIP]    $Label (not found)" -ForegroundColor DarkGray
    }
}

$projectRoot = if ($PSScriptRoot) { $PSScriptRoot } else { "$PWD" }

# ── header ────────────────────────────────────────────────────────────────────

Write-Host ""
Write-Host "=============================================" -ForegroundColor Cyan
Write-Host "  galactose-wrapper -- uninstall" -ForegroundColor Cyan
Write-Host "=============================================" -ForegroundColor Cyan
Write-Host ""
Write-Host "  This will remove shortcuts, build files, and optionally app data."
Write-Host "  MSYS2, its packages, and Ollama are left untouched."
Write-Host ""

if (-not (Ask-YN "Proceed with uninstall?")) {
    Write-Host "  Cancelled." -ForegroundColor Yellow
    exit 0
}

# ── 1. Shortcuts ──────────────────────────────────────────────────────────────

Write-Host ""
Write-Host "=== Shortcuts ===" -ForegroundColor Cyan
Write-Host ""

$desktop   = Join-Path ([Environment]::GetFolderPath('Desktop'))  'Galactose Wrapper.lnk'
$startMenu = Join-Path ([Environment]::GetFolderPath('Programs')) 'Galactose Wrapper.lnk'

Remove-IfExists $desktop   "Desktop shortcut"
Remove-IfExists $startMenu "Start Menu entry"

# ── 2. Build output ───────────────────────────────────────────────────────────

Write-Host ""
Write-Host "=== Build output ===" -ForegroundColor Cyan
Write-Host ""

$buildDir = Join-Path $projectRoot 'build'

if (Test-Path $buildDir) {
    $sizeMB = [math]::Round(
        (Get-ChildItem $buildDir -Recurse -ErrorAction SilentlyContinue |
         Measure-Object -Property Length -Sum).Sum / 1MB, 1)
    if (Ask-YN "  Remove build\ ($sizeMB MB of compiled output and DLLs)?") {
        Remove-IfExists $buildDir "build\"
    } else {
        Write-Host "  [SKIP]    build\" -ForegroundColor DarkGray
    }
} else {
    Write-Host "  [SKIP]    build\ (not found)" -ForegroundColor DarkGray
}

# ── 3. App data (chat history) ────────────────────────────────────────────────

Write-Host ""
Write-Host "=== App data (chat history) ===" -ForegroundColor Cyan
Write-Host ""

$appData = Join-Path $env:APPDATA 'galactose\galactose-wrapper'

if (Test-Path $appData) {
    $dbPath = Join-Path $appData 'galactose.db'
    Write-Host "  Location: $appData" -ForegroundColor DarkGray
    if (Test-Path $dbPath) {
        $dbKB = [math]::Round((Get-Item $dbPath).Length / 1KB, 1)
        Write-Host "  Database: galactose.db ($dbKB KB -- all your conversations)" -ForegroundColor DarkGray
    }
    Write-Host ""
    Write-Host "  WARNING: This permanently deletes all saved conversations and projects." -ForegroundColor Yellow
    if (Ask-YN "  Delete app data?") {
        Remove-IfExists $appData "App data ($appData)"
    } else {
        Write-Host "  [KEEP]    App data preserved at $appData" -ForegroundColor DarkGray
    }
} else {
    Write-Host "  [SKIP]    App data (not found)" -ForegroundColor DarkGray
}

# ── 4. Ollama ─────────────────────────────────────────────────────────────────

Write-Host ""
Write-Host "=== Ollama ===" -ForegroundColor Cyan
Write-Host ""

if (Get-Command ollama -ErrorAction SilentlyContinue) {
    Write-Host "  NOTE: Ollama may be used by other apps or workflows." -ForegroundColor DarkGray
    if (Ask-YN "  Uninstall Ollama via winget?") {
        if (Get-Command winget -ErrorAction SilentlyContinue) {
            winget uninstall --id Ollama.Ollama
            Write-Host "  [REMOVED] Ollama" -ForegroundColor Green
        } else {
            Write-Host "  [SKIP]    winget not available. Uninstall Ollama via Add/Remove Programs." -ForegroundColor Yellow
        }
    } else {
        Write-Host "  [KEEP]    Ollama" -ForegroundColor DarkGray
    }
} else {
    Write-Host "  [SKIP]    Ollama (not installed)" -ForegroundColor DarkGray
}

# ── done ──────────────────────────────────────────────────────────────────────

Write-Host ""
Write-Host "=============================================" -ForegroundColor Green
Write-Host "  Uninstall complete." -ForegroundColor Green
Write-Host "=============================================" -ForegroundColor Green
Write-Host ""
