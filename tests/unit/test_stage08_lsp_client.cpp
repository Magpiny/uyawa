// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_stage08_lsp_client.cpp
// Purpose:     Tests for JSON-RPC 2.0 framer, DiagnosticsStore, & live LSP client
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#include "uyawa/lsp/i_intelligence_provider.hpp"
#include "uyawa/lsp/json_rpc_transport.hpp"
#include "uyawa/lsp/lsp_client.hpp"

TEST_CASE("JSON codec & Content-Length framer handle fragmented and coalesced LSP frames",
          "[lsp][jsonrpc]") {
    uyawa::lsp::JsonObject obj;
    obj.emplace("jsonrpc", uyawa::lsp::JsonValue("2.0"));
    obj.emplace("id", uyawa::lsp::JsonValue(7));
    obj.emplace("method", uyawa::lsp::JsonValue("textDocument/hover"));

    const std::string json = uyawa::lsp::serialize_json(uyawa::lsp::JsonValue(std::move(obj)));
    const std::string frame1 = uyawa::lsp::encode_lsp_frame(json);
    const std::string frame2 = uyawa::lsp::encode_lsp_frame(R"({"ok":true})");
    const std::string stream = frame1 + frame2;

    uyawa::lsp::JsonRpcFramer framer;
    const auto part1 = framer.Feed(stream.substr(0, 12));
    REQUIRE(part1.has_value());
    CHECK(part1->empty());

    const auto part2 = framer.Feed(stream.substr(12));
    REQUIRE(part2.has_value());
    REQUIRE(part2->size() == 2U);

    const auto parsed = uyawa::lsp::parse_json((*part2)[0]);
    REQUIRE(parsed.has_value());
    CHECK(parsed->GetInt("id") == 7);
    CHECK(parsed->GetString("method") == "textDocument/hover");
}

TEST_CASE("DiagnosticsStore merges Tree-sitter and LSP diagnostics independently",
          "[lsp][diagnostics]") {
    uyawa::lsp::DiagnosticsStore store;
    const std::string uri = uyawa::lsp::file_path_to_uri("/work/main.cpp");

    store.ReplaceForSource(uri, uyawa::lsp::DiagnosticSource::TREE_SITTER,
                           {uyawa::lsp::UnifiedDiagnostic{
                               uyawa::core::Utf16Point{1U, 0U}, uyawa::core::Utf16Point{1U, 5U},
                               uyawa::lsp::DiagnosticSeverity::ERROR,
                               uyawa::lsp::DiagnosticSource::TREE_SITTER, "Syntax err", ""}});

    store.ReplaceForSource(uri, uyawa::lsp::DiagnosticSource::LSP,
                           {uyawa::lsp::UnifiedDiagnostic{
                               uyawa::core::Utf16Point{3U, 2U}, uyawa::core::Utf16Point{3U, 8U},
                               uyawa::lsp::DiagnosticSeverity::WARNING,
                               uyawa::lsp::DiagnosticSource::LSP, "Unused var", "W001"}});

    CHECK(store.MergedForUri(uri).size() == 2U);

    // Clearing Tree-sitter diagnostics preserves LSP diagnostics untouched.
    store.ReplaceForSource(uri, uyawa::lsp::DiagnosticSource::TREE_SITTER, {});
    const auto after = store.MergedForUri(uri);
    REQUIRE(after.size() == 1U);
    CHECK(after[0].m_source == uyawa::lsp::DiagnosticSource::LSP);
}

