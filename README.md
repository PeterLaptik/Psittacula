
# Psittacula

A lightweight terminal-based AI coding agent (and GUI wrapper) that was written to run with local **llama.cpp** (it works with some
OpenAI-compatible gateways as well).

Psittacula streams answers in real time, shows model reasoning, and gives the model a multi-tool
environment: it can read, search, create and modify files, run shell commands and fetch web pages —
**only inside a sandbox directory you control**.

```
_______________________________________________________
      / __\ ___\//_ _/_ _// | /__\//  ///   / |
     / /_// /  // //  // //||//  //  ///   //||
    / ___/__ \// //  // //_||/  //  ///   //_||
   / /  ____\// //  // /___ |\_//__///__ /___ |
 __\/__/____//_//__//_//___||_/\___/____\/___||__
```
---

## Features

- **Local-first**: designed against the llama.cpp server (`/v1/chat/completions`, `/health`,
  `/slots`, reasoning chunks, per-token timings), tolerant of other OpenAI-compatible gateways.
- **Streaming SSE output** with a live spinner, token/context usage bar.
- **Reasoning display**: `reasoning_content` / `reasoning` / `thinking` chunks are rendered
  and can be hidden (`/reasoning false`).
- **Agent tools** (21): file create/read/modify/search/list/remove/copy/move, directory
  create/delete, binary files via base64, web fetch, shell commands, plus a persistent
  project memory: rules, decisions and tasks, and an agent **skills** library (`load_skill`, `read_skill_resource`).
- **Sandbox**: all file tools and command working directories are confined to the *project
  directory*; escapes are rejected with a `permission_denied` tool error the model can understand.
- **Confirmation gate**: shell commands always ask (y/n); non-GET web requests ask as well. In the
  GUI the confirmation is a non-modal panel.
- **Undo / redo** for file and directory tools (`/undo`, `/redo`).
- **Context management**: autosaved dialogue (`logs/dialogue_*.txt`), dump / restore, context
  clearing and **LLM summarization compression** (`/compress`) with tool-result purging.
- **UTF-8 support**: console code pages, ANSI output and child-process output are converted so that
  a request body is always well-formed JSON (Cyrillic consoles, CP866 tool output, etc.).
- **Cross-platform TUI**: raw-mode terminal UI for Windows and POSIX (arrows, PageUp/PageDown,
  resize handling, `/`-command and `@`-file autocomplete).

---
## Installing

