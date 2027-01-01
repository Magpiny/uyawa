<div align="center">
  <img src="assets/icons/uyawa.png" alt="Uyawa Icon" width="104" height="104" />
  <h1>Uyawa <code>v1.0.5</code></h1>
  <p><strong>A fast, lightweight text and code editor that stays out of your way.</strong></p>
  <p>Built to open instantly, use minimal memory, and feel smooth on both modern desktops and older laptops — on Linux and Windows.</p>
  <p>
    <a href="docs/index.md"><strong>Documentation</strong></a> ·
    <a href="docs/plugin-development.md"><strong>Write a Plugin</strong></a> ·
    <a href="docs/wakatime.md"><strong>WakaTime Setup</strong></a> ·
    <a href="LICENSE"><strong>Apache-2.0 License</strong></a>
  </p>
</div>

---

## Screenshots

### Editor Workspace — Live Diagnostics, Minimap, Git Signs & Integrated Terminal
![Uyawa Code Editor](assets/uyawa_editor.png)

### Clean Welcome Screen — Instant Folder & Recent Project Launch
![Uyawa Welcome Screen](assets/uyawa_home.png)

### About Uyawa — Adaptive Tulivu Themes & Native Chrome
![About Uyawa](assets/uyawa_about.png)

---

## Why Uyawa?

- **Starts in an Instant**: Open single files, huge projects, or 1M-line logs without waiting on heavy runtimes or sluggish electron shells.
- **Everything You Need, Built In**:
  - Live **Integrated Terminal** with side-by-side **Split Terminal** (`Ctrl+\`` / `Ctrl+Shift+5`)
  - Built-in **C++ & Rust Debugger Panel** (`F5`, GDB / LLDB / `rust-gdb` / `rust-lldb`)
  - Live **Git Status** (`+N ~N -N ↑N ↓M`), GitHub-style **Split Diff** (`Ctrl+Shift+D`), **`+`/`~`/`-` Git Gutter Signs**, and **Inline Git Blame**
  - **Live Markdown Preview** (`Ctrl+Shift+M`) with HTML, images, links, and LaTeX math
  - Optional **Vim Mode**, **1:1 Synced Minimap**, **Tagbar Outline** (`Alt+O`), **Multi-Line `Tab`/`Shift+Tab`**, smart `{}` expansion, and **Multi-Cursor Editing** (`Ctrl+D` / `Alt+Click`)
- **Smart Code Intelligence**: Built-in highlighting and smart multi-location LSP auto-discovery for C/C++, Rust, Python, JavaScript/TypeScript, HTML, CSS3, Qt/QML, Go, SQL, Elixir, Kotlin, and more — with a master–detail Language Servers manager, muted-grey inline diagnostics, `F12` Go-to-Definition, `Ctrl+K` Hover, and `Ctrl+Space` Autocomplete.
- **10 WCAG-Verified Themes & 7 Languages**: Switch between 10 Dark & Light **Tulivu** themes on the fly via the status-bar **Theme Switcher Popup** (or `F8`) and choose from 7 UI languages (**English, Arabic, Hindi, Swahili, French, Portuguese, Russian**).
- **Extensible & Safe**: Ships with 5 working native plugins in [`plugins/`](plugins/) (including WakaTime), a master–detail Plugins manager, and `--safe-mode` startup.

---

## Quick Start

```bash
cmake --preset linux-x64-release
cmake --build --preset linux-x64-release
ctest --test-dir build/linux-x64-release --output-on-failure

# Launch welcome screen
./build/linux-x64-release/uyawa

# Open a project folder directly (skips welcome screen)
./build/linux-x64-release/uyawa /path/to/your/project

# Jump straight to a line & column, force CPU rendering, or launch without plugins
./build/linux-x64-release/uyawa src/main.cpp:42:10
./build/linux-x64-release/uyawa --software
./build/linux-x64-release/uyawa --safe-mode
```

---

## Essential Shortcuts

| Action | Shortcut | Action | Shortcut |
| :--- | :--- | :--- | :--- |
| Command Palette | `Ctrl+Shift+P` | Toggle Terminal | `Ctrl+\`` |
| Quick Open File | `Ctrl+P` | Split Terminal | `Ctrl+Shift+5` |
| Find / Replace | `Ctrl+F` / `Ctrl+H` | Toggle Sidebar / Tagbar | `Ctrl+B` / `Alt+O` |
| Find in Workspace | `Ctrl+Shift+F` | Debug C++ / Rust | `F5` |
| Go to Definition | `F12` | Split Diff / Live Markdown | `Ctrl+Shift+D` / `Ctrl+Shift+M` |
| Fullscreen / Maximize | `F11` / `Alt+F10` | Toggle Title Bar | `Ctrl+Shift+F11` |
| Multi-Cursor Next | `Ctrl+D` / `Alt+Click` | Cycle Theme / Shortcuts | `F8` / `Ctrl+Shift+?` |

---

## Technical Specs

- **Language & Architecture**: Native ISO **C++23**, piece-tree rope text buffer, 64-bit bitmask workspace indexer.
- **Dual-Backend Rendering**: Hardware-accelerated **OpenGL 3.3 Core** (Linux) / **Direct3D 11** (Windows) with automatic **SIMD CPU fallback** (`AVX2` / `SSE2` / `NEON`) for older hardware, powered by FreeType + HarfBuzz.
- **UI & Parsing**: **wxWidgets 3.4** (`wxAUI` dockable shell + `wxWebView` live Markdown preview), **Tree-sitter** incremental parsing, **Microsoft LSP 3.17** client, and a capability-enforced **C99 Native Plugin ABI**.
- **Prerequisites (Linux)**: CMake ≥ 3.28, Ninja, GCC 14+ or Clang 18+, `wxWidgets 3.4`, `tree-sitter`, `freetype2`, `harfbuzz`, `OpenGL`.

---

## Documentation

- [Uyawa User & Architecture Guide](docs/index.md)
- [Plugin Development Guide (Native C/C++ ABI + 5 Reference Plugins)](docs/plugin-development.md)
- [WakaTime Integration Guide](docs/wakatime.md)

---

## License

Copyright © 2026 **Magpiny**. Licensed under the [Apache License 2.0](LICENSE).
