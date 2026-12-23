<div class="uyawa-hero">
  <img src="assets/uyawa.png" alt="Uyawa App Icon" class="uyawa-hero__icon" />
  <h1 class="uyawa-hero__title">Uyawa</h1>
  <p class="uyawa-hero__version">Version 1.0.3 · Linux &amp; Windows</p>
  <p class="uyawa-hero__tagline">
    A fast, lightweight text and code editor that opens instantly, stays light on memory,
    and runs smoothly on both modern GPUs and older CPU-only machines.
  </p>
  <div class="uyawa-hero__links">
    <a href="#getting-started-beginners-experts">Get Started</a>
    <a href="#showcase">Showcase</a>
    <a href="plugin-development.md">Write a Plugin</a>
    <a href="https://github.com/Magpiny/uyawa/releases">Download Releases</a>
  </div>
</div>

## About Uyawa

**Uyawa** is a native, cross-platform code and text editor built for developers who want the responsiveness of a classic native editor with the modern tools of an IDE — without waiting on heavy runtimes or burning gigabytes of RAM.

Whether you are opening a single config file, jumping into a multi-million-line C++ repository, or working on an older laptop without a dedicated GPU, Uyawa launches in a fraction of a second and keeps out of your way.

### What Uyawa Does

<div class="uyawa-grid">
  <div class="uyawa-card">
    <h3>Instant Editing &amp; Huge Files</h3>
    <p>Piece-tree rope buffer, multi-cursor editing, code folding, Vim motions, and a 1:1 synchronized minimap that stay responsive even on 1M+ line files.</p>
  </div>
  <div class="uyawa-card">
    <h3>GPU + SIMD CPU Rendering</h3>
    <p>Draws crisp HarfBuzz-shaped text and ligatures via OpenGL 3.3 / Direct3D 11, with an automatic AVX2 / SSE2 / NEON software fallback for legacy hardware.</p>
  </div>
  <div class="uyawa-card">
    <h3>Live Code Intelligence</h3>
    <p>Tree-sitter syntax highlighting and Microsoft LSP 3.17 diagnostics, hover docs, autocomplete, and F12 navigation for C/C++, Rust, Python, JS/TS, HTML/CSS3, and Qt/QML.</p>
  </div>
  <div class="uyawa-card">
    <h3>Built-In Terminal &amp; Debugger</h3>
    <p>Scrollable PTY/ConPTY split terminal, task runner, and integrated C++/Rust debugging panel (<code>gdb</code>, <code>lldb</code>, <code>rust-gdb</code>, <code>rust-lldb</code>).</p>
  </div>
  <div class="uyawa-card">
    <h3>Git &amp; Live Markdown</h3>
    <p>GitHub-style soft-wrapped Split Diff, <code>+</code>/<code>~</code>/<code>-</code> gutter signs, inline Git Blame, and live Markdown preview with HTML, images, links, and LaTeX math.</p>
  </div>
  <div class="uyawa-card">
    <h3>Tulivu Themes, i18n &amp; Plugins</h3>
    <p>10 handcrafted MDL v2.0 dark &amp; light themes, 7 UI languages, and a capability-enforced C99 native plugin ABI with 5 bundled plugins.</p>
  </div>
</div>

---

## Showcase

<div class="uyawa-showcase">
  <div class="uyawa-shot">
    <img src="assets/uyawa_editor.png" alt="Uyawa Editor Workspace" />
    <div class="uyawa-shot__caption">
      <strong>Editor Workspace</strong> — Live inline LSP diagnostics, 1:1 minimap, Git gutter signs, muted <code>.gitignore</code> paths, and integrated split terminal.
    </div>
  </div>
  <div class="uyawa-shot">
    <img src="assets/uyawa_home.png" alt="Uyawa Welcome Screen" />
    <div class="uyawa-shot__caption">
      <strong>Clean Welcome Screen</strong> — Instant access to Open Folder, New Project, Recent Workspaces, and Command Palette without clutter.
    </div>
  </div>
  <div class="uyawa-shot">
    <img src="assets/uyawa_about.png" alt="About Uyawa and Tulivu Themes" />
    <div class="uyawa-shot__caption">
      <strong>MDL v2.0 &amp; Tulivu Themes</strong> — Consistent native chrome, adaptive dark &amp; light palettes, and HiDPI-aware typography across Linux and Windows.
    </div>
  </div>
