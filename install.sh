#!/usr/bin/env bash
# install.sh — dependency check + build for galactose-wrapper (Linux / macOS)
set -euo pipefail

# ── helpers ──────────────────────────────────────────────────────────────────

GREEN='\033[0;32m'; YELLOW='\033[1;33m'; CYAN='\033[0;36m'; RESET='\033[0m'
ok()      { echo -e "  ${GREEN}[OK]     ${RESET} $*"; }
missing() { echo -e "  ${YELLOW}[MISSING]${RESET} $*"; }
info()    { echo -e "           $*"; }

ask_yn() {
    local answer
    read -r -p "$* [Y/n] " answer
    [[ -z "$answer" || "$answer" =~ ^[Yy] ]]
}

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# ── detect platform ───────────────────────────────────────────────────────────

OS="unknown"
PKG="unknown"

if [[ "$OSTYPE" == darwin* ]]; then
    OS="macos"
elif [[ -f /etc/os-release ]]; then
    OS="linux"
    # shellcheck source=/dev/null
    source /etc/os-release
    if   command -v apt-get &>/dev/null; then PKG="apt"
    elif command -v dnf     &>/dev/null; then PKG="dnf"
    elif command -v pacman  &>/dev/null; then PKG="pacman"
    elif command -v zypper  &>/dev/null; then PKG="zypper"
    else
        echo "Unknown package manager — cannot auto-install. Check manually."
        PKG="none"
    fi
fi

echo ""
echo -e "${CYAN}══════════════════════════════════════════════════${RESET}"
echo -e "${CYAN}  galactose-wrapper  —  dependency check + build  ${RESET}"
echo -e "${CYAN}══════════════════════════════════════════════════${RESET}"
echo ""

# ── macOS ─────────────────────────────────────────────────────────────────────

if [[ "$OS" == "macos" ]]; then
    echo "Platform: macOS (Homebrew)"
    echo ""

    echo "Checking: Homebrew"
    if ! command -v brew &>/dev/null; then
        missing "Homebrew"
        echo ""
        echo "  Homebrew is required. Install it first:"
        echo '  /bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)"'
        exit 1
    fi
    ok "Homebrew"
    echo ""

    echo "Checking: build tools"
    to_install=()

    if command -v cmake &>/dev/null; then ok "CMake"; else missing "CMake"; to_install+=("cmake"); fi

    QT_PREFIX="$(brew --prefix qt 2>/dev/null || true)"
    if [[ -n "$QT_PREFIX" && -f "$QT_PREFIX/bin/qmake6" ]]; then
        ok "Qt6"
    else
        missing "Qt6"
        to_install+=("qt")
    fi

    if command -v ninja &>/dev/null; then ok "Ninja"; else missing "Ninja"; to_install+=("ninja"); fi

    if [[ ${#to_install[@]} -gt 0 ]]; then
        pkgs="${to_install[*]}"
        echo ""
        if ask_yn "  Install missing packages via brew? ($pkgs)"; then
            brew install $pkgs
            QT_PREFIX="$(brew --prefix qt)"
        else
            echo "  Cannot build without these. Exiting."
            exit 1
        fi
    fi

    CMAKE_EXTRA="-DCMAKE_PREFIX_PATH=$(brew --prefix qt)"
fi

# ── Linux ─────────────────────────────────────────────────────────────────────

if [[ "$OS" == "linux" ]]; then
    echo "Platform: Linux ($PKG)"
    echo ""

    echo "Checking: build tools"
    to_install=()

    check_cmd() {
        local label="$1" cmd="$2" pkg="$3"
        if command -v "$cmd" &>/dev/null; then ok "$label"
        else missing "$label"; to_install+=("$pkg"); fi
    }

    case "$PKG" in
        apt)
            check_cmd "CMake"        "cmake"   "cmake"
            check_cmd "G++"          "g++"     "g++"
            check_cmd "Ninja"        "ninja"   "ninja-build"
            check_cmd "Qt6"          "qmake6"  "qt6-base-dev"
            ;;
        dnf)
            check_cmd "CMake"        "cmake"   "cmake"
            check_cmd "G++"          "g++"     "gcc-c++"
            check_cmd "Ninja"        "ninja"   "ninja-build"
            check_cmd "Qt6"          "qmake6"  "qt6-qtbase-devel"
            ;;
        pacman)
            check_cmd "CMake"        "cmake"   "cmake"
            check_cmd "G++"          "g++"     "gcc"
            check_cmd "Ninja"        "ninja"   "ninja"
            check_cmd "Qt6"          "qmake6"  "qt6-base"
            ;;
        zypper)
            check_cmd "CMake"        "cmake"   "cmake"
            check_cmd "G++"          "g++"     "gcc-c++"
            check_cmd "Ninja"        "ninja"   "ninja"
            check_cmd "Qt6"          "qmake6"  "qt6-base-devel"
            ;;
        none)
            for cmd in cmake g++ ninja qmake6; do
                command -v "$cmd" &>/dev/null && ok "$cmd" || missing "$cmd"
            done
            ;;
    esac

    if [[ ${#to_install[@]} -gt 0 ]]; then
        pkgs="${to_install[*]}"
        echo ""
        if ask_yn "  Install missing packages? ($pkgs)"; then
            case "$PKG" in
                apt)    sudo apt-get install -y $pkgs ;;
                dnf)    sudo dnf install -y $pkgs ;;
                pacman) sudo pacman -S --noconfirm $pkgs ;;
                zypper) sudo zypper install -y $pkgs ;;
            esac
        else
            echo "  Cannot build without these. Exiting."
            exit 1
        fi
    fi

    CMAKE_EXTRA=""
fi

echo ""

# ── Ollama (runtime) ──────────────────────────────────────────────────────────

echo "Checking: Ollama (runtime — needed to use the app)"
if command -v ollama &>/dev/null; then
    ok "Ollama ($(ollama --version 2>/dev/null | head -1 || echo 'installed'))"
else
    missing "Ollama"
    if ask_yn "  Install Ollama now?"; then
        curl -fsSL https://ollama.com/install.sh | sh
        info "After install, pull a model: ollama pull llama3.2"
    else
        info "Skipping. Install later: curl -fsSL https://ollama.com/install.sh | sh"
    fi
fi
echo ""

# ── build ─────────────────────────────────────────────────────────────────────

echo -e "${CYAN}══════════════════════${RESET}"
echo -e "${CYAN}  Building (Release)   ${RESET}"
echo -e "${CYAN}══════════════════════${RESET}"
echo ""

cd "$SCRIPT_DIR"

# shellcheck disable=SC2086
cmake -B build -DCMAKE_BUILD_TYPE=Release $CMAKE_EXTRA

JOBS=$(nproc 2>/dev/null || sysctl -n hw.logicalcpu 2>/dev/null || echo 4)
cmake --build build -j"$JOBS"

echo ""
echo -e "${GREEN}[SUCCESS]${RESET} Built: $SCRIPT_DIR/build/galactose-wrapper"
echo ""
echo "Launch with:"
echo "  ./build/galactose-wrapper"
echo ""
