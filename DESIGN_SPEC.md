# ollama-qt — v1 MVP Design Spec

A cross-platform (Windows 10 / Linux) Qt6 desktop GUI for **local Ollama**.
This document defines the v1 MVP scope. Build **only** what's described here;
anything under "Out of scope (v2+)" must not be built into v1.

---

## 1. Purpose & character

A power-user, local-first client for Ollama. The design deliberately favours
**transparency and direct access** (visible model controls, live token/throughput
readout, adjustable context size) over minimalism. It is a tool you operate, closer
to an IDE/database client than a consumer chat app. Keep frequently-used dials
visible; tuck rarely-touched config (host/port) behind a settings dialog.

Target hardware reality: runs against a local Ollama, often on a modest GPU
(e.g. 6 GB VRAM). Context size must be user-visible and conservative by default.

---

## 2. Scope

### In scope (v1)
- Collapsible left sidebar: **New chat**, **chat history** (flat list), projects
  section header present but inert (placeholder only — see v2).
- Top bar: model dropdown, model-config dropdown/popover, session token + tok/s
  readout, settings (host/port) button.
- Conversation transcript: user/assistant turns, "generating" throbber, scrollbar.
- Auto-growing multi-line input; Enter sends, Shift+Enter newline.
- File attach via `+` button **and** whole-window drag-and-drop; attached files
  shown as removable chips above the input. v1 handles **plain-text files only**
  (read contents, inject into the outgoing user message). See §7.4.
- Streaming chat against Ollama with live token rendering.
- SQLite persistence of conversations and messages (survives restart).
- Configurable Ollama host (default `http://127.0.0.1:11434`).
- Graceful handling of connection failure and HTTP 429/503.

### Out of scope (v2+) — DO NOT build in v1
- **Projects** as a functional feature (grouping conversations). Render the
  "PROJECTS" section header in the sidebar but leave it empty/non-interactive.
- **Multi-provider support** (Claude/OpenAI/Codex APIs). v1 is Ollama-only.
  Architect cleanly (see §4) so a provider interface can be added later, but do
  not add other providers now.
- **RAG / embeddings**, PDF/binary file extraction, document Q&A.
- Chat **search** in the sidebar.
- Authentication, multi-user, reverse-proxy concerns.

---

## 3. Tech stack
- **Qt 6** (Widgets + Network modules). Qt Widgets, not QML.
- **C++17**.
- **CMake** (>= 3.16), `CMAKE_AUTOMOC ON`.
- JSON via Qt's built-in `QJsonDocument`/`QJsonObject` (no third-party JSON lib).
- Persistence via `QtSql` + the SQLite driver (`QSQLITE`).
- No other third-party dependencies.

---

## 4. Architecture

Maintain a strict separation between networking/logic and UI. The UI must talk to
the backend **only via signals/slots**, never by making HTTP calls directly.

```
src/
  ollamaclient.{h,cpp}   Network + NDJSON streaming. No Qt Widgets deps.
  store.{h,cpp}          SQLite persistence (conversations, messages).
  mainwindow.{h,cpp}     Top-level window: sidebar + chat area assembly.
  sidebar.{h,cpp}        Collapsible left pane (new chat, history, projects header).
  chatview.{h,cpp}       Transcript widget (renders turns + throbber).
  inputbar.{h,cpp}       Auto-growing input + attach + send.
  settingsdialog.{h,cpp} Host/port config dialog.
  main.cpp               Entry point.
```

`OllamaClient` already exists from the starter (model listing + streaming chat +
temp/num_ctx). Extend it; keep its public surface provider-agnostic so a future
`AiClient` interface (`listModels`, `sendChat`, `cancel`, signals) can be extracted
without touching the UI. **Do not extract that interface in v1** — just keep the
shape clean.

---

## 5. Existing starter code

The repo already contains a working base:
- `OllamaClient`: `listModels()` (`GET /api/tags`), `sendChat()` streaming
  (`POST /api/chat`, `stream=true`), `cancel()`, and signals `modelsReady`,
  `tokenReceived`, `responseComplete`, `errorOccurred`.
- `MainWindow`: single-window layout with model dropdown, temp/num_ctx spinboxes,
  a read-only transcript, and an input line.

v1 evolves this base. Reuse `OllamaClient`'s streaming logic as-is; refactor the
monolithic `MainWindow` into the components in §4.

---

## 6. Layout (maps to the mockup)

Horizontal split: **sidebar | main area** via `QSplitter` (Qt::Horizontal).

