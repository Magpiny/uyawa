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
#include <unordered_set>
#include <vector>

#include "uyawa/lsp/lsp_client.hpp"

namespace uyawa::lsp {

/// @brief Specification for an external language server binary.
struct LanguageServerSpec {
    std::string m_server_key;
    std::string m_executable;
    std::vector<std::string> m_args;
};

/// @brief Lifecycle state of a language server for UI grouping & status badges.
enum class ServerState : std::uint8_t {
    FAILED = 0,
    RUNNING = 1,
    AVAILABLE = 2,
    NOT_INSTALLED = 3,
    DISABLED = 4,
};

/// @brief Runtime discovery, health & lifecycle status for a language server.
struct LanguageServerStatus {
    std::string m_language_name;
    std::string m_server_key;
    std::string m_binary_name;
    std::string m_file_extensions;
    std::string m_install_hint;
    std::vector<std::string> m_other_install_options;
    std::string m_resolved_path;
    std::string m_custom_path;
    std::string m_server_version;
    std::string m_last_error;
    std::string m_workspace_health;
    std::uint64_t m_pid{0U};
    std::size_t m_open_doc_count{0U};
    ServerState m_state{ServerState::NOT_INSTALLED};
    bool m_installed{false};
    bool m_running{false};
    bool m_disabled{false};
};

/// @brief Searches system PATH plus well-known toolchain directories for an executable binary.
[[nodiscard]] std::optional<std::filesystem::path> find_executable_on_path(
    std::string_view executable_name);

/// @brief Searches custom override, workspace-local bins, PATH, and toolchain locations.
[[nodiscard]] std::optional<std::filesystem::path> discover_executable_smart(
    std::string_view executable_name, const std::filesystem::path &workspace_root = {});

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
    [[nodiscard]] std::vector<LanguageServerStatus> InspectLanguageServers() const;
    [[nodiscard]] std::optional<LanguageServerStatus> MissingServerForFile(
        const std::filesystem::path &path) const;
    [[nodiscard]] std::optional<std::string> ServerKeyForFile(
        const std::filesystem::path &path) const;
    [[nodiscard]] std::optional<std::string> ServerKeyForDisplayLanguage(
        std::string_view display_language) const;

    /// @brief Per-server lifecycle & configuration controls.
    bool StartServer(std::string_view server_key);
    void StopServer(std::string_view server_key);
    bool RestartServer(std::string_view server_key);
    void RescanServers();
    void SetCustomServerPath(std::string_view server_key, std::string custom_path);
    void SetServerDisabled(std::string_view server_key, bool disabled);
    void ApplyServerPreferences(const std::unordered_map<std::string, std::string> &custom_paths,
                                const std::vector<std::string> &disabled_servers);
    [[nodiscard]] std::vector<std::string> ServerLogs(std::string_view server_key) const;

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

    struct CachedDiscovery {
        std::string m_binary_name;
        std::string m_resolved_path;
        bool m_installed{false};
    };

    void RefreshDiscoveryCacheLocked() const;
    ServerSession *EnsureSessionForLanguage(std::string_view lsp_lang_id);
    ServerSession *EnsureSessionForKeyLocked(std::string_view server_key);
    ServerSession *FindSessionForPath(const std::filesystem::path &path);
    [[nodiscard]] std::optional<LanguageServerSpec> BuildSpecForKeyLocked(
        std::string_view server_key) const;

    DiagnosticsStore m_store;
    DiagnosticsCallback m_on_diagnostics;
    std::filesystem::path m_workspace_root;
    mutable std::mutex m_mutex;
    std::unordered_map<std::string, std::unique_ptr<ServerSession>> m_sessions;
    std::unordered_map<std::string, std::string> m_uri_to_server_key;
    std::unordered_map<std::string, std::string> m_custom_paths;
    std::unordered_set<std::string> m_disabled_servers;
    std::unordered_map<std::string, std::vector<std::string>> m_archived_logs;
    std::unordered_map<std::string, std::string> m_archived_errors;
    mutable std::unordered_map<std::string, CachedDiscovery> m_discovery_cache;
    mutable bool m_discovery_valid{false};
};

}  // namespace uyawa::lsp
