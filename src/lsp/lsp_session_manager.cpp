// /////////////////////////////////////////////////////////////////////////////
// Name:        src/lsp/lsp_session_manager.cpp
// Purpose:     Multi-language LSP session manager implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/lsp/lsp_session_manager.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <thread>

namespace uyawa::lsp {

namespace {

[[nodiscard]] std::string to_lower_ascii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

[[nodiscard]] std::optional<std::filesystem::path> find_compile_commands_dir(
    const std::filesystem::path &workspace_root) {
    if (workspace_root.empty()) {
        return std::nullopt;
    }
    std::error_code ec;
    const std::array<std::filesystem::path, 5> candidates{{
        workspace_root,
        workspace_root / "build",
        workspace_root / "build" / "linux-x64-release",
        workspace_root / "build" / "linux-x64-asan",
        workspace_root / "out" / "Default",
    }};
    for (const auto &dir : candidates) {
        if (std::filesystem::is_regular_file(dir / "compile_commands.json", ec) && !ec) {
            return dir;
        }
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<std::filesystem::path> check_executable_in_dir(
    const std::filesystem::path &dir, std::string_view executable_name) {
    if (dir.empty() || executable_name.empty()) {
        return std::nullopt;
    }
    std::error_code ec;
    const std::filesystem::path candidate = dir / executable_name;
    if (std::filesystem::is_regular_file(candidate, ec) && !ec) {
        return candidate;
    }
#ifdef _WIN32
    for (const std::string_view suffix : {".exe", ".cmd", ".bat"}) {
        ec.clear();
        const std::filesystem::path win_cand =
            dir / (std::string(executable_name) + std::string(suffix));
        if (std::filesystem::is_regular_file(win_cand, ec) && !ec) {
            return win_cand;
        }
    }
#endif
    return std::nullopt;
}

[[nodiscard]] std::vector<std::filesystem::path> well_known_toolchain_dirs(
    const std::filesystem::path &workspace_root) {
    std::vector<std::filesystem::path> dirs;
    std::error_code ec;

    // 1. Workspace-local tools (highest priority after custom override).
    if (!workspace_root.empty()) {
        dirs.push_back(workspace_root / "node_modules" / ".bin");
#ifdef _WIN32
        dirs.push_back(workspace_root / ".venv" / "Scripts");
        dirs.push_back(workspace_root / "venv" / "Scripts");
#else
        dirs.push_back(workspace_root / ".venv" / "bin");
        dirs.push_back(workspace_root / "venv" / "bin");
#endif
    }

#ifdef _WIN32
    if (const char *up = std::getenv("USERPROFILE"); up != nullptr && up[0] != '\0') {
        const std::filesystem::path home(up);
        dirs.push_back(home / ".cargo" / "bin");
        dirs.push_back(home / "go" / "bin");
        dirs.push_back(home / ".local" / "bin");
        dirs.push_back(home / "scoop" / "shims");
    }
    if (const char *ad = std::getenv("APPDATA"); ad != nullptr && ad[0] != '\0') {
        dirs.push_back(std::filesystem::path(ad) / "npm");
    }
    if (const char *lad = std::getenv("LOCALAPPDATA"); lad != nullptr && lad[0] != '\0') {
        const std::filesystem::path local(lad);
        dirs.push_back(local / "pnpm");
        dirs.push_back(local / "Volta" / "bin");
        dirs.push_back(local / "nvim-data" / "mason" / "bin");
        const auto py_root = local / "Programs" / "Python";
        if (std::filesystem::is_directory(py_root, ec) && !ec) {
            for (const auto &entry : std::filesystem::directory_iterator(py_root, ec)) {
                if (entry.is_directory(ec)) {
                    dirs.push_back(entry.path() / "Scripts");
                }
            }
        }
    }
    dirs.emplace_back("C:/Program Files/LLVM/bin");
    dirs.emplace_back("C:/Program Files/nodejs");
#else
    if (const char *h = std::getenv("HOME"); h != nullptr && h[0] != '\0') {
        const std::filesystem::path home(h);
        dirs.push_back(home / ".local" / "bin");
        dirs.push_back(home / ".local" / "share" / "pnpm");
        dirs.push_back(home / ".local" / "share" / "pnpm" / "bin");
        dirs.push_back(home / ".npm-global" / "bin");
        dirs.push_back(home / ".yarn" / "bin");
        dirs.push_back(home / ".volta" / "bin");
        dirs.push_back(home / ".fnm" / "current" / "bin");
        dirs.push_back(home / ".cargo" / "bin");
        dirs.push_back(home / "go" / "bin");
        dirs.push_back(home / ".local" / "share" / "nvim" / "mason" / "bin");

        // Scan newest nvm Node version bin if present (bounded, no recursion).
        const auto nvm_root = home / ".nvm" / "versions" / "node";
        if (std::filesystem::is_directory(nvm_root, ec) && !ec) {
            std::vector<std::filesystem::path> versions;
            for (const auto &entry : std::filesystem::directory_iterator(nvm_root, ec)) {
                if (entry.is_directory(ec)) {
                    versions.push_back(entry.path() / "bin");
                }
            }
            std::sort(versions.rbegin(), versions.rend());
            for (std::size_t i = 0U; i < std::min<std::size_t>(versions.size(), 3U); ++i) {
                dirs.push_back(versions[i]);
            }
        }
    }
    dirs.emplace_back("/usr/lib/rustup/bin");
    dirs.emplace_back("/usr/lib/qt6/bin");
    dirs.emplace_back("/usr/local/go/bin");
    dirs.emplace_back("/usr/local/bin");
    dirs.emplace_back("/usr/bin");
    dirs.emplace_back("/home/linuxbrew/.linuxbrew/bin");
    dirs.emplace_back("/snap/bin");
#endif
    return dirs;
}

}  // namespace

std::optional<std::filesystem::path> find_executable_on_path(std::string_view executable_name) {
    if (executable_name.empty()) {
        return std::nullopt;
    }
    const char *path_env = std::getenv("PATH");
    if (path_env == nullptr) {
        return std::nullopt;
    }
#ifdef _WIN32
    constexpr char kSep = ';';
#else
    constexpr char kSep = ':';
#endif
    const std::string_view paths(path_env);
    std::size_t pos = 0U;
    while (pos <= paths.size()) {
        const std::size_t next = paths.find(kSep, pos);
        const std::size_t len =
            (next == std::string_view::npos) ? (paths.size() - pos) : (next - pos);
        if (len > 0U) {
            const std::filesystem::path dir(paths.substr(pos, len));
            if (auto found = check_executable_in_dir(dir, executable_name); found.has_value()) {
                return found;
            }
        }
        if (next == std::string_view::npos) {
            break;
        }
        pos = next + 1U;
    }
    return std::nullopt;
}

std::optional<std::filesystem::path> discover_executable_smart(
    std::string_view executable_name, const std::filesystem::path &workspace_root) {
    if (executable_name.empty()) {
        return std::nullopt;
    }
    // 1. Workspace-local tools first (e.g. project's node_modules/.bin or .venv/bin).
    if (!workspace_root.empty()) {
        const std::array<std::filesystem::path, 3> local_dirs{{
            workspace_root / "node_modules" / ".bin",
#ifdef _WIN32
            workspace_root / ".venv" / "Scripts",
            workspace_root / "venv" / "Scripts",
#else
            workspace_root / ".venv" / "bin",
            workspace_root / "venv" / "bin",
#endif
        }};
        for (const auto &d : local_dirs) {
            if (auto found = check_executable_in_dir(d, executable_name); found.has_value()) {
                return found;
            }
        }
    }
    // 2. Standard PATH lookup.
    if (auto on_path = find_executable_on_path(executable_name); on_path.has_value()) {
        return on_path;
    }
    // 3. Well-known system & user toolchain directories.
    for (const auto &dir : well_known_toolchain_dirs({})) {
        if (auto found = check_executable_in_dir(dir, executable_name); found.has_value()) {
            return found;
        }
    }
    return std::nullopt;
}

std::string detect_lsp_language_id(const std::filesystem::path &path) {
    const std::string ext = to_lower_ascii(path.extension().string());
    if (ext == ".c") {
        return "c";
    }
    if (ext == ".cpp" || ext == ".cc" || ext == ".cxx" || ext == ".hpp" || ext == ".hh" ||
        ext == ".hxx" || ext == ".h") {
        return "cpp";
    }
    if (ext == ".rs") {
        return "rust";
    }
    if (ext == ".py" || ext == ".pyi") {
        return "python";
    }
    if (ext == ".go") {
        return "go";
    }
    if (ext == ".ts" || ext == ".tsx") {
        return "typescript";
    }
    if (ext == ".js" || ext == ".jsx" || ext == ".mjs") {
        return "javascript";
    }
    if (ext == ".html" || ext == ".htm") {
        return "html";
    }
    if (ext == ".css" || ext == ".scss" || ext == ".less") {
        return "css";
    }
    if (ext == ".qml") {
        return "qml";
    }
    if (ext == ".kt" || ext == ".kts") {
        return "kotlin";
    }
    if (ext == ".java") {
        return "java";
    }
    return "";
}

std::optional<LanguageServerSpec> resolve_server_spec_for_language(
    std::string_view lsp_language_id, const std::filesystem::path &workspace_root) {
    if (lsp_language_id == "c" || lsp_language_id == "cpp") {
        if (const auto exe = discover_executable_smart("clangd", workspace_root); exe.has_value()) {
            const unsigned int jobs = std::clamp(std::thread::hardware_concurrency(), 2U, 8U);
            std::vector<std::string> args{
                "--background-index",
                "--background-index-priority=low",
                "--pch-storage=disk",
                "--clang-tidy=false",
                "--header-insertion=never",
                "--completion-style=bundled",
                "--limit-results=64",
                "-j=" + std::to_string(jobs),
                "--log=error",
            };
            if (const auto cc_dir = find_compile_commands_dir(workspace_root); cc_dir.has_value()) {
                args.push_back("--compile-commands-dir=" + cc_dir->string());
            }
            return LanguageServerSpec{"clangd", exe->string(), std::move(args)};
        }
        return std::nullopt;
    }
    if (lsp_language_id == "rust") {
        if (const auto exe = discover_executable_smart("rust-analyzer", workspace_root);
            exe.has_value()) {
            return LanguageServerSpec{"rust-analyzer", exe->string(), {}};
        }
        return std::nullopt;
    }
    if (lsp_language_id == "python") {
        if (const auto exe = discover_executable_smart("pyright-langserver", workspace_root);
            exe.has_value()) {
            return LanguageServerSpec{"pyright", exe->string(), {"--stdio"}};
        }
        if (const auto exe = discover_executable_smart("basedpyright-langserver", workspace_root);
            exe.has_value()) {
            return LanguageServerSpec{"pyright", exe->string(), {"--stdio"}};
        }
        if (const auto exe = discover_executable_smart("pylsp", workspace_root); exe.has_value()) {
            return LanguageServerSpec{"pyright", exe->string(), {}};
        }
        return std::nullopt;
    }
    if (lsp_language_id == "go") {
        if (const auto exe = discover_executable_smart("gopls", workspace_root); exe.has_value()) {
            return LanguageServerSpec{"gopls", exe->string(), {}};
        }
        return std::nullopt;
    }
    if (lsp_language_id == "typescript" || lsp_language_id == "javascript") {
        if (const auto exe =
                discover_executable_smart("typescript-language-server", workspace_root);
            exe.has_value()) {
            return LanguageServerSpec{"tsserver", exe->string(), {"--stdio"}};
        }
        return std::nullopt;
    }
    if (lsp_language_id == "html") {
        if (const auto exe =
                discover_executable_smart("vscode-html-language-server", workspace_root);
            exe.has_value()) {
            return LanguageServerSpec{"html-ls", exe->string(), {"--stdio"}};
        }
        return std::nullopt;
    }
    if (lsp_language_id == "css") {
        if (const auto exe =
                discover_executable_smart("vscode-css-language-server", workspace_root);
            exe.has_value()) {
            return LanguageServerSpec{"css-ls", exe->string(), {"--stdio"}};
        }
        return std::nullopt;
    }
    if (lsp_language_id == "qml") {
        if (const auto exe = discover_executable_smart("qmlls", workspace_root); exe.has_value()) {
            return LanguageServerSpec{"qmlls", exe->string(), {}};
        }
        if (const auto exe = discover_executable_smart("qmlls6", workspace_root); exe.has_value()) {
            return LanguageServerSpec{"qmlls", exe->string(), {}};
        }
        return std::nullopt;
    }
    if (lsp_language_id == "kotlin") {
        if (const auto exe = discover_executable_smart("kotlin-language-server", workspace_root);
            exe.has_value()) {
            return LanguageServerSpec{"kotlin-ls", exe->string(), {}};
        }
        return std::nullopt;
    }
    if (lsp_language_id == "java") {
        if (const auto exe = discover_executable_smart("jdtls", workspace_root); exe.has_value()) {
            return LanguageServerSpec{"jdtls", exe->string(), {}};
        }
        return std::nullopt;
    }
    return std::nullopt;
}

LspSessionManager::LspSessionManager(DiagnosticsCallback on_diagnostics)
    : m_on_diagnostics(std::move(on_diagnostics)) {}

LspSessionManager::~LspSessionManager() {
    ShutdownAll();
}

void LspSessionManager::SetWorkspaceRoot(const std::filesystem::path &workspace_root) {
    std::lock_guard lock(m_mutex);
    if (m_workspace_root == workspace_root) {
        return;
    }
    m_workspace_root = workspace_root;
    m_discovery_valid = false;
}

LspSessionManager::ServerSession *LspSessionManager::EnsureSessionForLanguage(
    std::string_view lsp_lang_id) {
    std::string_view key;
    if (lsp_lang_id == "c" || lsp_lang_id == "cpp") {
        key = "clangd";
    } else if (lsp_lang_id == "rust") {
        key = "rust-analyzer";
    } else if (lsp_lang_id == "python") {
        key = "pyright";
    } else if (lsp_lang_id == "typescript" || lsp_lang_id == "javascript") {
        key = "tsserver";
    } else if (lsp_lang_id == "html") {
        key = "html-ls";
    } else if (lsp_lang_id == "css") {
        key = "css-ls";
    } else if (lsp_lang_id == "go") {
        key = "gopls";
    } else if (lsp_lang_id == "qml") {
        key = "qmlls";
    } else if (lsp_lang_id == "kotlin") {
        key = "kotlin-ls";
    } else if (lsp_lang_id == "java") {
        key = "jdtls";
    } else {
        return nullptr;
    }
    if (m_disabled_servers.contains(std::string(key))) {
        return nullptr;
    }
    return EnsureSessionForKeyLocked(key);
}

LspSessionManager::ServerSession *LspSessionManager::EnsureSessionForKeyLocked(
    std::string_view server_key) {
    const std::string key(server_key);
    if (const auto it = m_sessions.find(key); it != m_sessions.end()) {
        if (it->second && it->second->m_client && !it->second->m_client->HasFailed()) {
            return it->second.get();
        }
        if (it->second && it->second->m_client) {
            m_archived_logs[key] = it->second->m_client->RecentLogs();
            m_archived_errors[key] = it->second->m_client->LastError();
        }
        m_sessions.erase(it);
    }

    const auto spec = BuildSpecForKeyLocked(key);
    if (!spec.has_value()) {
        return nullptr;
    }

    auto session = std::make_unique<ServerSession>();
    session->m_server_key = key;

    session->m_client = std::make_unique<LspClient>(m_store, m_on_diagnostics, [this, key]() {
        std::vector<PendingOpenDoc> to_flush;
        LspClient *client = nullptr;
        {
            std::lock_guard lock(m_mutex);
            if (const auto it = m_sessions.find(key); it != m_sessions.end()) {
                client = it->second->m_client.get();
                to_flush = std::move(it->second->m_pending_opens);
                it->second->m_pending_opens.clear();
            }
        }
        if (client != nullptr) {
            for (const auto &doc : to_flush) {
                client->DidOpen(doc.m_uri, doc.m_language_id, doc.m_version, doc.m_text);
            }
        }
    });

    const std::filesystem::path root =
        m_workspace_root.empty() ? std::filesystem::current_path() : m_workspace_root;
    const auto started = session->m_client->Start(
        uyawa::platform::ProcessConfig{
            .m_executable = spec->m_executable,
            .m_args = spec->m_args,
            .m_working_dir = root,
        },
        root);
    if (!started) {
        m_archived_logs[key] = session->m_client->RecentLogs();
        m_archived_errors[key] = session->m_client->LastError();
        return nullptr;
    }

    m_archived_errors.erase(key);
    auto *raw = session.get();
    m_sessions.emplace(key, std::move(session));
    return raw;
}

LspSessionManager::ServerSession *LspSessionManager::FindSessionForPath(
    const std::filesystem::path &path) {
    const std::string uri = file_path_to_uri(path);
    if (const auto it = m_uri_to_server_key.find(uri); it != m_uri_to_server_key.end()) {
        if (const auto sit = m_sessions.find(it->second); sit != m_sessions.end()) {
            return sit->second.get();
        }
    }
    return nullptr;
}

void LspSessionManager::NotifyOpen(const std::filesystem::path &path, std::int64_t version,
                                   std::string_view text) {
    const std::string lang_id = detect_lsp_language_id(path);
    if (lang_id.empty()) {
        return;
    }
    const std::string uri = file_path_to_uri(path);
    LspClient *ready_client = nullptr;
    {
        std::lock_guard lock(m_mutex);
        if (m_workspace_root.empty()) {
            // Walk upward from the file to locate the enclosing project root
            // (compile_commands/CMake/Cargo/.git).
            std::error_code ec;
            std::filesystem::path cur = path.parent_path();
            while (!cur.empty()) {
                if (find_compile_commands_dir(cur).has_value() ||
                    std::filesystem::is_regular_file(cur / "CMakeLists.txt", ec) ||
                    std::filesystem::is_regular_file(cur / "Cargo.toml", ec) ||
                    std::filesystem::exists(cur / ".git", ec)) {
                    m_workspace_root = cur;
                    break;
                }
                const auto parent = cur.parent_path();
                if (parent == cur) {
                    break;
                }
                cur = parent;
            }
        }
        auto *session = EnsureSessionForLanguage(lang_id);
        if (session == nullptr) {
            return;
        }
        m_uri_to_server_key[uri] = session->m_server_key;
        if (session->m_client->IsInitialized()) {
            ready_client = session->m_client.get();
        } else {
            session->m_pending_opens.push_back(
                PendingOpenDoc{uri, lang_id, version, std::string(text)});
        }
    }
    if (ready_client != nullptr) {
        ready_client->DidOpen(uri, lang_id, version, text);
    }
}

void LspSessionManager::NotifyChange(const std::filesystem::path &path, std::int64_t version,
                                     std::string_view full_text) {
    const std::string uri = file_path_to_uri(path);
    LspClient *ready_client = nullptr;
    {
        std::lock_guard lock(m_mutex);
        auto *session = FindSessionForPath(path);
        if (session == nullptr) {
            return;
        }
        if (session->m_client->IsInitialized()) {
            ready_client = session->m_client.get();
        } else {
            // Update queued DidOpen payload so the latest text is sent once initialized.
            for (auto &doc : session->m_pending_opens) {
                if (doc.m_uri == uri) {
                    doc.m_version = version;
                    doc.m_text.assign(full_text);
                    break;
                }
            }
        }
    }
    if (ready_client != nullptr) {
        ready_client->DidChangeFull(uri, version, full_text);
    }
}

void LspSessionManager::NotifySave(const std::filesystem::path &path) {
    const std::string uri = file_path_to_uri(path);
    LspClient *ready_client = nullptr;
    {
        std::lock_guard lock(m_mutex);
        auto *session = FindSessionForPath(path);
        if (session != nullptr && session->m_client->IsInitialized()) {
            ready_client = session->m_client.get();
        }
    }
    if (ready_client != nullptr) {
        ready_client->DidSave(uri);
    }
}

void LspSessionManager::NotifyClose(const std::filesystem::path &path) {
    const std::string uri = file_path_to_uri(path);
    LspClient *ready_client = nullptr;
    {
        std::lock_guard lock(m_mutex);
        auto *session = FindSessionForPath(path);
        if (session != nullptr && session->m_client->IsInitialized()) {
            ready_client = session->m_client.get();
        }
        m_uri_to_server_key.erase(uri);
    }
    if (ready_client != nullptr) {
        ready_client->DidClose(uri);
    }
}

bool LspSessionManager::RequestHover(const std::filesystem::path &path, uyawa::core::Utf16Point pos,
                                     HoverCallback callback) {
    const std::string uri = file_path_to_uri(path);
    LspClient *ready_client = nullptr;
    {
        std::lock_guard lock(m_mutex);
        auto *session = FindSessionForPath(path);
        if (session != nullptr && session->m_client->IsInitialized()) {
            ready_client = session->m_client.get();
        }
    }
    if (ready_client == nullptr) {
        return false;
    }
    (void)ready_client->RequestHover(uri, pos, std::move(callback));
    return true;
}

bool LspSessionManager::RequestDefinition(const std::filesystem::path &path,
                                          uyawa::core::Utf16Point pos,
                                          DefinitionCallback callback) {
    const std::string uri = file_path_to_uri(path);
    LspClient *ready_client = nullptr;
    {
        std::lock_guard lock(m_mutex);
        auto *session = FindSessionForPath(path);
        if (session != nullptr && session->m_client->IsInitialized()) {
            ready_client = session->m_client.get();
        }
    }
    if (ready_client == nullptr) {
        return false;
    }
    (void)ready_client->RequestDefinition(uri, pos, std::move(callback));
    return true;
}

bool LspSessionManager::RequestCompletion(const std::filesystem::path &path,
                                          uyawa::core::Utf16Point pos,
                                          CompletionCallback callback) {
    const std::string uri = file_path_to_uri(path);
    LspClient *ready_client = nullptr;
    {
        std::lock_guard lock(m_mutex);
        auto *session = FindSessionForPath(path);
        if (session != nullptr && session->m_client->IsInitialized()) {
            ready_client = session->m_client.get();
        }
    }
    if (ready_client == nullptr) {
        return false;
    }
    (void)ready_client->RequestCompletion(uri, pos, std::move(callback));
    return true;
}

std::vector<UnifiedDiagnostic> LspSessionManager::DiagnosticsForFile(
    const std::filesystem::path &path) const {
    return m_store.MergedForUri(file_path_to_uri(path));
}

std::vector<std::string> LspSessionManager::ActiveServerNames() const {
    std::lock_guard lock(m_mutex);
    std::vector<std::string> names;
    names.reserve(m_sessions.size());
    for (const auto &[key, _] : m_sessions) {
        names.push_back(key);
    }
    std::sort(names.begin(), names.end());
    return names;
}

namespace {
struct KnownServerEntry {
    const char *m_language_name;
    const char *m_server_key;
    const char *m_primary_binary;
    const char *m_fallback_binary_1;
    const char *m_fallback_binary_2;
    const char *m_file_extensions;
};

constexpr std::array<KnownServerEntry, 10> kKnownServers{{
    {"C / C++", "clangd", "clangd", nullptr, nullptr, ".c .h .cpp .hpp .cc .cxx"},
    {"Rust", "rust-analyzer", "rust-analyzer", nullptr, nullptr, ".rs"},
    {"Python", "pyright", "pyright-langserver", "basedpyright-langserver", "pylsp", ".py .pyi"},
    {"TypeScript / JS", "tsserver", "typescript-language-server", nullptr, nullptr,
     ".ts .tsx .js .jsx .mjs"},
    {"HTML", "html-ls", "vscode-html-language-server", nullptr, nullptr, ".html .htm"},
    {"CSS / SCSS", "css-ls", "vscode-css-language-server", nullptr, nullptr, ".css .scss .less"},
    {"Go", "gopls", "gopls", nullptr, nullptr, ".go"},
    {"Qt / QML", "qmlls", "qmlls", "qmlls6", nullptr, ".qml"},
    {"Kotlin", "kotlin-ls", "kotlin-language-server", nullptr, nullptr, ".kt .kts"},
    {"Java", "jdtls", "jdtls", nullptr, nullptr, ".java"},
}};

[[nodiscard]] const KnownServerEntry *known_server_for_language_id(
    std::string_view lsp_lang_id) noexcept {
    if (lsp_lang_id == "c" || lsp_lang_id == "cpp") {
        return &kKnownServers[0];
    }
    if (lsp_lang_id == "rust") {
        return &kKnownServers[1];
    }
    if (lsp_lang_id == "python") {
        return &kKnownServers[2];
    }
    if (lsp_lang_id == "typescript" || lsp_lang_id == "javascript") {
        return &kKnownServers[3];
    }
    if (lsp_lang_id == "html") {
        return &kKnownServers[4];
    }
    if (lsp_lang_id == "css") {
        return &kKnownServers[5];
    }
    if (lsp_lang_id == "go") {
        return &kKnownServers[6];
    }
    if (lsp_lang_id == "qml") {
        return &kKnownServers[7];
    }
    if (lsp_lang_id == "kotlin") {
        return &kKnownServers[8];
    }
    if (lsp_lang_id == "java") {
        return &kKnownServers[9];
    }
    return nullptr;
}

[[nodiscard]] const KnownServerEntry *known_server_for_key(std::string_view server_key) noexcept {
    for (const auto &entry : kKnownServers) {
        if (entry.m_server_key == server_key) {
            return &entry;
        }
    }
    return nullptr;
}

struct InstallCommands {
    std::string m_primary;
    std::vector<std::string> m_others;
};

[[nodiscard]] InstallCommands detect_install_commands(std::string_view server_key) {
#ifdef _WIN32
    const bool has_pnpm = find_executable_on_path("pnpm").has_value();
    const bool has_scoop = find_executable_on_path("scoop").has_value();
    const bool has_winget = find_executable_on_path("winget").has_value();
    const std::string npm_cmd = has_pnpm ? "pnpm add -g " : "npm install -g ";
    if (server_key == "clangd") {
        return {has_winget ? "winget install LLVM.LLVM" : "scoop install llvm",
                {"scoop install llvm", "winget install LLVM.LLVM"}};
    }
    if (server_key == "rust-analyzer") {
        return {"rustup component add rust-analyzer", {"winget install Rustlang.Rustup"}};
    }
    if (server_key == "pyright") {
        return {npm_cmd + "pyright", {"pip install pyright", "pip install basedpyright"}};
    }
    if (server_key == "tsserver") {
        return {npm_cmd + "typescript-language-server typescript",
                {"npm install -g typescript-language-server typescript"}};
    }
    if (server_key == "html-ls" || server_key == "css-ls") {
        return {npm_cmd + "vscode-langservers-extracted",
                {"npm install -g vscode-langservers-extracted"}};
    }
    if (server_key == "gopls") {
        return {"go install golang.org/x/tools/gopls@latest", {"scoop install gopls"}};
    }
    if (server_key == "qmlls") {
        return {"Install Qt 6 Language Server via Qt Maintenance Tool",
                {"aqt install-qt windows desktop 6.8.0"}};
    }
    if (server_key == "kotlin-ls") {
        return {has_scoop ? "scoop install kotlin-language-server"
                          : "Download kotlin-language-server from GitHub releases",
                {"scoop install kotlin-language-server"}};
    }
    if (server_key == "jdtls") {
        return {has_scoop ? "scoop install jdtls" : "winget install EclipseAdoptium.Temurin.21.JDK",
                {"scoop install jdtls"}};
    }
    return {"", {}};
#else
    const bool has_pacman = find_executable_on_path("pacman").has_value();
    const bool has_paru = find_executable_on_path("paru").has_value();
    const bool has_yay = find_executable_on_path("yay").has_value();
    const bool has_apt = find_executable_on_path("apt").has_value();
    const bool has_dnf = find_executable_on_path("dnf").has_value();
    const bool has_brew = find_executable_on_path("brew").has_value();
    const bool has_pnpm = find_executable_on_path("pnpm").has_value();
    const std::string npm_cmd = has_pnpm ? "pnpm add -g " : "npm install -g ";
    const std::string aur_helper = has_paru ? "paru -S " : (has_yay ? "yay -S " : "");

    if (server_key == "clangd") {
        if (has_pacman) {
            return {"sudo pacman -S clang", {"brew install llvm"}};
        }
        if (has_apt) {
            return {"sudo apt install clangd", {"brew install llvm"}};
        }
        if (has_dnf) {
            return {"sudo dnf install clang-tools-extra", {"brew install llvm"}};
        }
        return {has_brew ? "brew install llvm" : "Install clang / clangd via your package manager",
                {"sudo pacman -S clang", "sudo apt install clangd"}};
    }
    if (server_key == "rust-analyzer") {
        if (has_pacman) {
            return {"rustup component add rust-analyzer", {"sudo pacman -S rust-analyzer"}};
        }
        return {"rustup component add rust-analyzer", {"brew install rust-analyzer"}};
    }
    if (server_key == "pyright") {
        if (has_pacman) {
            return {"sudo pacman -S pyright",
                    {npm_cmd + "pyright", "pipx install basedpyright", "pip install pyright"}};
        }
        return {npm_cmd + "pyright", {"pipx install basedpyright", "pip install pyright"}};
    }
    if (server_key == "tsserver") {
        return {npm_cmd + "typescript-language-server typescript",
                {"npm install -g typescript-language-server typescript",
                 "sudo pacman -S typescript-language-server"}};
    }
    if (server_key == "html-ls" || server_key == "css-ls") {
        return {npm_cmd + "vscode-langservers-extracted",
                {"npm install -g vscode-langservers-extracted"}};
    }
    if (server_key == "gopls") {
        if (has_pacman) {
            return {"sudo pacman -S gopls", {"go install golang.org/x/tools/gopls@latest"}};
        }
        return {"go install golang.org/x/tools/gopls@latest", {"brew install gopls"}};
    }
    if (server_key == "qmlls") {
        if (has_pacman) {
            return {"sudo pacman -S qt6-languageserver", {"sudo pacman -S qt6-declarative"}};
        }
        if (has_apt) {
            return {"sudo apt install qt6-qmlls", {}};
        }
        if (has_dnf) {
            return {"sudo dnf install qt6-qtdeclarative-devel", {}};
        }
        return {"Install qt6-languageserver via your package manager",
                {"sudo pacman -S qt6-languageserver", "sudo apt install qt6-qmlls"}};
    }
    if (server_key == "kotlin-ls") {
        if (!aur_helper.empty()) {
            return {aur_helper + "kotlin-language-server", {"brew install kotlin-language-server"}};
        }
        if (has_brew) {
            return {"brew install kotlin-language-server", {}};
        }
        return {"Install kotlin-language-server (AUR or GitHub releases)",
                {"yay -S kotlin-language-server", "brew install kotlin-language-server"}};
    }
    if (server_key == "jdtls") {
        if (!aur_helper.empty()) {
            return {aur_helper + "jdtls", {"brew install jdtls"}};
        }
        if (has_brew) {
            return {"brew install jdtls", {}};
        }
        return {"Install jdtls from AUR (e.g. yay -S jdtls) or download.eclipse.org/jdtls",
                {"yay -S jdtls", "paru -S jdtls", "brew install jdtls"}};
    }
    return {"", {}};
#endif
}

[[nodiscard]] std::string workspace_health_for_server(std::string_view server_key,
                                                      const std::filesystem::path &workspace_root) {
    if (workspace_root.empty()) {
        return "No workspace folder open";
    }
    std::error_code ec;
    if (server_key == "clangd") {
        if (const auto cc = find_compile_commands_dir(workspace_root); cc.has_value()) {
            const auto rel =
                std::filesystem::relative(*cc / "compile_commands.json", workspace_root, ec);
            return "compile_commands.json: Found (" + (ec ? cc->string() : rel.generic_string()) +
                   ")";
        }
        return "compile_commands.json: Not found (run CMake with "
               "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON)";
    }
    if (server_key == "rust-analyzer") {
        if (std::filesystem::is_regular_file(workspace_root / "Cargo.toml", ec)) {
            return "Cargo.toml: Found";
        }
        return "Cargo.toml: Not found in workspace root";
    }
    if (server_key == "tsserver") {
        if (std::filesystem::is_regular_file(workspace_root / "tsconfig.json", ec)) {
            return "tsconfig.json: Found";
        }
        if (std::filesystem::is_regular_file(workspace_root / "package.json", ec)) {
            return "package.json: Found";
        }
        return "No tsconfig.json / package.json (single-file mode)";
    }
    if (server_key == "pyright") {
        if (std::filesystem::is_regular_file(workspace_root / "pyproject.toml", ec)) {
            return "pyproject.toml: Found";
        }
        if (std::filesystem::is_directory(workspace_root / ".venv", ec)) {
            return ".venv: Found";
        }
        return "No pyproject.toml / .venv (using system Python)";
    }
    if (server_key == "gopls") {
        return std::filesystem::is_regular_file(workspace_root / "go.mod", ec)
                   ? "go.mod: Found"
                   : "go.mod: Not found in workspace root";
    }
    return "Workspace: " + workspace_root.filename().string();
}

}  // namespace

void LspSessionManager::RefreshDiscoveryCacheLocked() const {
    m_discovery_cache.clear();
    std::error_code ec;
    for (const auto &entry : kKnownServers) {
        CachedDiscovery disc;
        disc.m_binary_name = entry.m_primary_binary;

        // 1. User custom path override.
        if (const auto cit = m_custom_paths.find(entry.m_server_key);
            cit != m_custom_paths.end() && !cit->second.empty()) {
            const std::filesystem::path p(cit->second);
            if (std::filesystem::is_regular_file(p, ec) && !ec) {
                disc.m_installed = true;
                disc.m_resolved_path = p.string();
                disc.m_binary_name = p.filename().string();
                m_discovery_cache.emplace(entry.m_server_key, std::move(disc));
                continue;
            }
            ec.clear();
        }

        // 2. Smart multi-location discovery (workspace -> PATH -> toolchain dirs).
        if (const auto exe = discover_executable_smart(entry.m_primary_binary, m_workspace_root);
            exe.has_value()) {
            disc.m_installed = true;
            disc.m_resolved_path = exe->string();
        } else if (entry.m_fallback_binary_1 != nullptr) {
            if (const auto fb1 =
                    discover_executable_smart(entry.m_fallback_binary_1, m_workspace_root);
                fb1.has_value()) {
                disc.m_installed = true;
                disc.m_binary_name = entry.m_fallback_binary_1;
                disc.m_resolved_path = fb1->string();
            } else if (entry.m_fallback_binary_2 != nullptr) {
                if (const auto fb2 =
                        discover_executable_smart(entry.m_fallback_binary_2, m_workspace_root);
                    fb2.has_value()) {
                    disc.m_installed = true;
                    disc.m_binary_name = entry.m_fallback_binary_2;
                    disc.m_resolved_path = fb2->string();
                }
            }
        }
        m_discovery_cache.emplace(entry.m_server_key, std::move(disc));
    }
    m_discovery_valid = true;
}

std::optional<LanguageServerSpec> LspSessionManager::BuildSpecForKeyLocked(
    std::string_view server_key) const {
    if (!m_discovery_valid) {
        RefreshDiscoveryCacheLocked();
    }
    const auto dit = m_discovery_cache.find(std::string(server_key));
    if (dit == m_discovery_cache.end() || !dit->second.m_installed ||
        dit->second.m_resolved_path.empty()) {
        return std::nullopt;
    }

    const std::string &exe = dit->second.m_resolved_path;
    const std::string &bin = dit->second.m_binary_name;
    std::vector<std::string> args;
    if (server_key == "clangd") {
        const unsigned int jobs = std::clamp(std::thread::hardware_concurrency(), 2U, 8U);
        args = {
            "--background-index", "--background-index-priority=low", "--pch-storage=disk",
            "--clang-tidy=false", "--header-insertion=never",        "--completion-style=bundled",
            "--limit-results=64", "-j=" + std::to_string(jobs),      "--log=error",
        };
        if (const auto cc_dir = find_compile_commands_dir(m_workspace_root); cc_dir.has_value()) {
            args.push_back("--compile-commands-dir=" + cc_dir->string());
        }
    } else if (server_key == "tsserver" || server_key == "html-ls" || server_key == "css-ls" ||
               (server_key == "pyright" && bin.find("pylsp") == std::string::npos)) {
        args = {"--stdio"};
    }
    return LanguageServerSpec{std::string(server_key), exe, std::move(args)};
}

std::vector<LanguageServerStatus> LspSessionManager::InspectLanguageServers() const {
    std::lock_guard lock(m_mutex);
    if (!m_discovery_valid) {
        RefreshDiscoveryCacheLocked();
    }

    std::vector<LanguageServerStatus> out;
    out.reserve(kKnownServers.size());
    for (const auto &entry : kKnownServers) {
        LanguageServerStatus status;
        status.m_language_name = entry.m_language_name;
        status.m_server_key = entry.m_server_key;
        status.m_binary_name = entry.m_primary_binary;
        status.m_file_extensions = entry.m_file_extensions;
        status.m_workspace_health =
            workspace_health_for_server(entry.m_server_key, m_workspace_root);
        status.m_disabled = m_disabled_servers.contains(entry.m_server_key);
        if (const auto cit = m_custom_paths.find(entry.m_server_key); cit != m_custom_paths.end()) {
            status.m_custom_path = cit->second;
        }

        const auto cmds = detect_install_commands(entry.m_server_key);
        status.m_install_hint = cmds.m_primary;
        status.m_other_install_options = cmds.m_others;

        if (const auto dit = m_discovery_cache.find(entry.m_server_key);
            dit != m_discovery_cache.end()) {
            status.m_installed = dit->second.m_installed;
            status.m_binary_name = dit->second.m_binary_name;
            status.m_resolved_path = dit->second.m_resolved_path;
        }

        // Count open documents bound to this server.
        for (const auto &[_, skey] : m_uri_to_server_key) {
            if (skey == entry.m_server_key) {
                ++status.m_open_doc_count;
            }
        }

        if (const auto sit = m_sessions.find(entry.m_server_key);
            sit != m_sessions.end() && sit->second && sit->second->m_client) {
            const auto &client = *sit->second->m_client;
            status.m_server_version = client.ServerVersion();
            status.m_last_error = client.LastError();
            if (client.HasFailed() || !client.IsRunning()) {
                status.m_running = false;
                status.m_state = ServerState::FAILED;
            } else {
                status.m_running = true;
                status.m_pid = client.Pid();
                status.m_state = ServerState::RUNNING;
            }
        } else if (const auto eit = m_archived_errors.find(entry.m_server_key);
                   eit != m_archived_errors.end() && !eit->second.empty()) {
            status.m_last_error = eit->second;
            status.m_state = ServerState::FAILED;
        } else if (status.m_disabled) {
            status.m_state = ServerState::DISABLED;
        } else if (status.m_installed) {
            status.m_state = ServerState::AVAILABLE;
        } else {
            status.m_state = ServerState::NOT_INSTALLED;
        }

        out.push_back(std::move(status));
    }
    return out;
}

std::optional<LanguageServerStatus> LspSessionManager::MissingServerForFile(
    const std::filesystem::path &path) const {
    const std::string lang_id = detect_lsp_language_id(path);
    if (lang_id.empty()) {
        return std::nullopt;
    }
    const KnownServerEntry *entry = known_server_for_language_id(lang_id);
    if (entry == nullptr) {
        return std::nullopt;
    }
    std::lock_guard lock(m_mutex);
    if (m_disabled_servers.contains(entry->m_server_key)) {
        return std::nullopt;
    }
    if (!m_discovery_valid) {
        RefreshDiscoveryCacheLocked();
    }
    if (const auto dit = m_discovery_cache.find(entry->m_server_key);
        dit != m_discovery_cache.end() && dit->second.m_installed) {
        return std::nullopt;
    }

    LanguageServerStatus missing;
    missing.m_language_name = entry->m_language_name;
    missing.m_server_key = entry->m_server_key;
    missing.m_binary_name = entry->m_primary_binary;
    missing.m_file_extensions = entry->m_file_extensions;
    const auto cmds = detect_install_commands(entry->m_server_key);
    missing.m_install_hint = cmds.m_primary;
    missing.m_other_install_options = cmds.m_others;
    missing.m_state = ServerState::NOT_INSTALLED;
    missing.m_installed = false;
    missing.m_running = false;
    return missing;
}

std::optional<std::string> LspSessionManager::ServerKeyForFile(
    const std::filesystem::path &path) const {
    const std::string lang_id = detect_lsp_language_id(path);
    if (lang_id.empty()) {
        return std::nullopt;
    }
    if (const KnownServerEntry *entry = known_server_for_language_id(lang_id); entry != nullptr) {
        return std::string(entry->m_server_key);
    }
    return std::nullopt;
}

std::optional<std::string> LspSessionManager::ServerKeyForDisplayLanguage(
    std::string_view display_language) const {
    const std::string lower = to_lower_ascii(display_language);
    if (lower == "c" || lower == "c++" || lower == "c / c++" || lower == "cpp") {
        return std::string("clangd");
    }
    if (lower == "rust") {
        return std::string("rust-analyzer");
    }
    if (lower == "python") {
        return std::string("pyright");
    }
    if (lower == "javascript" || lower == "typescript" || lower == "tsx" || lower == "jsx") {
        return std::string("tsserver");
    }
    if (lower == "html") {
        return std::string("html-ls");
    }
    if (lower == "css" || lower == "scss" || lower == "less") {
        return std::string("css-ls");
    }
    if (lower == "go") {
        return std::string("gopls");
    }
    if (lower == "qml" || lower == "qt / qml") {
        return std::string("qmlls");
    }
    if (lower == "kotlin") {
        return std::string("kotlin-ls");
    }
    if (lower == "java") {
        return std::string("jdtls");
    }
    return std::nullopt;
}

bool LspSessionManager::StartServer(std::string_view server_key) {
    if (known_server_for_key(server_key) == nullptr) {
        return false;
    }
    std::lock_guard lock(m_mutex);
    return EnsureSessionForKeyLocked(server_key) != nullptr;
}

void LspSessionManager::StopServer(std::string_view server_key) {
    std::unique_ptr<ServerSession> stopped;
    const std::string key(server_key);
    {
        std::lock_guard lock(m_mutex);
        if (const auto it = m_sessions.find(key); it != m_sessions.end()) {
            stopped = std::move(it->second);
            m_sessions.erase(it);
        }
        m_archived_errors.erase(key);
        for (auto it = m_uri_to_server_key.begin(); it != m_uri_to_server_key.end();) {
            if (it->second == key) {
                it = m_uri_to_server_key.erase(it);
            } else {
                ++it;
            }
        }
    }
    if (stopped && stopped->m_client) {
        stopped->m_client->Shutdown();
        std::lock_guard lock(m_mutex);
        m_archived_logs[key] = stopped->m_client->RecentLogs();
    }
}

bool LspSessionManager::RestartServer(std::string_view server_key) {
    StopServer(server_key);
    return StartServer(server_key);
}

void LspSessionManager::RescanServers() {
    std::lock_guard lock(m_mutex);
    m_discovery_valid = false;
    RefreshDiscoveryCacheLocked();
}

void LspSessionManager::SetCustomServerPath(std::string_view server_key, std::string custom_path) {
    std::lock_guard lock(m_mutex);
    const std::string key(server_key);
    if (custom_path.empty()) {
        m_custom_paths.erase(key);
    } else {
        m_custom_paths[key] = std::move(custom_path);
    }
    m_discovery_valid = false;
}

void LspSessionManager::SetServerDisabled(std::string_view server_key, bool disabled) {
    const std::string key(server_key);
    if (disabled) {
        StopServer(key);
        std::lock_guard lock(m_mutex);
        m_disabled_servers.insert(key);
    } else {
        std::lock_guard lock(m_mutex);
        m_disabled_servers.erase(key);
    }
}

void LspSessionManager::ApplyServerPreferences(
    const std::unordered_map<std::string, std::string> &custom_paths,
    const std::vector<std::string> &disabled_servers) {
    std::lock_guard lock(m_mutex);
    m_custom_paths = custom_paths;
    m_disabled_servers.clear();
    for (const auto &k : disabled_servers) {
        m_disabled_servers.insert(k);
    }
    m_discovery_valid = false;
}

std::vector<std::string> LspSessionManager::ServerLogs(std::string_view server_key) const {
    std::lock_guard lock(m_mutex);
    const std::string key(server_key);
    if (const auto it = m_sessions.find(key);
        it != m_sessions.end() && it->second && it->second->m_client) {
        return it->second->m_client->RecentLogs();
    }
    if (const auto ait = m_archived_logs.find(key); ait != m_archived_logs.end()) {
        return ait->second;
    }
    return {};
}

void LspSessionManager::ShutdownAll() {
    std::unordered_map<std::string, std::unique_ptr<ServerSession>> sessions;
    {
        std::lock_guard lock(m_mutex);
        sessions = std::move(m_sessions);
        m_sessions.clear();
        m_uri_to_server_key.clear();
    }
    for (auto &[_, s] : sessions) {
        if (s && s->m_client) {
            s->m_client->Shutdown();
        }
    }
}

}  // namespace uyawa::lsp