```
+----------+-----------------------------------------------+
| NEW CHAT | [9][model v]              [10] [config v] [⚙] |   <- top bar
| -------- |                                               |
| chat     |  user: ...                                    |
| history  |                                               |   <- transcript
|  (list)  |  assistant: ... (•••  generating)             |
| -------- |                                               |
| PROJECTS |                                               |
|  (empty) |                                               |
|          |  [chip: main.py x]                            |   <- attached chips
|          |  +------------------------------------+       |
| status   |  | message... (auto-grows)     [ENTER]|       |   <- input
|  ●conn ⚙ |  +------------------------------------+       |
|          |  [+]  drag & drop files anywhere              |
+----------+-----------------------------------------------+
```

Legend → component mapping:
- **1** qt6 main window (`MainWindow`, `QMainWindow`).
- **2** model selection dropdown (`QComboBox`, populated from `/api/tags`).
- **3** model configuration popover/dropdown: temperature, num_ctx, top_p,
  system prompt. A `QToolButton` opening a small panel/`QMenu` with a widget, or a
  lightweight dialog. (See §7.2 for fields.)
- **6** → repurposed as the **settings (⚙)** button opening the host/port dialog
  (§7.5). (Note: the latest mockup labelled this "AI api config" for multi-provider
  — that is v2. In v1 it is Ollama host/port only.)
- **9** sidebar collapse/expand toggle (`QToolButton` in the top-left of the main
  area). Toggles sidebar visibility/width. Sidebar is a **persistent collapsible
  pane, not a modal pop-over.**
