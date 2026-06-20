# Galactose Wrapper

A cross-platform (Windows / Linux / macOS) Qt6 desktop GUI for [Ollama](https://ollama.com). Galactose can be used to run local AI models with a clean, persistent chat interface and live hardware monitoring.

## Development note

Galactose was developed with significant assistance from AI tools
(Anthropic's Claude / Claude Code), used for design, code generation,
and iteration. All UI design choices were made by the author
---

## Features

### Chat
- Lists installed models from `GET /api/tags`
- Streaming chat via `POST /api/chat` (`stream=true`), tokens rendered live; completed responses are rendered as **GitHub-flavoured Markdown** (bold, italic, code blocks, headers, lists)
- Full multi-turn conversation history sent on each request
- **Interrupt button** — stops a streaming response mid-generation
- File attachment via drag-and-drop or the **+** button (injects file text into the prompt, up to 128 KB per file); warns if the injected content would exceed `num_ctx`
- Per-conversation **model configuration**: temperature, context size (`num_ctx`), top-p, and system prompt
- **[copy]** link on each assistant response — one click copies the raw markdown text to the clipboard

### Conversations & Projects
- All conversations and messages persisted to a local **SQLite** database (`QSqlDatabase`)
- **Chat history** sidebar — click any conversation to reload it; delete it with the **×** button
- **Projects** — group related conversations together; create, rename membership, or delete a project with the **×** button on the project header (member chats return to history on deletion)
- Conversations can be moved between projects or unassigned at any time

### Sidebar & Status
- Collapsible left sidebar (☰ toggle button)
- Connection status dot (green/orange/red) for the Ollama host

### Session stats
- Token counts (prompt in / eval out) and generation speed (tok/s) shown in the top bar, updated after each response

### Hardware info panel
- Collapsible right panel showing live system metrics:

| Section | Fields |
|---|---|
| System | Hostname, OS name |
| CPU | Name, architecture, thread count, **utilisation % graph** |
| GPU | Name, VRAM total, **GPU utilisation % graph**, **VRAM usage % graph** |
| Memory | Total, used, free, **RAM usage % graph** |

Graphs scroll left in real time (1-second samples, 60-second window). Metric sources per platform:

| Metric | Windows                                               | Linux                                                                                                 | macOS                                    |
|--------|-------------------------------------------------------|-------------------------------------------------------------------------------------------------------|------------------------------------------|
| CPU %  | `GetSystemTimes` delta                                | `/proc/stat` delta                                                                                    | `host_statistics` (`HOST_CPU_LOAD_INFO`) |
| GPU %  | PDH `\GPU Engine(*engtype_3D)\Utilization Percentage` | NVML (`libnvidia-ml`) for NVIDIA; `/sys/class/drm/card*/device/gpu_busy_percent` fallback (AMD/Intel) | N/A                                      |
| VRAM   | DXGI `IDXGIAdapter3::QueryVideoMemoryInfo`            | NVML for NVIDIA; `/sys/class/drm/card*/device/mem_info_vram_*` fallback (AMD/Intel)                   | N/A                                      |
| RAM    | `GlobalMemoryStatusEx`                                | `/proc/meminfo`                                                                                       | `hw.memsize` (sysctl)                    |

---

## Architecture

```
main.cpp                    Entry point

ui/
  mainwindow.{h,cpp}        Top-level window; wires all widgets and signals together
  sidebar.{h,cpp}           Chat history list + projects tree
  chatview.{h,cpp}          Scrolling transcript with streaming throbber + markdown render
  inputbar.{h,cpp}          Text input, attach button, ENTER + interrupt buttons
  settingsdialog.{h,cpp}    Ollama host URL dialog
  infopanel.{h,cpp}         Right-side hardware info panel
  usagegraph.{h,cpp}        Reusable scrolling usage graph widget (QPainter / QFrame)

network/
  ollamaclient.{h,cpp}      HTTP client — /api/tags and /api/chat streaming.
                             No UI dependencies; reusable and testable in isolation.

data/
  store.{h,cpp}             SQLite persistence (conversations, messages, projects)
```

The UI never touches HTTP directly. `OllamaClient` communicates only via Qt signals:
`modelsReady`, `tokenReceived`, `responseComplete`, `errorOccurred`, `statsReceived`.

The `Store` is the single point of contact for all database reads and writes;
no widget talks to SQLite directly.

---

## Prerequisites

- CMake ≥ 3.16
- C++17 compiler (GCC, Clang, or MSVC)
- Qt 6 (`Widgets`, `Network`, `Sql` modules)
- Ollama running locally — `ollama serve` — with at least one model pulled,
  e.g. `ollama pull llama3.2`

---

## Build

### Linux

```bash
sudo apt install qt6-base-dev cmake g++      # Debian / Ubuntu
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/galactose-wrapper
```

### macOS

```bash
brew install qt cmake
cmake -B build -DCMAKE_PREFIX_PATH=$(brew --prefix qt) -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
open build/galactose-wrapper.app
```

### Windows — MSYS2 / MinGW

```bash
pacman -S mingw-w64-ucrt-x86_64-qt6-base \
          mingw-w64-ucrt-x86_64-cmake \
          mingw-w64-ucrt-x86_64-gcc
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Then bundle Qt DLLs so the executable runs standalone:
```bash
windeployqt6 build/galactose-wrapper.exe
```

### Windows — Official Qt installer + MSVC

1. Install Qt 6.x (online installer) with the MSVC 2022 64-bit component.
2. Install CMake and Visual Studio Build Tools.
3. From an *x64 Native Tools Command Prompt*:
   ```bat
   cmake -B build -DCMAKE_PREFIX_PATH=C:/Qt/6.x.x/msvc2022_64
   cmake --build build --config Release
   windeployqt build\Release\galactose-wrapper.exe
   ```

> **Windows note:** the hardware panel uses **PDH** (Performance Data Helper) for
> GPU utilisation and **DXGI 1.4** for VRAM — both are part of the standard
> Windows SDK and require no additional installs. CMake links `pdh.lib` and
> `dxgi.lib` automatically on Windows builds.

---

## Connecting to Ollama on another machine

The default host is `http://127.0.0.1:11434`. To use a remote Ollama server:

1. On the Ollama host, set `OLLAMA_HOST=0.0.0.0` so it listens on the LAN.
2. In the app, open **Settings** (⚙ button) and enter the remote URL,
   e.g. `http://192.168.1.50:11434`.

---

## Data storage

The SQLite database is stored in the platform-appropriate app-data directory:

| Platform | Path                                                                     |
|----------|--------------------------------------------------------------------------|
| Windows  | `%APPDATA%\galactose\galactose-wrapper\galactose.db`                     |
| Linux    | `~/.local/share/galactose/galactose-wrapper/galactose.db`                |
| macOS    | `~/Library/Application Support/galactose/galactose-wrapper/galactose.db` |

- GPU utilisation on macOS (IOKit)
- Per-project system prompt and model defaults