### Windows
Use archived binaries from [releases](https://github.com/PeterLaptik/Psittacula/releases)

### FreeBSD
Use port archive from [releases](https://github.com/PeterLaptik/Psittacula/releases)

## Building

Requirements:

- CMake **≥ 3.25**
- C++17 compiler (MSVC 2022, MinGW-w64, GCC, Clang)
- Dependencies: **libcurl**, **zlib**, **RapidJSON** + threads
- Optional (GUI client, `psittacula-gui`): **wxWidgets** (components: `core`, `base`, `aui`, `html`)
  and **md4c** (Markdown -> HTML rendering for the dialogue tabs)

With [vcpkg](https://vcpkg.io) as an example:

```sh
vcpkg install curl zlib rapidjson wxwidgets md4c
```

Configure and build (out-of-source build is recommended):

```sh
cmake -S . -B Build/devel -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake
cmake --build Build/devel --config Release
```

Resulting binary: `Build/Release/bin/psittacula-X.X.X` (name carries the version from `version.txt`).
On Windows the runtime needs `libcurl.dll` / `zlib1.dll` next to the executable or in `PATH`
(`-d` variants for the Debug).

### GUI client (`psittacula-gui`)

An experimental wxWidgets-based GUI front-end is built alongside the console app by default.
It requires wxWidgets to be available to `find_package(wxWidgets CONFIG REQUIRED)` (e.g. via vcpkg,
as above). To **skip** building it (no wxWidgets dependency needed), configure with:

```sh
cmake -S . -B Build/devel -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake -DNO_GUI=ON
```

Resulting binary (when enabled): `Build/Release/bin/psittacula-gui-X.X.X`.

The GUI links against `psittacula-cli` (the same engine library used by the console app) and,
on start, sets the project (sandbox) directory to the **current working directory** the GUI was
launched from — so the left-hand file hierarchy shows that folder's contents right away. Launch
the GUI from the project folder you want to browse (e.g. `cd my-project && psittacula-gui-X.X.X`),
or switch to another folder from inside the GUI.

The left-hand sidebar has four tabs, each a directory tree (`gui::ProjectTreeCtrl`) rooted
**strictly** at its own Psittacula directory — the tree's root node *is* that folder itself,
with no parent/drive/"This PC" item above it, so outer directories are neither shown nor
reachable by navigating the tree:

| Tab | Root directory |
|-----|-----------------|
| **Project**  | The project (sandbox) directory — files the agent's tools may read/create/modify. Right-clicking the tree's root folder offers **"Choose project directory..."** — a directory picker that re-roots the tree and re-points the agent's sandbox (file-tool root, project memory location) at the chosen folder - and **"Rescan"**: re-reads the current project directory from disk (files created/removed outside the window, e.g. by the agent's own tools, only show up after a rescan since the tree is populated lazily). |
| **Models**   | `workdir/models` — model connection files (`*.txt`). Right-clicking a file here opens a **"Set model"** context menu entry that connects the currently active dialogue tab to that model (loads/replaces its `AiClient`; refused while that tab has a query running). The connection file of the **active** dialogue tab is badged with a green check mark (the mark follows tab switches, model changes and tab closes). |
| **Rules** | `workdir/settings` — agent rules / system prompts (`*.txt`). Right-clicking a file here opens a **"Set rule"** context menu entry that applies it as the active dialogue tab's system prompt (same effect as the TUI's `/rules`; refused while that tab has a query running or no model connected yet). Right-clicking the root folder offers **"Create rule"** — a small form (file name, `.txt` appended automatically, "open in editor" checkbox) that creates a new empty rule file (refuses to overwrite) and shows it in the tree immediately; the file can be filled in right away in the editor tab it opens. The rule file matching the **active** tab's current rules is badged with a green check mark (the mark is derived from the tab's live system message, so it follows tab switches, rule changes, dialogue restores and tab closes). |
| **Skills** | `workdir/skills` — the agent skills library managed by the agent's `load_skill` / `read_skill_resource` tools (skill manifests in their own per-skill directories, plus resources next to them). Double-clicking a manifest opens it in an editor tab; right-clicking it offers a **"Load skill"** context menu entry that adds a `Load skill <name>` line into the active dialogue tab's message input — ready to review and send — so the model loads the skill through its own `load_skill` tool at its discretion. |