- **10** session token + tok/s readout (see §7.3).
- **7** transcript scrollbar (provided by the transcript's scroll area).
- **8** "generating" throbber shown on the in-progress assistant turn.

---

## 7. Component behaviour

### 7.1 Sidebar (`sidebar.{h,cpp}`)
- **New chat** button at top: starts a fresh conversation (clears transcript,
  creates a new conversation row in SQLite on first message).
- **Chat history**: flat, reverse-chronological list of past conversations
  (`QListWidget`/`QListView`). Clicking one loads its messages into the transcript.
  Conversation title = first user message, truncated (auto-generated; no rename in v1).
- **Projects**: render the section header only. No items, no interaction. (v2.)
- **Bottom row**: connection status indicator (●  Connected / Disconnected based on
  whether the last `/api/tags` call succeeded) and the settings (⚙) entry point.
- **Collapse**: toggled by control (9). When collapsed, the pane hides (or animates
  width to 0). Remember collapsed state for the session.

### 7.2 Model config (control 3)
Fields, with defaults:
- `temperature` (double, 0.0–2.0, default 0.7)
- `num_ctx` (int, 512–131072, step 512, **default 4096** — keep conservative)
- `top_p` (double, 0.0–1.0, default 0.9)
- `system prompt` (multi-line text, default empty)

These map to the Ollama request `options` object (`temperature`, `num_ctx`,
`top_p`); the system prompt is sent as a leading `{"role":"system","content":...}`
message. Config is per-conversation: persist it with the conversation and restore
on load. Changing it affects subsequent turns.

### 7.3 Session token / throughput readout (control 10)
- After each assistant turn, read from the final (`"done": true`) stream chunk:
  `prompt_eval_count`, `eval_count`, `eval_duration` (ns).
- Maintain running session totals: input tokens, output tokens.
- Compute last-reply throughput: `eval_count / (eval_duration / 1e9)` tok/s.
- Display e.g.: `Session: 12.3k in / 4.1k out · 38.5 tok/s`.
- **Unit formatting:** `< 1000` raw; `< 1_000_000` → `X.Xk`; else `X.XXm`.
- Note: with prompt caching, `prompt_eval_count` may be small/absent on a turn —
  that's expected; it counts newly-evaluated prompt tokens, not full context size.
- Implement as an `OllamaClient` signal, e.g.
  `statsReceived(int promptTokens, int evalTokens, qint64 evalDurationNs)`,
  emitted when the done chunk is parsed.

### 7.4 Input bar (`inputbar.{h,cpp}`)
- **Auto-grow**: `QTextEdit` that grows with content from 1 line up to a cap
  (~6–8 lines), then scrolls internally. Drive height from the document size.
- **Send**: Enter sends; Shift+Enter inserts a newline. A send button (ENTER)
  to the right also sends. Disable send while a response is streaming.
- **Attach `+`**: opens `QFileDialog`. Attached files appear as removable chips
  above the input (filename + size + ×). Same handler as drag-drop.
- **v1 file handling**: plain-text files only. On send, read each attached file's
  text and inject it into the outgoing user message (e.g. prefixed with a
  `--- file: name ---` fence). Skip/ignore non-text files with a small notice.
  No embeddings, no PDF extraction (v2).

### 7.5 Drag-and-drop
- Accept drops on the **entire main window** (like Claude's "drag files anywhere"),
  not just the input. `setAcceptDrops(true)`; handle `dragEnterEvent` (accept if
  the mime data has file URLs) and `dropEvent` (collect local paths → attach).
- Show a highlight overlay across the drop surface while a drag is in progress so
  it's visually obvious the whole area is a target.

### 7.6 Transcript (`chatview.{h,cpp}`)
- Render alternating user / assistant turns, visually distinct.
- Stream assistant tokens into the current turn live (append on `tokenReceived`).
- Show throbber (8) on the in-progress assistant turn; remove on `responseComplete`.
- Auto-scroll to bottom as tokens arrive (unless the user has scrolled up).
- Markdown rendering of assistant text is **optional/nice-to-have** in v1; plain
  text is acceptable. Code blocks readable is a plus.

---

## 8. Data model (SQLite)

Minimal v1 schema. A `projects` table may be included for forward-compatibility but
must remain unused by the UI.

```sql
CREATE TABLE conversations (
    id          INTEGER PRIMARY KEY,
    title       TEXT,
    model       TEXT,
    settings    TEXT,        -- JSON: temperature, num_ctx, top_p, system_prompt
    created_at  TEXT,        -- ISO-8601
    updated_at  TEXT
);

CREATE TABLE messages (
    id              INTEGER PRIMARY KEY,
    conversation_id INTEGER REFERENCES conversations(id),
    role            TEXT,    -- 'user' | 'assistant' | 'system'
    content         TEXT,
    created_at      TEXT
);
```

- A conversation row is created on the first user message of a new chat.
- Each user and assistant turn is persisted.
- DB file location: platform config dir (`%APPDATA%` on Windows,
  `~/.config` / `QStandardPaths::AppDataLocation` on Linux). Wrap path resolution in
  one function.

---

## 9. Ollama API integration

- Base host configurable; default `http://127.0.0.1:11434`.
- `GET /api/tags` → populate model dropdown; success also drives the connection
  status indicator.
- `POST /api/chat` with `stream: true`, body:
  ```json
  {
    "model": "<selected>",
    "messages": [ {"role": "...", "content": "..."} ],
    "stream": true,
    "options": { "temperature": 0.7, "num_ctx": 4096, "top_p": 0.9 }
  }
  ```
  Full conversation history is sent each turn. Parse newline-delimited JSON: each
  line has `message.content` (a delta) and a `done` flag; the done chunk carries the
  token/timing stats (§7.3).
- Optional niceties (only if cheap): `POST /api/show` for a model's context length
  to suggest a sane `num_ctx`; `GET /api/ps` to show loaded models. Not required.

---

## 10. Settings dialog (`settingsdialog.{h,cpp}`)
- Single field in v1: Ollama host URL (default `http://127.0.0.1:11434`).
- Persist across restarts (`QSettings` is fine).
- On change, update `OllamaClient` host and re-run `listModels()`.

---

## 11. Error handling
- Connection failure (Ollama not running): show "Disconnected" status and a clear
  inline message; do not crash. Offer the hint to start Ollama / pull a model.
- HTTP 429 / 503 (server busy / concurrency exceeded): show a transient "server
  busy" state; re-enable send. Do not treat as fatal.
- Empty model list: inline notice ("No models — is Ollama running? `ollama pull
  llama3.2`").
- Parser robustness: ignore malformed/empty stream lines (use non-throwing JSON
  parse and skip on failure).

---

## 12. Build & handoff notes
- `git init` and commit the starter before making changes; commit per feature.
- Build features incrementally, one per pass, in this order:
  1. Refactor `MainWindow` into the §4 components (no behaviour change).
  2. SQLite persistence + chat history sidebar (load/save conversations).
  3. Auto-growing multi-line input + Enter/Shift+Enter.
  4. File attach (`+` and whole-window drag-drop, text-only injection).
  5. Model-config popover (temp/num_ctx/top_p/system prompt, per-conversation).
  6. Session token + tok/s readout (`statsReceived` signal + status display).
  7. Settings dialog (host/port) + connection status indicator.
- Keep the `OllamaClient` / UI separation intact throughout.
- Watch for the "compiles but silently wrong" failure mode: verify streaming
  renders incrementally, history persists across restart, and token counts match
  what `ollama` reports.

---

## 13. Acceptance criteria (v1 done when…)
- Can select a model, send a multi-line message, and watch the reply stream in.
- Conversations persist; reopening the app shows past chats in the sidebar and they
  reload correctly.
- Sidebar collapses/expands; New chat starts a fresh conversation.
- Files can be attached via `+` or by dropping anywhere on the window; text file
  contents reach the model; chips are removable.
- Session token count and last-reply tok/s update after each turn.
- Host is configurable; connection status reflects reality.
- App degrades gracefully when Ollama is down or busy.
