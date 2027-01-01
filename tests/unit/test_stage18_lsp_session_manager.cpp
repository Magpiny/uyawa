// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_stage18_lsp_session_manager.cpp
// Purpose:     Stage 1.8 tests for LspSessionManager, URI round-trip & live clangd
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
#include <thread>

#include "uyawa/lsp/i_intelligence_provider.hpp"
#include "uyawa/lsp/lsp_session_manager.hpp"

TEST_CASE("file_path_to_uri and uri_to_file_path round-trip cleanly", "[stage18][lsp]") {
    const std::filesystem::path p("/tmp/uyawa_lsp/src/main.cpp");
    const std::string uri = uyawa::lsp::file_path_to_uri(p);
    CHECK(uri == "file:///tmp/uyawa_lsp/src/main.cpp");
    CHECK(uyawa::lsp::uri_to_file_path(uri) == p);
    CHECK(uyawa::lsp::uri_to_file_path("file:///tmp/my%20file.rs") ==
          std::filesystem::path("/tmp/my file.rs"));
}

TEST_CASE("detect_lsp_language_id maps C++, Rust, Python, Go, and TS extensions",
          "[stage18][lsp]") {
    CHECK(uyawa::lsp::detect_lsp_language_id("src/main.cpp") == "cpp");
    CHECK(uyawa::lsp::detect_lsp_language_id("include/foo.hpp") == "cpp");
    CHECK(uyawa::lsp::detect_lsp_language_id("src/core.c") == "c");
    CHECK(uyawa::lsp::detect_lsp_language_id("src/lib.rs") == "rust");
    CHECK(uyawa::lsp::detect_lsp_language_id("app.py") == "python");
    CHECK(uyawa::lsp::detect_lsp_language_id("main.go") == "go");
    CHECK(uyawa::lsp::detect_lsp_language_id("index.ts") == "typescript");
    CHECK(uyawa::lsp::detect_lsp_language_id("notes.txt").empty());
}

TEST_CASE("LspSessionManager drives live clangd diagnostics when clangd is installed",
          "[stage18][lsp][clangd]") {
#ifdef _WIN32
    SKIP("Skipping live clangd integration test on Windows runners without vcvarsall SDK env.");
#endif
    if (!uyawa::lsp::find_executable_on_path("clangd").has_value()) {
        SKIP("clangd not found on PATH; skipping live clangd integration test.");
    }

    const auto root = std::filesystem::temp_directory_path() / "uyawa_stage18_clangd_test";
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root, ec);
    const auto cpp_file = root / "broken.cpp";
    const std::string broken_src = "int main() { return undeclared_symbol_xyz; }\n";
    {
        std::ofstream out(cpp_file);
        out << broken_src;
    }

    std::atomic<bool> got_non_empty_diag{false};
    uyawa::lsp::LspSessionManager *mgr_ptr = nullptr;
    uyawa::lsp::LspSessionManager mgr([&](const std::string &) {
        if (mgr_ptr != nullptr && !mgr_ptr->DiagnosticsForFile(cpp_file).empty()) {
            got_non_empty_diag.store(true);
        }
    });
    mgr_ptr = &mgr;
    mgr.SetWorkspaceRoot(root);
    mgr.NotifyOpen(cpp_file, 1, broken_src);

    for (int i = 0; i < 400 && !got_non_empty_diag.load(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    CHECK(got_non_empty_diag.load());
    const auto diags = mgr.DiagnosticsForFile(cpp_file);
    REQUIRE_FALSE(diags.empty());
    CHECK(diags[0].m_severity == uyawa::lsp::DiagnosticSeverity::ERR);
    mgr.ShutdownAll();
    std::filesystem::remove_all(root, ec);
}

TEST_CASE("LspSessionManager smart discovery, custom path, and disabled state",
          "[stage18][lsp][discovery]") {
    const auto root = std::filesystem::temp_directory_path() / "uyawa_lsp_smart_discovery_test";
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    const auto local_bin = root / "node_modules" / ".bin";
    std::filesystem::create_directories(local_bin, ec);
    const auto fake_ts = local_bin / "typescript-language-server";
    {
        std::ofstream out(fake_ts);
        out << "#!/bin/sh\n";
    }

    const auto discovered =
        uyawa::lsp::discover_executable_smart("typescript-language-server", root);
    REQUIRE(discovered.has_value());
    CHECK(*discovered == fake_ts);

    uyawa::lsp::LspSessionManager mgr;
    mgr.SetWorkspaceRoot(root);
    CHECK(mgr.ServerKeyForDisplayLanguage("C++") == "clangd");
    CHECK(mgr.ServerKeyForDisplayLanguage("JavaScript") == "tsserver");
    CHECK(mgr.ServerKeyForDisplayLanguage("Rust") == "rust-analyzer");

    // Disabled server suppresses missing-LSP warning and reports DISABLED state.
    mgr.SetServerDisabled("jdtls", true);
    CHECK_FALSE(mgr.MissingServerForFile(root / "Main.java").has_value());
    const auto statuses = mgr.InspectLanguageServers();
    bool saw_disabled_jdtls = false;
    for (const auto &s : statuses) {
        if (s.m_server_key == "jdtls") {
            saw_disabled_jdtls = (s.m_state == uyawa::lsp::ServerState::DISABLED);
        }
    }
    CHECK(saw_disabled_jdtls);

    // Custom path override takes priority in discovery.
    mgr.SetServerDisabled("jdtls", false);
    mgr.SetCustomServerPath("jdtls", fake_ts.string());
    CHECK_FALSE(mgr.MissingServerForFile(root / "Main.java").has_value());

    std::filesystem::remove_all(root, ec);
}
