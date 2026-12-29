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
    std::error_code ec;
    while (pos <= paths.size()) {
        const std::size_t next = paths.find(kSep, pos);
        const std::size_t len =
            (next == std::string_view::npos) ? (paths.size() - pos) : (next - pos);
        if (len > 0U) {
            const std::filesystem::path dir(paths.substr(pos, len));
            const std::filesystem::path candidate = dir / executable_name;
            if (std::filesystem::is_regular_file(candidate, ec) && !ec) {
                return candidate;
            }
#ifdef _WIN32
            for (const std::string_view suffix : {".exe", ".cmd", ".bat"}) {
                const std::filesystem::path win_cand =
                    dir / (std::string(executable_name) + std::string(suffix));
                if (std::filesystem::is_regular_file(win_cand, ec) && !ec) {
                    return win_cand;
                }
                ec.clear();
            }
#endif
        }
        if (next == std::string_view::npos) {
            break;
        }
        pos = next + 1U;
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
        if (const auto exe = find_executable_on_path("clangd"); exe.has_value()) {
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
        if (const auto exe = find_executable_on_path("rust-analyzer"); exe.has_value()) {
            return LanguageServerSpec{"rust-analyzer", exe->string(), {}};
        }
        return std::nullopt;
    }
    if (lsp_language_id == "python") {
        if (const auto exe = find_executable_on_path("pyright-langserver"); exe.has_value()) {
            return LanguageServerSpec{"pyright", exe->string(), {"--stdio"}};
        }
        if (const auto exe = find_executable_on_path("pylsp"); exe.has_value()) {
            return LanguageServerSpec{"pylsp", exe->string(), {}};
        }
        return std::nullopt;
    }
    if (lsp_language_id == "go") {
        if (const auto exe = find_executable_on_path("gopls"); exe.has_value()) {
            return LanguageServerSpec{"gopls", exe->string(), {}};
        }
        return std::nullopt;
    }
    if (lsp_language_id == "typescript" || lsp_language_id == "javascript") {
        if (const auto exe = find_executable_on_path("typescript-language-server");
            exe.has_value()) {
            return LanguageServerSpec{"tsserver", exe->string(), {"--stdio"}};
        }
        return std::nullopt;
    }
    if (lsp_language_id == "html") {
        if (const auto exe = find_executable_on_path("vscode-html-language-server");
            exe.has_value()) {
            return LanguageServerSpec{"html-ls", exe->string(), {"--stdio"}};
        }
        return std::nullopt;
    }
    if (lsp_language_id == "css") {
        if (const auto exe = find_executable_on_path("vscode-css-language-server");
            exe.has_value()) {
            return LanguageServerSpec{"css-ls", exe->string(), {"--stdio"}};
        }
        return std::nullopt;
    }
    if (lsp_language_id == "qml") {
        if (const auto exe = find_executable_on_path("qmlls"); exe.has_value()) {
            return LanguageServerSpec{"qmlls", exe->string(), {}};
        }
        return std::nullopt;
    }
    if (lsp_language_id == "kotlin") {
        if (const auto exe = find_executable_on_path("kotlin-language-server"); exe.has_value()) {
            return LanguageServerSpec{"kotlin-ls", exe->string(), {}};
        }
        return std::nullopt;
    }
    if (lsp_language_id == "java") {
        if (const auto exe = find_executable_on_path("jdtls"); exe.has_value()) {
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
}

LspSessionManager::ServerSession *LspSessionManager::EnsureSessionForLanguage(
    std::string_view lsp_lang_id) {
    const auto spec = resolve_server_spec_for_language(lsp_lang_id, m_workspace_root);
    if (!spec.has_value()) {
        return nullptr;
    }
    if (const auto it = m_sessions.find(spec->m_server_key); it != m_sessions.end()) {
        return it->second.get();
    }

    auto session = std::make_unique<ServerSession>();
    session->m_server_key = spec->m_server_key;
    const std::string key = spec->m_server_key;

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
        return nullptr;
    }

    auto *raw = session.get();
    m_sessions.emplace(spec->m_server_key, std::move(session));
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