</div>

---

## Philosophy & Architecture

Uyawa is built around four engineering principles:

1. **Dual-Backend Rendering (`GPU + SIMD CPU`)**:
   - On systems with OpenGL 3.3 Core (Linux) or Direct3D 11 (Windows), Uyawa draws all editor chrome, syntax glyphs, squiggles, and minimap geometry in instanced GPU passes.
   - On legacy hardware, virtual machines, or when invoked with `--software`, Uyawa transparently falls back to its custom **SIMD CPU compositor** (`AVX2` / `SSE2` / `NEON`) with identical typography.
2. **Low-Memory Piece-Tree Rope Buffer**:
   - Files are stored in a SumTree piece-tree rope rather than a flat `std::string`, enabling instant opening and low-memory multi-cursor editing even on huge files.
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
- **Clean Explorer**: `.gitignore`-matched directories (like `build/`, `target/`, `node_modules/`) are softly muted so your source files stand out immediately — while remaining fully inspectable and editable.

### For Power Users & Experts
- **CLI Integration**:
  - `uyawa /path/to/repo` — opens the workspace directly (skips the welcome screen).
  - `uyawa file.cpp:128:12` — jumps straight to line 128, column 12.
  - `uyawa --diff old.cpp new.cpp` — opens a side-by-side Split Diff view.
  - `uyawa --software` — forces the SIMD CPU backend.
- **Multi-Cursor Editing**: `Ctrl+D` selects the next occurrence; `Alt+Click` places additional cursors anywhere.
- **Dockable `wxAUI` Workspace**: Dock, resize, or toggle the full-height Explorer (`Ctrl+B`), right-hand Tagbar Outline (`Alt+O`), Integrated Terminal (`Ctrl+\`` / `Ctrl+Shift+5` split), Workspace Search (`Ctrl+Shift+F`), Live Markdown Preview (`Ctrl+Shift+M`), and Debug Panel (`F5`).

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

!!! tip "C/C++ Projects"
    Generate a `compile_commands.json` (`cmake -DCMAKE_EXPORT_COMPILE_COMMANDS=ON ...` or `cmake --preset ...`) so `clangd` resolves all project headers with zero false diagnostics.

---

## Vim Mode, Minimap, Git & Debugging

- **Vim Mode**: Enable via **View → Vim Mode**. Supports `NORMAL`, `INSERT`, and `VISUAL` states with block caret, status bar indicator, and core motions (`h/j/k/l`, `w/b`, `0/^/$`, `gg/G`, `i/a/I/A/o/O`, `v`, `x`, `dd`, `yy`, `p`, `u`, `Ctrl+R`, `Esc`).
- **Inline Virtual-Text Diagnostics**: Errors (`●`), Warnings (`▲`), and Info (`◆`) appear cleanly to the right of each affected line without obstructing popups. Toggle via **View → Inline Diagnostics**.
- **Git Signs & Blame**: `+` (added), `~` (modified), and `-` (deleted) signs appear on the left of line numbers; active-line Git Blame appears as ghost text (toggle via **View → Inline Git Blame**).
- **C++/Rust Debugger (`F5` or Status Bar Bug Icon)**: Launches an interactive `gdb`, `lldb`, `rust-gdb`, or `rust-lldb` session directly inside Uyawa with toolbar controls (`Start`, `Run`, `Cont`, `Next`, `Step`, `BT`, `Stop`) and raw command input.
