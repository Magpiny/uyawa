// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/lsp/lsp_session_manager.hpp
// Purpose:     Multi-language LSP session manager (clangd, rust-analyzer, etc.)
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "uyawa/lsp/lsp_client.hpp"

namespace uyawa::lsp {

/// @brief Specification for an external language server binary.
struct LanguageServerSpec {
    std::string m_server_key;
    std::string m_executable;
    std::vector<std::string> m_args;
};

/// @brief Searches system PATH for an executable binary.
[[nodiscard]] std::optional<std::filesystem::path> find_executable_on_path(
    std::string_view executable_name);

/// @brief Maps a file extension / language ID to a language server spec (clangd, rust-analyzer...).
[[nodiscard]] std::optional<LanguageServerSpec> resolve_server_spec_for_language(
    std::string_view lsp_language_id, const std::filesystem::path &workspace_root);

/// @brief Maps a file path to its standard LSP `languageId` string (e.g. "cpp", "rust", "python").
[[nodiscard]] std::string detect_lsp_language_id(const std::filesystem::path &path);

/// @brief Manages per-language LspClient instances, queued DidOpen handshakes & diagnostics.
class LspSessionManager {
   public:
    explicit LspSessionManager(DiagnosticsCallback on_diagnostics = {});
    ~LspSessionManager();

    LspSessionManager(const LspSessionManager &) = delete;
    LspSessionManager &operator=(const LspSessionManager &) = delete;
    LspSessionManager(LspSessionManager &&) = delete;
    LspSessionManager &operator=(LspSessionManager &&) = delete;

    void SetWorkspaceRoot(const std::filesystem::path &workspace_root);

    void NotifyOpen(const std::filesystem::path &path, std::int64_t version, std::string_view text);
    void NotifyChange(const std::filesystem::path &path, std::int64_t version,
                      std::string_view full_text);
    void NotifySave(const std::filesystem::path &path);
    void NotifyClose(const std::filesystem::path &path);

    bool RequestHover(const std::filesystem::path &path, uyawa::core::Utf16Point pos,
                      HoverCallback callback);
    bool RequestDefinition(const std::filesystem::path &path, uyawa::core::Utf16Point pos,
                           DefinitionCallback callback);
    bool RequestCompletion(const std::filesystem::path &path, uyawa::core::Utf16Point pos,
                           CompletionCallback callback);

    [[nodiscard]] std::vector<UnifiedDiagnostic> DiagnosticsForFile(
        const std::filesystem::path &path) const;
    [[nodiscard]] std::vector<std::string> ActiveServerNames() const;
    [[nodiscard]] DiagnosticsStore &Store() noexcept { return m_store; }

    void ShutdownAll();

   private:
    struct PendingOpenDoc {
        std::string m_uri;
        std::string m_language_id;
        std::int64_t m_version{1};
        std::string m_text;
    };

    struct ServerSession {
        std::string m_server_key;
        std::unique_ptr<LspClient> m_client;
        std::vector<PendingOpenDoc> m_pending_opens;
    };

    ServerSession *EnsureSessionForLanguage(std::string_view lsp_lang_id);
    ServerSession *FindSessionForPath(const std::filesystem::path &path);

    DiagnosticsStore m_store;
    DiagnosticsCallback m_on_diagnostics;
    std::filesystem::path m_workspace_root;
    mutable std::mutex m_mutex;
    std::unordered_map<std::string, std::unique_ptr<ServerSession>> m_sessions;
    std::unordered_map<std::string, std::string> m_uri_to_server_key;
};

}  // namespace uyawa::lsp
