// /////////////////////////////////////////////////////////////////////////////
// Name:        src/lsp/lsp_client.cpp
// Purpose:     Native C++23 async LSP 3.17 client implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/lsp/lsp_client.hpp"

#include <array>

namespace uyawa::lsp {

namespace {

[[nodiscard]] JsonValue make_utf16_pos(uyawa::core::Utf16Point pt) {
    JsonObject o;
    o.emplace("line", JsonValue(static_cast<std::int64_t>(pt.m_row)));
    o.emplace("character", JsonValue(static_cast<std::int64_t>(pt.m_column)));
    return JsonValue(std::move(o));
}

[[nodiscard]] uyawa::core::Utf16Point parse_utf16_pos(const JsonValue *obj) noexcept {
    if (obj == nullptr) {
        return {};
    }
    const auto line = static_cast<uyawa::core::LineIndex>(obj->GetInt("line", 0));
    const auto col = static_cast<uyawa::core::ColumnOffset>(obj->GetInt("character", 0));
    return uyawa::core::Utf16Point{line, col};
}

}  // namespace

LspClient::LspClient(DiagnosticsStore &diagnostics_store, DiagnosticsCallback on_diagnostics,
                     InitializedCallback on_initialized)
    : m_diagnostics(&diagnostics_store),
      m_on_diagnostics(std::move(on_diagnostics)),
      m_on_initialized(std::move(on_initialized)) {}

LspClient::~LspClient() {
    Shutdown();
}

auto LspClient::Start(const uyawa::platform::ProcessConfig &server_config,
                      const std::filesystem::path &workspace_root)
    -> std::expected<void, LspError> {
    m_shutting_down.store(false);
    m_failed.store(false);
    {
        std::lock_guard lock(m_meta_mutex);
        m_last_error.clear();
        m_server_version.clear();
    }

    uyawa::platform::ProcessConfig cfg = server_config;
    cfg.m_capture_stderr = true;

    AppendLog("[uyawa] Starting " + cfg.m_executable);
    auto spawned = uyawa::platform::ChildProcess::Spawn(cfg);
    if (!spawned) {
        m_failed.store(true);
        {
            std::lock_guard lock(m_meta_mutex);
            m_last_error = "Failed to spawn process: " + cfg.m_executable;
        }
        AppendLog("[uyawa] " + LastError());
        return std::unexpected(LspError::PROCESS_SPAWN_FAILED);
    }
    m_process = std::move(*spawned);
    AppendLog("[uyawa] Spawned PID " + std::to_string(m_process.ProcessId()));
    m_reader_thread = std::jthread([this](std::stop_token stop) { ReaderLoop(stop); });
    m_stderr_thread = std::jthread([this](std::stop_token stop) { StderrLoop(stop); });

    JsonObject params;
    params.emplace("processId", JsonValue(nullptr));
    params.emplace("rootUri", JsonValue(file_path_to_uri(workspace_root)));
    JsonObject text_doc_caps;
    JsonObject hover_caps;
    JsonArray content_fmt;
    content_fmt.emplace_back("markdown");
    content_fmt.emplace_back("plaintext");
    hover_caps.emplace("contentFormat", JsonValue(std::move(content_fmt)));
    text_doc_caps.emplace("hover", JsonValue(std::move(hover_caps)));
    JsonObject caps;
    caps.emplace("textDocument", JsonValue(std::move(text_doc_caps)));
    params.emplace("capabilities", JsonValue(std::move(caps)));

    (void)SendRequest("initialize", JsonValue(std::move(params)), [this](const JsonValue &res) {
        if (const auto *si = res.Find("serverInfo"); si != nullptr) {
            const std::string_view ver = si->GetString("version");
            const std::string_view name = si->GetString("name");
            std::lock_guard lock(m_meta_mutex);
            if (!ver.empty()) {
                m_server_version = std::string(ver);
            }
            if (!name.empty()) {
                m_log_lines.push_back("[uyawa] Initialized " + std::string(name) +
                                      (ver.empty() ? "" : (" " + std::string(ver))));
            }
        }
        m_initialized.store(true);
        SendNotification("initialized", JsonValue(JsonObject{}));
        if (m_on_initialized) {
            m_on_initialized();
        }
    });
    return {};
}

void LspClient::Shutdown() {
    m_shutting_down.store(true);
    if (m_process.IsRunning()) {
        SendNotification("exit", JsonValue(nullptr));
        m_process.CloseStdin();
        m_process.Terminate();
    }
    if (m_reader_thread.joinable()) {
        m_reader_thread.request_stop();
        m_reader_thread.join();
    }
    if (m_stderr_thread.joinable()) {
        m_stderr_thread.request_stop();
        m_stderr_thread.join();
    }
    m_initialized.store(false);
}

std::string LspClient::ServerVersion() const {
    std::lock_guard lock(m_meta_mutex);
    return m_server_version;
}

std::string LspClient::LastError() const {
    std::lock_guard lock(m_meta_mutex);
    return m_last_error;
}

std::vector<std::string> LspClient::RecentLogs() const {
    std::lock_guard lock(m_meta_mutex);
    return {m_log_lines.begin(), m_log_lines.end()};
}

void LspClient::AppendLog(std::string line) {
    constexpr std::size_t kMaxLogLines = 250U;
    std::lock_guard lock(m_meta_mutex);
    if (m_log_lines.size() >= kMaxLogLines) {
        m_log_lines.pop_front();
    }
    m_log_lines.push_back(std::move(line));
}

std::int64_t LspClient::SendRequest(std::string_view method, JsonValue params,
                                    RawResponseHandler handler) {
    const std::int64_t id = m_next_id.fetch_add(1, std::memory_order_relaxed);
    {
        std::lock_guard lock(m_pending_mutex);
        m_pending_requests.emplace(id, std::move(handler));
    }

    JsonObject req;
    req.emplace("jsonrpc", JsonValue("2.0"));
    req.emplace("id", JsonValue(id));
    req.emplace("method", JsonValue(method));
    req.emplace("params", std::move(params));

    const std::string framed = encode_lsp_frame(serialize_json(JsonValue(std::move(req))));
    std::lock_guard lock(m_write_mutex);
    (void)m_process.WriteStdin(framed);
    return id;
}

void LspClient::SendNotification(std::string_view method, JsonValue params) {
    JsonObject notif;
    notif.emplace("jsonrpc", JsonValue("2.0"));
    notif.emplace("method", JsonValue(method));
    if (!params.IsNull()) {
        notif.emplace("params", std::move(params));
    }

    const std::string framed = encode_lsp_frame(serialize_json(JsonValue(std::move(notif))));
    std::lock_guard lock(m_write_mutex);
    (void)m_process.WriteStdin(framed);
}

void LspClient::DidOpen(std::string_view uri, std::string_view language_id, std::int64_t version,
                        std::string_view text) {
    JsonObject td;
    td.emplace("uri", JsonValue(uri));
    td.emplace("languageId", JsonValue(language_id));
    td.emplace("version", JsonValue(version));
    td.emplace("text", JsonValue(text));

    JsonObject params;
    params.emplace("textDocument", JsonValue(std::move(td)));
    SendNotification("textDocument/didOpen", JsonValue(std::move(params)));
}

void LspClient::DidChangeIncremental(std::string_view uri, std::int64_t version,
                                     std::span<const uyawa::core::EditEvent> edits) {
    JsonObject td;
    td.emplace("uri", JsonValue(uri));
    td.emplace("version", JsonValue(version));

    JsonArray changes;
    changes.reserve(edits.size());
    for (const auto &ev : edits) {
        JsonObject range;
        range.emplace("start", make_utf16_pos(ev.m_start_utf16));
        range.emplace("end", make_utf16_pos(ev.m_old_end_utf16));

        JsonObject change;
        change.emplace("range", JsonValue(std::move(range)));
        change.emplace("text", JsonValue(ev.m_inserted_text));
        changes.emplace_back(std::move(change));
    }

    JsonObject params;
    params.emplace("textDocument", JsonValue(std::move(td)));
    params.emplace("contentChanges", JsonValue(std::move(changes)));
    SendNotification("textDocument/didChange", JsonValue(std::move(params)));
}

void LspClient::DidChangeFull(std::string_view uri, std::int64_t version,
                              std::string_view full_text) {
    JsonObject td;
    td.emplace("uri", JsonValue(uri));
    td.emplace("version", JsonValue(version));

    JsonArray changes;
    JsonObject change;
    change.emplace("text", JsonValue(full_text));
    changes.emplace_back(std::move(change));

    JsonObject params;
    params.emplace("textDocument", JsonValue(std::move(td)));
    params.emplace("contentChanges", JsonValue(std::move(changes)));
    SendNotification("textDocument/didChange", JsonValue(std::move(params)));
}

void LspClient::DidSave(std::string_view uri) {
    JsonObject td;
    td.emplace("uri", JsonValue(uri));
    JsonObject params;
    params.emplace("textDocument", JsonValue(std::move(td)));
    SendNotification("textDocument/didSave", JsonValue(std::move(params)));
}

void LspClient::DidClose(std::string_view uri) {
    JsonObject td;
    td.emplace("uri", JsonValue(uri));
    JsonObject params;
    params.emplace("textDocument", JsonValue(std::move(td)));
    SendNotification("textDocument/didClose", JsonValue(std::move(params)));
}

std::int64_t LspClient::RequestCompletion(std::string_view uri, uyawa::core::Utf16Point pos,
                                          CompletionCallback callback) {
    JsonObject td;
    td.emplace("uri", JsonValue(uri));
    JsonObject params;
    params.emplace("textDocument", JsonValue(std::move(td)));
    params.emplace("position", make_utf16_pos(pos));

    return SendRequest(
        "textDocument/completion", JsonValue(std::move(params)),
        [cb = std::move(callback)](const JsonValue &res) {
            std::vector<CompletionItem> items;
            const JsonArray *arr = res.AsArray();
            if (arr == nullptr) {
                if (const auto *items_val = res.Find("items"); items_val != nullptr) {
                    arr = items_val->AsArray();
                }
            }
            if (arr != nullptr) {
                for (const auto &el : *arr) {
                    CompletionItem item;
                    item.m_label = std::string(el.GetString("label"));
                    item.m_detail = std::string(el.GetString("detail"));
                    std::string_view insert = el.GetString("insertText");
                    if (insert.empty()) {
                        if (const auto *te = el.Find("textEdit"); te != nullptr) {
                            insert = te->GetString("newText");
                        }
                    }
                    item.m_insert_text = insert.empty() ? item.m_label : std::string(insert);
                    item.m_kind = static_cast<std::uint32_t>(el.GetInt("kind", 1));
                    items.push_back(std::move(item));
                }
            }
            if (cb) {
                cb(std::move(items));
            }
        });
}

std::int64_t LspClient::RequestHover(std::string_view uri, uyawa::core::Utf16Point pos,
                                     HoverCallback callback) {
    JsonObject td;
    td.emplace("uri", JsonValue(uri));
    JsonObject params;
    params.emplace("textDocument", JsonValue(std::move(td)));
    params.emplace("position", make_utf16_pos(pos));

    return SendRequest(
        "textDocument/hover", JsonValue(std::move(params)),
        [cb = std::move(callback)](const JsonValue &res) {
            HoverInfo info;
            if (const auto *contents = res.Find("contents"); contents != nullptr) {
                if (contents->IsString()) {
                    info.m_markdown = std::string(contents->AsString());
                } else if (const auto *val = contents->Find("value"); val != nullptr) {
                    info.m_markdown = std::string(val->AsString());
                } else if (const auto *arr = contents->AsArray(); arr != nullptr) {
                    for (const auto &item : *arr) {
                        std::string_view piece;
                        if (item.IsString()) {
                            piece = item.AsString();
                        } else if (const auto *iv = item.Find("value"); iv != nullptr) {
                            piece = iv->AsString();
                        }
                        if (!piece.empty()) {
                            if (!info.m_markdown.empty()) {
                                info.m_markdown += "\n\n";
                            }
                            info.m_markdown += piece;
                        }
                    }
                }
            }
            if (cb) {
                cb(std::move(info));
            }
        });
}

std::int64_t LspClient::RequestDefinition(std::string_view uri, uyawa::core::Utf16Point pos,
                                          DefinitionCallback callback) {
    JsonObject td;
    td.emplace("uri", JsonValue(uri));
    JsonObject params;
    params.emplace("textDocument", JsonValue(std::move(td)));
    params.emplace("position", make_utf16_pos(pos));

    return SendRequest(
        "textDocument/definition", JsonValue(std::move(params)),
        [cb = std::move(callback)](const JsonValue &res) {
            std::vector<Location> locs;
            auto parse_loc = [&](const JsonValue &v) {
                if (const auto *u = v.Find("uri"); u != nullptr) {
                    const auto *r = v.Find("range");
                    locs.push_back(Location{std::string(u->AsString()),
                                            parse_utf16_pos(r ? r->Find("start") : nullptr),
                                            parse_utf16_pos(r ? r->Find("end") : nullptr)});
                } else if (const auto *tu = v.Find("targetUri"); tu != nullptr) {
                    const auto *r = v.Find("targetSelectionRange");
                    if (r == nullptr) {
                        r = v.Find("targetRange");
                    }
                    locs.push_back(Location{std::string(tu->AsString()),
                                            parse_utf16_pos(r ? r->Find("start") : nullptr),
                                            parse_utf16_pos(r ? r->Find("end") : nullptr)});
                }
            };
            if (const auto *arr = res.AsArray(); arr != nullptr) {
                for (const auto &el : *arr) {
                    parse_loc(el);
                }
            } else if (res.IsObject()) {
                parse_loc(res);
            }
            if (cb) {
                cb(std::move(locs));
            }
        });
}

void LspClient::CancelRequest(std::int64_t request_id) {
    {
        std::lock_guard lock(m_pending_mutex);
        m_pending_requests.erase(request_id);
    }
    JsonObject params;
    params.emplace("id", JsonValue(request_id));
    SendNotification("$/cancelRequest", JsonValue(std::move(params)));
}

void LspClient::HandlePublishDiagnostics(const JsonValue &params) {
    const auto *uri_val = params.Find("uri");
    const auto *diags_val = params.Find("diagnostics");
    const auto *diags_arr = diags_val != nullptr ? diags_val->AsArray() : nullptr;
    if (uri_val == nullptr || diags_arr == nullptr) {
        return;
    }

    const std::string uri(uri_val->AsString());
    std::vector<UnifiedDiagnostic> parsed;
    for (const auto &d : *diags_arr) {
        UnifiedDiagnostic ud;
        const auto *r = d.Find("range");
        ud.m_start = parse_utf16_pos(r ? r->Find("start") : nullptr);
        ud.m_end = parse_utf16_pos(r ? r->Find("end") : nullptr);
        const auto sev = d.GetInt("severity", 1);
        ud.m_severity = static_cast<DiagnosticSeverity>(sev >= 1 && sev <= 4 ? sev : 1);
        ud.m_source = DiagnosticSource::LSP;
        ud.m_message = std::string(d.GetString("message"));
        ud.m_code = std::string(d.GetString("code"));
        parsed.push_back(std::move(ud));
    }

    m_diagnostics->ReplaceForSource(uri, DiagnosticSource::LSP, std::move(parsed));
    if (m_on_diagnostics) {
        m_on_diagnostics(uri);
    }
}

void LspClient::HandleMessage(const JsonValue &msg) {
    if (const auto *method = msg.Find("method"); method != nullptr) {
        if (method->AsString() == "textDocument/publishDiagnostics") {
            if (const auto *params = msg.Find("params"); params != nullptr) {
                HandlePublishDiagnostics(*params);
            }
            return;
        }
        // Server-to-client request (has both method and id): acknowledge cleanly so
        // clangd / rust-analyzer never block waiting on registerCapability or workDoneProgress.
        if (const auto *id_val = msg.Find("id"); id_val != nullptr) {
            JsonObject resp;
            resp.emplace("jsonrpc", JsonValue("2.0"));
            if (id_val->IsInt()) {
                resp.emplace("id", JsonValue(id_val->AsInt()));
            } else if (id_val->IsString()) {
                resp.emplace("id", JsonValue(id_val->AsString()));
            } else {
                resp.emplace("id", JsonValue(nullptr));
            }
            if (method->AsString() == "workspace/configuration") {
                resp.emplace("result", JsonValue(JsonArray{}));
            } else {
                resp.emplace("result", JsonValue(nullptr));
            }
            const std::string framed = encode_lsp_frame(serialize_json(JsonValue(std::move(resp))));
            std::lock_guard lock(m_write_mutex);
            (void)m_process.WriteStdin(framed);
        }
        return;
    }

    if (const auto *id_val = msg.Find("id"); id_val != nullptr && id_val->IsInt()) {
        RawResponseHandler handler;
        {
            std::lock_guard lock(m_pending_mutex);
            if (const auto it = m_pending_requests.find(id_val->AsInt());
                it != m_pending_requests.end()) {
                handler = std::move(it->second);
                m_pending_requests.erase(it);
            }
        }
        if (handler) {
            const auto *result = msg.Find("result");
            handler(result != nullptr ? *result : JsonValue(nullptr));
        }
    }
}

void LspClient::ReaderLoop(std::stop_token stop) {
    JsonRpcFramer framer;
    std::array<char, 8192> buf{};

    while (!stop.stop_requested()) {
        const auto read_res = m_process.ReadStdout(buf);
        if (!read_res) {
            if (!m_shutting_down.load()) {
                m_failed.store(true);
                std::lock_guard lock(m_meta_mutex);
                if (m_last_error.empty()) {
                    m_last_error = "Language server exited unexpectedly (stdout EOF).";
                }
            }
            break;
        }
        auto frames = framer.Feed(std::string_view(buf.data(), *read_res));
        if (!frames) {
            if (!m_shutting_down.load()) {
                m_failed.store(true);
                std::lock_guard lock(m_meta_mutex);
                m_last_error = "Malformed JSON-RPC frame from language server.";
            }
            break;
        }
        for (const auto &payload : *frames) {
            if (auto parsed = parse_json(payload); parsed) {
                HandleMessage(*parsed);
            }
        }
    }
}

void LspClient::StderrLoop(std::stop_token stop) {
    std::array<char, 4096> buf{};
    std::string pending;
    while (!stop.stop_requested()) {
        const auto got = m_process.ReadStderr(buf);
        if (!got || *got == 0U) {
            break;
        }
        pending.append(buf.data(), *got);
        std::size_t pos = 0U;
        while (true) {
            const std::size_t nl = pending.find('\n', pos);
            if (nl == std::string::npos) {
                break;
            }
            std::string line = pending.substr(pos, nl - pos);
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            if (!line.empty()) {
                AppendLog(line);
                if (!m_shutting_down.load()) {
                    std::lock_guard lock(m_meta_mutex);
                    m_last_error = line;
                }
            }
            pos = nl + 1U;
        }
        if (pos > 0U) {
            pending.erase(0U, pos);
        }
        if (pending.size() > 8192U) {
            AppendLog(pending);
            pending.clear();
        }
    }
    if (!pending.empty()) {
        AppendLog(pending);
    }
}

}  // namespace uyawa::lsp