TEST_CASE("LspClient completes live stdio initialize, diagnostics, completion, hover, and shutdown",
          "[lsp][live]") {
    const std::filesystem::path script_path =
        std::filesystem::temp_directory_path() / "uyawa_mock_lsp_server.py";
    {
        std::ofstream out(script_path, std::ios::binary | std::ios::trunc);
        out << R"py(import json, sys

def send(obj):
    data = json.dumps(obj).encode("utf-8")
    sys.stdout.buffer.write(f"Content-Length: {len(data)}\r\n\r\n".encode("ascii") + data)
    sys.stdout.buffer.flush()

while True:
    headers = b""
    while not headers.endswith(b"\r\n\r\n"):
        ch = sys.stdin.buffer.read(1)
        if not ch:
            sys.exit(0)
        headers += ch
    cl = 0
    for line in headers.decode("ascii").split("\r\n"):
        if line.lower().startswith("content-length:"):
            cl = int(line.split(":", 1)[1].strip())
    msg = json.loads(sys.stdin.buffer.read(cl).decode("utf-8"))
    method = msg.get("method")
    req_id = msg.get("id")
    if method == "initialize":
        send({"jsonrpc": "2.0", "id": req_id, "result": {"capabilities": {}}})
    elif method == "textDocument/didOpen":
        uri = msg["params"]["textDocument"]["uri"]
        send({
            "jsonrpc": "2.0",
            "method": "textDocument/publishDiagnostics",
            "params": {
                "uri": uri,
                "diagnostics": [{
                    "range": {"start": {"line": 0, "character": 0}, "end": {"line": 0, "character": 3}},
                    "severity": 2,
                    "message": "mock warning"
                }]
            }
        })
    elif method == "textDocument/completion":
        send({
            "jsonrpc": "2.0",
            "id": req_id,
            "result": {"items": [{"label": "uyawa_init", "detail": "void()", "kind": 3}]}
        })
    elif method == "textDocument/hover":
        send({
            "jsonrpc": "2.0",
            "id": req_id,
            "result": {"contents": {"kind": "markdown", "value": "**uyawa_init** docs"}}
        })
    elif method == "exit":
        sys.exit(0)
)py";
    }

    uyawa::lsp::DiagnosticsStore store;
    std::atomic<bool> got_diag{false};
    uyawa::lsp::LspClient client(store, [&](const std::string &) { got_diag.store(true); });

    uyawa::platform::ProcessConfig cfg;
#ifdef _WIN32
    cfg.m_executable = "python";
#else
    cfg.m_executable = "python3";
#endif
    cfg.m_args = {script_path.string()};

    REQUIRE(client.Start(cfg, std::filesystem::temp_directory_path()).has_value());

    for (int i = 0; i < 200 && !client.IsInitialized(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    REQUIRE(client.IsInitialized());

    const std::string uri = uyawa::lsp::file_path_to_uri("/work/demo.cpp");
    client.DidOpen(uri, "cpp", 1, "int x = 1;\n");

    for (int i = 0; i < 200 && !got_diag.load(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    REQUIRE(got_diag.load());
    const auto diags = store.MergedForUri(uri);
    REQUIRE(diags.size() == 1U);
    CHECK(diags[0].m_message == "mock warning");

    std::atomic<bool> got_comp{false};
    std::string comp_label;
    (void)client.RequestCompletion(uri, uyawa::core::Utf16Point{0U, 3U},
                                   [&](std::vector<uyawa::lsp::CompletionItem> items) {
                                       if (!items.empty()) {
                                           comp_label = items[0].m_label;
                                       }
                                       got_comp.store(true);
                                   });

    std::atomic<bool> got_hover{false};
    std::string hover_md;
    (void)client.RequestHover(uri, uyawa::core::Utf16Point{0U, 3U},
                              [&](uyawa::lsp::HoverInfo info) {
                                  hover_md = std::move(info.m_markdown);
                                  got_hover.store(true);
                              });

    for (int i = 0; i < 200 && (!got_comp.load() || !got_hover.load()); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(got_comp.load());
    CHECK(comp_label == "uyawa_init");
    CHECK(got_hover.load());
    CHECK(hover_md == "**uyawa_init** docs");

    client.Shutdown();
    std::error_code ec;
    std::filesystem::remove(script_path, ec);
}