Each dialogue tab (right pane, `gui::DialogueTab`) is a fully interactive AI chat, backed by its
own `AiClient` (the same engine used by the console app). By default a new tab lazily connects to
the first model connection file found on its first sent message; use the Models tab's **"Set
model"** context menu at any time afterwards to switch it to a different connection. A tab's
caption always shows the LLM it is talking to: plain `Dialogue N` until a connection is made,
then `Dialogue N — <model name>`, re-composed on every (re)connect (a failed re-connect keeps
the previous model's caption, since the previous connection remains active).

The app starts on a **Welcome** tab — a built-in, read-only instructions page (the first tab in
the row) describing the sidebar tabs, tab types, setup and File-menu actions with the same
Markdown rendering the dialogues use for their history. It is closable like any other tab, never
participates in queries, and frame actions that need an active dialogue tab keep working
normally while it is in front (they just warn that no dialogue tab is selected).

A toolbar above the dialogue area acts on the currently active (selected) dialogue tab:

| Icon | Action |
|------|--------|
| **New** | Opens a new, empty dialogue tab (same as `Ctrl+T` / the File menu). |
| **Open** | Loads a previously saved dialogue (full JSON body, see **Save**) into the active tab, replacing its whole conversation — same effect as the TUI's `/restore`. Connects a model first if the tab has none yet. All restored messages are inserted into the history view in one pass (the view re-renders once after the whole load, not once per message), so opening a large dialogue stays instant. |
| **Save** | Saves the active tab's full dialogue state (JSON body, via `AiClient::GetDialogueBody()`) to a file — same effect as the TUI's `/dump`, so it can later be reopened with **Open**. |
| **Export** | Exports the active tab's rendered conversation (the Markdown actually shown in the history view) to a `.md` file, for reading/sharing — one-way, not meant to be reopened with **Open**. |
| *(separator)* | |
| **Show reasoning** | A toggle button: shows/hides the model's reasoning text in the active tab's history view without discarding it (toggling back on needs no re-query). Its checked state follows whichever dialogue tab is currently selected. Reasoning is hidden by default on start-up. |

Each dialogue tab also has **Clear** and **Compress** buttons next to Send/Stop (both ask for
confirmation, and both refuse while a query is running):

- **Clear** — resets the dialogue: the context keeps only the system message and the history
  view starts fresh (same effect as the TUI's `/clear`).
- **Compress** — asks the model to summarize the older history into a compact summary, keeping
  the last messages in full (same effect as the TUI's `/compress`). Sends a request to the model
  and may take a while.

The chat history and the message input are separated by a draggable splitter: drag it to make
the input box taller or shorter (double-clicking the sash restores the default height). The
chosen input height is remembered and shared by all dialogue tabs; resizing the window grows
or shrinks the history view and leaves the input's height unchanged.

Right-clicking a file in the Project tab offers a **"Read"** entry that adds a
`Read <full path>` line into the active dialogue tab's message input, ready to review and send
(so the model picks the file up through its own `read_file` tool at its discretion).

Double-clicking a rule file in the Rules tab (or a skill manifest in the Skills tab) opens it in
an **editor tab** (in the same notebook
as the dialogue tabs): edit it and save with `Ctrl+S` or the Save button; unsaved edits are
flagged with `*` in the tab caption and offered to be saved when that tab or the whole
application is closed. An *unmodified* editor tab silently reloads from disk when activated
(picking up changes made outside the GUI, e.g. by the agent's own tools); the sidebar's check
marks keep tracking the last active dialogue while an editor tab is in front. The **Window**
menu lists every open tab for quick switching and has a **Close tab** entry equivalent to
wxAUI's per-tab "x".

The **File** menu mirrors the toolbar (New dialogue tab `Ctrl+T`, Open/Save/Export dialogue),
and the **Model** menu has **Create...**, which opens a small form (file name, model name, host,
optional chat endpoint / context size / API-key env var) and writes a model connection file into
the workdir's `models/` directory — the GUI equivalent of the TUI's `/model create` (the Models
sidebar tab shows the new file immediately).

Open/Save use the workdir's `logs/` directory by default (matching the TUI's `/dump` and
`/restore`); Export defaults to a `.md` file in the same place. All three refuse (with a warning)
when there is no active dialogue tab, and Open/Save additionally refuse while a query is running
in the target tab.

---

## Running

```sh
psittacula                                   # defaults (see directory layout below)
psittacula workdir=~/Documents/MyPsittacula  # custom workdir
psittacula project=~/code/my-project         # custom sandbox (project) directory
psittacula workdir=... project=...           # both
```

On first start the workdir structure is created and, if no model connections exist yet, the
**model creation wizard** starts automatically.

### Directory layout

```
%USERPROFILE%/Documents/Psittacula      (Windows default workdir)
$HOME/Psittacula                        (POSIX default workdir)
├── models/      *.txt model connection files
├── settings/    agent rules (system prompts); defaults are created on first run
├── skills/      agent skills: skills/<name>/SKILL.md manifests (YAML frontmatter name+description,
│                optional resources next to them) or flat skills/<name>.md/.yaml; created empty on first
├── projects/    default sandbox for the agent's file tools
└── logs/        dialogue log files (dialogue_*.txt) and dumps
```

The project memory file (`.psittacula/project_memory.json`) lives inside the **project**
(sandbox) directory itself, not in the workdir — so it travels with the project and stays
strictly sandbox-confined.

---

## Connecting a model

Models are plain text files in `models/` (`key = value`, `#` comments). Created by `/model create`
or by hand:

```ini
# Model name
name=qwen2.5-coder-7b-instruct

# Host: concatenated with the chat completion endpoint for requests
host=http://localhost:8080

# Chat completion endpoint (optional; default depends on context_size, see below)
# chat_endpoint=/v1/chat/completions

# Context size (optional).
# Leave empty for llama.cpp: the endpoint defaults to /v1/chat/completions and the
# real context window is read from the /slots endpoint after every response.
# Set a value for other gateways: the endpoint defaults to /chat/completions.
# context_size=32768

# Bearer key: taken from the environment only, never stored in this file.
# Set the variable once (Windows: setx VAR_NAME sk-... — future shells,
# POSIX: export VAR_NAME=sk-...), then reference it here:
api_key_env=VAR_NAME
```

Endpoint selection summary:

| `context_size` | `chat_endpoint` | Request goes to |
|----------------|-----------------|-----------------|
| empty (llama.cpp) | empty | `<host>/v1/chat/completions`, context read from `/slots` |
| set | empty | `<host>/chat/completions` |
| any | set | `<host>/<chat_endpoint>` (explicit wins) |

`/model` runs a connectivity probe before connecting and reports per-endpoint results
(`/health`, `/slots`, `/v1/models`, `/models`, `/api/v1/models`), so a wrong host or key is
visible immediately. Switching models keeps the current dialogue.

---

## Chat commands

| Command | Description |
|---------|-------------|
| `/help`, `/h` | List all commands. |
| `/model [create]` | Choose a model connection (interactive), or create a new one. Does not clear context. |
| `/tools` | List the tools available to the agent. |
| `/reasoning true|false` | Show/hide the model's reasoning text. |
| `/undo`, `/redo` | Undo/redo the last file/directory tool action. |
| `/clear` | Clear the dialogue (keeps the system prompt). |
| `/compress` | Summarize the older context into a compact summary (keeps the system prompt, the summary and the last messages). |
| `/dump [name]` | Save the full dialogue JSON to `logs/`. |
| `/dump_text [name|path]` | Save the dialogue as readable text (`.md`). |
| `/restore <name>` | Restore a dialogue from `logs/`. |
| `/rules [show]` | Load agent rules (system prompt) from `settings/*.txt`, or show the current one. |
| `/project <path>` | Change the sandbox (project) directory used by file tools. |
| `/rescan` | Re-scan the project directory: picks up files added/removed from outside. |
| `/purge [name]` | Delete dialogue dumps from `logs/` (all, or one file). |

### Keyboard

| Key | Action |
|-----|--------|
| `Enter` | New input line; **`Enter` on an empty line sends** the typed message. |
| `/` … | At line start: interactive command autocomplete. |
| ` @` | Filename autocomplete (inserts the full sandbox path). |
| `↑` / `↓` | Scroll the transcript, or navigate an open autocomplete list. |
| `PageUp` / `PageDown` | Scroll the transcript by a page. |
| `ESC` | While a query streams: interrupt it. When idle: exit dialog. In menus: leave the menu. In a confirm box: deny. |
| `Ctrl+C` / `Ctrl+D` | Interrupt a running query. |

---

## Agent tools

All path arguments accept an **absolute path or a path relative to the project (sandbox) directory**.

| Tool | Description |
|------|-------------|
| `list_files` | Directory listing; recursive / hidden / summary-only modes, depth and size caps. |
| `read_file` | Read a file as text, or as base64 (`binary=true`). Caps: 256 KiB text (truncated, reported), 1 MiB binary (refused above the limit). |
| `create_file` | Create a text file (overwrites with backup for undo). |
| `create_file_binary` | Create a binary file from base64 content. |
| `modify_file` | Write with modes: `overwrite`, `insert`, `append`, `replace_range`. |
| `file_content_modify` | Surgical replace: `old_str` must occur exactly once. |
| `remove_file`, `copy_file`, `move_file` | File operations, all sandbox-checked (source **and** destination). |
| `create_dir`, `delete_directory` | Directory create; delete of an **empty** directory only. |
| `file_search` | Plain-text or regex search over a tree; binary files skipped; match/size caps; `truncated` flag. |
| `project_memory_store` | Store one fact ("remember this …") into the persistent project memory: a rule, a decision, a non-obvious answer, a user preference. One call — one compact fact; caps: 200 B topic, 4 KiB content; `replace_topic=true` rewrites the newest fact of that topic instead of appending. |
| `project_memory_search` | Search the remembered facts. Filters: `query` (substring over topic, content, tags and related files), `tags` (any-of), `topic` (substring, an exact topic match ranks first). Results are relevance-sorted (newest first as a tie-break) and capped (25 facts, snippets up to 240 chars, `truncated` flag). |
| `project_task_manage` | The project task notebook: one tool with the actions `create | get | list | update | delete`. A task has a title, status (`todo | in_progress | blocked | done`), priority (`low | medium | high`), description, `blockers`, `next_steps` and `related_files`. On update an omitted list means "keep", a single dash `-` clears it. |
| `load_skill` | Load an agent skill by name from the user-managed `skills/` library (outside the sandbox). Supported manifest shapes: `skills/<name>/SKILL.md` (YAML frontmatter `name`+`description`; the file may also be plain `*.yaml` / `*.yml` next to resources) or a single `skills/<name>.yaml`. The response carries the full instructions plus the frontmatter `description`; a frontmatter `name:` that disagrees with its file/folder name makes the skill rejected (`invalid_skill`) until fixed. A wrong request name returns `not_found` with the list of available skills. |
| `read_skill_resource` | Read a supporting file (template, checklist, reference) that ships next to the loaded skill's manifest: `path` is relative to the skill's directory. Text only (256 KiB cap), `..`-escapes and absolute paths are rejected (`permission_denied`). |
| `web_fetch` | HTTP GET/POST with size caps and optional headers/body. Confirmation is requested for POST requests, custom headers or loopback URLs. |
| `run_command` | Shell command (`cmd.exe` on Windows, `/bin/sh` on POSIX) with a confirmation prompt, working-directory sandbox check, timeout (default 120 s, max 1 h) and per-stream output caps (default 100 KB). |

### Safety model

- File tools operate **only** inside the project directory; everything else returns
  `permission_denied` (the model is told the sandbox path and usually self-corrects).
- `run_command` **always** asks for confirmation; the command, its working directory and its
  output are shown in the console.
- The project memory and task notebook also live **inside the project directory**
  (`.psittacula/project_memory.json`); their changes persist between sessions — and are
  deliberately **not** undoable via `/undo`: memory is meant to be corrected with the same
  tools (`update`, `replace_topic`, `delete`), not silently rolled back.
- Destructive file actions are undoable via `/undo` until the session ends (does not work for cmd/sh actions).

---

## llama.cpp notes

- Works out of the box: leave `context_size` empty in the model file.
- The llama.cpp `timings` / `usage` chunk data is parsed to display tokens, context usage and cost;
  `reasoning_content` is displayed as dimmed reasoning text.
- `/slots` provides the real `n_ctx`, so the context-usage bar is accurate even when the model
  config does not state the window size.

## Other gateways

- Any OpenAI-compatible server works: set `context_size` (and `chat_endpoint` if its path differs
  from `/chat/completions`), plus `api_key_env` if required.
- `usage.total_tokens / prompt_tokens / completion_tokens / cost` are parsed from the trailing
  usage chunk when the gateway sends one.

---

## Troubleshooting

| Symptom | Check |
|---------|-------|
| “Cannot connect to the selected model” | `/model` prints per-probe details (HTTP status, latency, curl error). Verify the host and that the server is running. |
| 404 on chat requests | Wrong endpoint: set `chat_endpoint` explicitly (e.g. `/v1/chat/completions`). |
| “API key rejected” | For remote gateways set the API key as the environment variable referenced by `api_key_env` in the model file (keys are not read from files); remove `api_key_env` for keyless local servers. Check the variable is set in this shell (`setx` only affects **future** shells). |
| Tool error `permission_denied` | The path is outside the sandbox — point `/project` at the right directory or use relative paths. |
| Memory tool reports a corrupted store | `.psittacula/project_memory.json` is not valid JSON (broken by an external edit): fix or remove the file manually; the next write recreates a valid store. |
| Context full / degraded answers | `/compress` (summarizes older history) or `/clear`. |
| Broken terminal after a crash (POSIX) | `stty sane`. Psittacula restores the console on normal exit and on SIGINT/TERM/HUP, but `kill -9` leaves the terminal in raw mode. |
| Garbled non-ASCII tool output | Output is converted from the console code page to UTF-8 automatically; if a tool emits raw binary, prefer `read_file` with `binary=true`. |

---

## Architecture

Four C++17 static-library/executable modules, built by one CMake root project:

| Directory          | What it is |
|--------------------|------------|
| `psittacula-tui/`  | The terminal application: screen/panels/input, keyboard decoding, chat commands, model & rules pickers. |
| `psittacula-gui/`  | The wxWidgets GUI client: a wxAUI-managed main window with a File menu (New/Open/Save/Export dialogue), a Model menu (Create...) and a toolbar (New/Open/Save/Export dialogue, Show-reasoning toggle — acting on the active tab), left: a Project/Models/Rules/Skills tabbed sidebar, each a directory tree rooted strictly at its own folder, no outer dirs visible — the Project tab's root offers a right-click "Choose project directory..." picker and its files a right-click "Read" menu; the Models tab offers a right-click "Set model" context menu, the Rules tab a "Set rule" one (plus root "Create rule"), the Skills tab a "Load skill" one; right: a tab widget of interactive AI dialogues — each `gui::DialogueTab` owns an `AiClient` and implements `console::TextReceiver`, rendering Markdown history via `md4c` + `wxHtmlWindow`, with a multiline input, Send/Stop/Clear/Compress buttons and a live status line). Can be disabled with `-DNO_GUI=ON`. |
| `psittacula-cli/`  | The engine: `AiClient`, libcurl HTTP/SSE client, dialogue body (RapidJSON), connectivity checker, working-dir/sandbox singleton, undo/redo manager. |
| `psittacula-tools/`| The agent tool implementations (one class per tool, registered into a dispatcher) and the persistent project memory store (`ProjectMemoryDb`). |

```
version.txt                 single source of the version (A_VERSION_MAJOR/MINOR/PATCH)
cmake/modules/FsUtils.cmake reads version.txt into CMake variables
Build/<cfg>/bin             executables
Build/<cfg>/lib             built static libraries
```

---

## Source layout

```
psittacula-cli/include/   public engine headers (AiClient, Model, console_writer, utf8_util, ...)
psittacula-cli/src/       AiClientImpl, SSE streaming (ChunkProcessor), DialogueBody, sandbox (WorkingDir)
psittacula-tui/src/       App main loop, Screen/Panels, Keyboard, chat commands
psittacula-gui/src/       wxWidgets GUI client
psittacula-tools/include/ tool_base.h, tool_factory.h, project_memory_db.h
psittacula-tools/src/     one Tool class per agent tool + the shared project-memory plumbing
tests/                    zero-dependency engine unit tests (enable with -DPSITTACULA_BUILD_TESTS=ON).
                          Per-test sandbox dirs land in tests/sandboxes/ (git-ignored)
```

Key internal contracts:

- Everything that enters a request body passes a UTF-8 sanitize gate (`utf8::Sanitize`) — a single
  ill-formed byte otherwise makes servers reject the whole request.
- `AiClientImpl` runs on a worker thread; the UI thread only sets the cancel flag and renders.
  The confirmation dialog is the one deliberate cross-thread handshake (mutex + condition variable).
  In the GUI the same handshake is expressed as a promise/future: the worker blocks on the future
  while the confirmation panel waits for the user's choice (Stop or closing the tab resolves it
  as "denied" so the worker can never be left stranded).
- Tool responses are JSON strings; parse them with RapidJSON, never by string concatenation.
- `ProjectMemoryDb` is load - mutate - save per operation: the JSON file
  (`<project>/.psittacula/project_memory.json`) is the source of truth, writes are atomic-ish
  (a `.tmp` file renamed over the old one), record ids (`fact_N` / `task_N`) are never reused
  after deletions, and the first write in a fresh project creates the `.psittacula` directory.

---

*Psittacula — any of various mostly tropical parrots. This one sits in your terminal.*
