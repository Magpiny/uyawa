# Uyawa Documentation

Welcome to the official documentation for **Uyawa** — a fast, lightweight, native ISO C++23 code editor designed to feel effortless on modern GPUs while remaining snappy on legacy CPU-only machines.

---

## Table of Contents
1. [Philosophy & Architecture](#philosophy--architecture)
2. [Getting Started (Beginners & Experts)](#getting-started-beginners--experts)
3. [First-Class Languages & LSP Setup](#first-class-languages--lsp-setup)
4. [Vim Mode, Minimap, Git & Debugging](#vim-mode-minimap-git--debugging)
5. [Writing Native Plugins](plugin-development.md)
6. [WakaTime Time Tracking](wakatime.md)

---

## Philosophy & Architecture

Uyawa is built around four engineering principles:

1. **Dual-Backend Rendering (`GPU + SIMD CPU`)**:
   - On systems with OpenGL 3.3 Core (Linux) or Direct3D 11 (Windows), Uyawa draws all editor chrome, syntax glyphs, squiggles, and minimap geometry in instanced GPU passes.
   - On legacy hardware, virtual machines, or when invoked with `--software`, Uyawa transparently falls back to its custom **SIMD CPU compositor** (`AVX2` / `SSE2` / `NEON`) with identical typography.
2. **Low-Memory Piece-Tree Rope Buffer**:
   - Files are stored in a piece-tree rope rather than a flat `std::string`, enabling instant opening and low-memory multi-cursor editing even on large files.
3. **Magpiny Design Language (MDL v2.0) & Tulivu Themes**:
   - Ten curated palettes (*Mawe*, *Ziwa*, *Udongo*, *Msitu*, *Jioni* — Dark & Light) with zero harsh `#000000`/`#FFFFFF` extremes and HiDPI-aware scaling.
4. **Capability-Enforced Native Extensions**:
   - Plugins target a stable C99 FFI (`uyawa_plugin_abi.h`) and declare explicit capability flags so extensions remain fast, auditable, and isolated.

---

## Getting Started (Beginners & Experts)

### For Beginners
- **Zero-Config First Run**: Launch `uyawa` to see the Welcome Screen with one-click **Open Folder**, **New Project**, **Recent Projects**, and **Command Palette (`Ctrl+Shift+P`)**.
- **Command Palette (`Ctrl+Shift+P`)**: Don’t memorize shortcuts — type what you want (*"theme"*, *"vim"*, *"minimap"*, *"debug"*, *"diff"*) and press Enter.
- **Bundled Fonts & Ligatures**: JetBrains Mono and MesloLGS Nerd Font Mono ship inside `assets/fonts/`. Use **View → Select System Font…** to switch fonts or **Settings → Font → Bold / Italic** to opt into bold/italic text.
- **Clean Explorer**: `.gitignore`-matched directories (like `build/`, `target/`, `node_modules/`) are softly muted so your source files stand out immediately.

### For Power Users & Experts
- **CLI Integration**:
  - `uyawa /path/to/repo` — opens the workspace directly (skips the welcome screen).
  - `uyawa file.cpp:128:12` — jumps straight to line 128, column 12.
  - `uyawa --diff old.cpp new.cpp` — opens a side-by-side Split Diff view.
  - `uyawa --software` — forces the SIMD CPU backend.
- **Multi-Cursor Editing**: `Ctrl+D` selects the next occurrence; `Alt+Click` places additional cursors anywhere.
- **Dockable `wxAUI` Workspace**: Dock, resize, or toggle the full-height Explorer (`Ctrl+B`), right-hand Tagbar Outline (`Alt+O`), Integrated Terminal (`Ctrl+\``), Workspace Search (`Ctrl+Shift+F`), and Debug Panel (`F5`).

---

## First-Class Languages & LSP Setup

Uyawa includes built-in highlighting, Tree-sitter queries (`assets/queries/`), borderless icons, and automatic LSP client wiring for:

| Language | LSP Server | How to Install LSP (Optional) |
| :--- | :--- | :--- |
| **C / C++** | `clangd` | `sudo pacman -S clang` / `sudo apt install clangd` |
| **Rust** | `rust-analyzer` | `rustup component add rust-analyzer` |
| **Python** | `pyright-langserver` / `pylsp` | `pip install pyright` |
| **JS / TS** | `typescript-language-server` | `npm i -g typescript-language-server typescript` |
| **HTML & CSS3** | `vscode-html/css-language-server` | `npm i -g vscode-langservers-extracted` |
| **Qt / QML** | Built-in QML highlighter + `qmlls` | Shipped with Qt 6 (`qt6-declarative`) |

> **Tip for C/C++ projects:** Generate a `compile_commands.json` (`cmake -DCMAKE_EXPORT_COMPILE_COMMANDS=ON ...` or `cmake --preset ...`) so `clangd` resolves all project headers with zero false diagnostics.

---

## Vim Mode, Minimap, Git & Debugging

- **Vim Mode**: Enable via **View → Vim Mode**. Supports `NORMAL`, `INSERT`, and `VISUAL` states with block caret, status bar indicator, and core motions (`h/j/k/l`, `w/b`, `0/^/$`, `gg/G`, `i/a/I/A/o/O`, `v`, `x`, `dd`, `yy`, `p`, `u`, `Ctrl+R`, `Esc`).
- **Inline Virtual-Text Diagnostics**: Errors (`●`), Warnings (`▲`), and Info (`◆`) appear cleanly to the right of each affected line without obstructing popups. Toggle via **View → Inline Diagnostics**.
- **Git Signs & Blame**: `+` (added), `~` (modified), and `-` (deleted) signs appear on the left of line numbers; active-line Git Blame appears as ghost text (toggle via **View → Inline Git Blame**).
- **C++/Rust Debugger (`F5` or Status Bar Bug Icon)**: Launches an interactive `gdb`, `lldb`, `rust-gdb`, or `rust-lldb` session directly inside Uyawa with toolbar controls (`Start`, `Run`, `Cont`, `Next`, `Step`, `BT`, `Stop`) and raw command input.
