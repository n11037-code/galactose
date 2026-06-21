#!/usr/bin/env bash
# uninstall.sh -- removes galactose-wrapper build output and app data (Linux / macOS)
# MSYS2, system packages, and Ollama are left untouched unless explicitly requested.
set -euo pipefail

GREEN='\033[0;32m'; YELLOW='\033[1;33m'; CYAN='\033[0;36m'; GRAY='\033[0;90m'; RESET='\033[0m'
removed() { echo -e "  ${GREEN}[REMOVED]${RESET} $*"; }
skipped() { echo -e "  ${GRAY}[SKIP]   ${RESET} $*"; }
warn()    { echo -e "  ${YELLOW}WARNING: $*${RESET}"; }

ask_yn() {
    local answer
    read -r -p "$* [Y/n] " answer
    [[ -z "$answer" || "$answer" =~ ^[Yy] ]]
}

remove_if_exists() {
    local path="$1" label="$2"
    if [[ -e "$path" ]]; then
        rm -rf "$path"
        removed "$label"
    else
        skipped "$label (not found)"
    fi
}

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

echo ""
echo -e "${CYAN}=============================================${RESET}"
echo -e "${CYAN}  galactose-wrapper -- uninstall${RESET}"
echo -e "${CYAN}=============================================${RESET}"
echo ""
echo "  Removes: build output, app data."
echo "  Leaves:  system packages, Ollama (unless you request otherwise)."
echo ""

ask_yn "Proceed with uninstall?" || { echo "  Cancelled."; exit 0; }

# ── 1. Build output ───────────────────────────────────────────────────────────

echo ""
echo -e "${CYAN}=== Build output ===${RESET}"
echo ""

BUILD="$SCRIPT_DIR/build"
if [[ -d "$BUILD" ]]; then
    SIZE=$(du -sh "$BUILD" 2>/dev/null | cut -f1)
    if ask_yn "  Remove build/ ($SIZE of compiled output)?"; then
        remove_if_exists "$BUILD" "build/"
    else
        skipped "build/"
    fi
else
    skipped "build/ (not found)"
fi

# ── 2. App data (chat history) ────────────────────────────────────────────────

echo ""
echo -e "${CYAN}=== App data (chat history) ===${RESET}"
echo ""

if [[ "$OSTYPE" == darwin* ]]; then
    APP_DATA="$HOME/Library/Application Support/galactose/galactose-wrapper"
else
    APP_DATA="${XDG_DATA_HOME:-$HOME/.local/share}/galactose/galactose-wrapper"
fi

if [[ -d "$APP_DATA" ]]; then
    DB="$APP_DATA/galactose.db"
    echo -e "  Location: $APP_DATA"
    if [[ -f "$DB" ]]; then
        DB_SIZE=$(du -sh "$DB" 2>/dev/null | cut -f1)
        echo -e "  Database: galactose.db ($DB_SIZE -- all your conversations)"
    fi
    echo ""
    warn "This permanently deletes all saved conversations and projects."
    if ask_yn "  Delete app data?"; then
        remove_if_exists "$APP_DATA" "App data"
    else
        echo -e "  ${GRAY}[KEEP]    App data preserved at $APP_DATA${RESET}"
    fi
else
    skipped "App data (not found)"
fi

# ── 3. Ollama ─────────────────────────────────────────────────────────────────

echo ""
echo -e "${CYAN}=== Ollama ===${RESET}"
echo ""

if command -v ollama &>/dev/null; then
    echo -e "  ${GRAY}NOTE: Ollama may be used by other apps or workflows.${RESET}"
    if ask_yn "  Uninstall Ollama?"; then
        if [[ "$OSTYPE" == darwin* ]] && command -v brew &>/dev/null; then
            brew uninstall ollama
            removed "Ollama"
        else
            # Official installer puts ollama in /usr/local/bin or /usr/bin
            sudo rm -f /usr/local/bin/ollama /usr/bin/ollama
            sudo rm -rf /usr/local/lib/ollama
            # Systemd service (Linux)
            if command -v systemctl &>/dev/null; then
                sudo systemctl stop ollama 2>/dev/null || true
                sudo systemctl disable ollama 2>/dev/null || true
                sudo rm -f /etc/systemd/system/ollama.service
                sudo systemctl daemon-reload 2>/dev/null || true
            fi
            removed "Ollama"
        fi
    else
        skipped "Ollama (kept)"
    fi
else
    skipped "Ollama (not installed)"
fi

# ── done ──────────────────────────────────────────────────────────────────────

echo ""
echo -e "${GREEN}=============================================${RESET}"
echo -e "${GREEN}  Uninstall complete.${RESET}"
echo -e "${GREEN}=============================================${RESET}"
echo ""
