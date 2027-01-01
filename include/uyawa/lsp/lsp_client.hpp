// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/lsp/lsp_client.hpp
// Purpose:     Native C++23 async LSP 3.17 client over stdio std::jthread pipes
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <atomic>
#include <cstdint>
#include <deque>
#include <expected>
#include <filesystem>
#include <functional>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

#include "uyawa/core/edit_event.hpp"
#include "uyawa/lsp/i_intelligence_provider.hpp"
#include "uyawa/lsp/json_rpc_transport.hpp"
#include "uyawa/platform/process_spawner.hpp"

namespace uyawa::lsp {

using CompletionCallback = std::function<void(std::vector<CompletionItem>)>;
using HoverCallback = std::function<void(HoverInfo)>;
using DefinitionCallback = std::function<void(std::vector<Location>)>;
using DiagnosticsCallback = std::function<void(const std::string &uri)>;
using InitializedCallback = std::function<void()>;

/// @brief Non-blocking native C++23 Microsoft LSP 3.17 client (clangd, pyright, rust-analyzer...).
///
/// Spawns the language server over redirected stdio pipes and runs a dedicated reader
/// std::jthread with cooperative cancellation, routing diagnostics to DiagnosticsStore.
class LspClient {
   public:
    explicit LspClient(DiagnosticsStore &diagnostics_store, DiagnosticsCallback on_diagnostics = {},
                       InitializedCallback on_initialized = {});
    ~LspClient();

    LspClient(const LspClient &) = delete;
    LspClient &operator=(const LspClient &) = delete;
    LspClient(LspClient &&) = delete;
    LspClient &operator=(LspClient &&) = delete;

    [[nodiscard]] auto Start(const uyawa::platform::ProcessConfig &server_config,
                             const std::filesystem::path &workspace_root)
        -> std::expected<void, LspError>;

    void Shutdown();

    void DidOpen(std::string_view uri, std::string_view language_id, std::int64_t version,
                 std::string_view text);
    void DidChangeIncremental(std::string_view uri, std::int64_t version,
                              std::span<const uyawa::core::EditEvent> edits);
    void DidChangeFull(std::string_view uri, std::int64_t version, std::string_view full_text);
    void DidSave(std::string_view uri);
    void DidClose(std::string_view uri);

    [[nodiscard]] std::int64_t RequestCompletion(std::string_view uri, uyawa::core::Utf16Point pos,
                                                 CompletionCallback callback);
    [[nodiscard]] std::int64_t RequestHover(std::string_view uri, uyawa::core::Utf16Point pos,
                                            HoverCallback callback);
    [[nodiscard]] std::int64_t RequestDefinition(std::string_view uri, uyawa::core::Utf16Point pos,
                                                 DefinitionCallback callback);
    void CancelRequest(std::int64_t request_id);

    [[nodiscard]] bool IsInitialized() const noexcept { return m_initialized.load(); }
    [[nodiscard]] bool IsRunning() const noexcept { return m_process.IsRunning(); }
    [[nodiscard]] bool HasFailed() const noexcept { return m_failed.load(); }
    [[nodiscard]] std::uint64_t Pid() const noexcept { return m_process.ProcessId(); }
    [[nodiscard]] std::string ServerVersion() const;
    [[nodiscard]] std::string LastError() const;
    [[nodiscard]] std::vector<std::string> RecentLogs() const;

   private:
    using RawResponseHandler = std::function<void(const JsonValue &)>;

    [[nodiscard]] std::int64_t SendRequest(std::string_view method, JsonValue params,
                                           RawResponseHandler handler);
    void SendNotification(std::string_view method, JsonValue params);
    void ReaderLoop(std::stop_token stop);
    void StderrLoop(std::stop_token stop);
    void AppendLog(std::string line);
    void HandleMessage(const JsonValue &msg);
    void HandlePublishDiagnostics(const JsonValue &params);

    DiagnosticsStore *m_diagnostics{nullptr};
    DiagnosticsCallback m_on_diagnostics;
    InitializedCallback m_on_initialized;
    uyawa::platform::ChildProcess m_process;
    std::mutex m_write_mutex;
    std::mutex m_pending_mutex;
    mutable std::mutex m_meta_mutex;
    std::unordered_map<std::int64_t, RawResponseHandler> m_pending_requests;
    std::deque<std::string> m_log_lines;
    std::string m_server_version;
    std::string m_last_error;
    std::atomic<std::int64_t> m_next_id{1};
    std::atomic<bool> m_initialized{false};
    std::atomic<bool> m_failed{false};
    std::atomic<bool> m_shutting_down{false};
    std::jthread m_reader_thread;
    std::jthread m_stderr_thread;
};

}  // namespace uyawa::lsp
