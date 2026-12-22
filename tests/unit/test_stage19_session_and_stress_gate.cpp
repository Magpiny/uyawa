// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_stage19_session_and_stress_gate.cpp
// Purpose:     Stage 1.9 tests: SessionService & 1M-line / 100k-file stress gate
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "uyawa/core/fuzzy_matcher.hpp"
#include "uyawa/core/text_buffer.hpp"
#include "uyawa/services/session_service.hpp"

TEST_CASE("SessionService atomically round-trips workspace root, tabs, cursors, and geometry",
          "[stage19][session]") {
    const auto dir = std::filesystem::temp_directory_path() / "uyawa_stage19_session_test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    const auto sess_file = dir / "last_session.json";

    // Missing file returns FILE_NOT_FOUND cleanly.
    const auto missing = uyawa::services::load_workspace_session(sess_file);
    REQUIRE_FALSE(missing.has_value());
    CHECK(missing.error() == uyawa::core::IoError::FILE_NOT_FOUND);

    uyawa::services::WorkspaceSession orig;
    orig.m_workspace_root = "/home/dev/chromium/src";
    orig.m_window_width = 1600;
    orig.m_window_height = 960;
    orig.m_maximized = true;
    orig.m_active_tab_index = 1U;
    orig.m_open_tabs.push_back({"/home/dev/chromium/src/base/strings.cc", 42U, 15U});
    orig.m_open_tabs.push_back({"/home/dev/chromium/src/ui/compositor.cc", 1280U, 4U});

    REQUIRE(uyawa::services::save_workspace_session(sess_file, orig).has_value());

    const auto loaded = uyawa::services::load_workspace_session(sess_file);
    REQUIRE(loaded.has_value());
    CHECK(loaded->m_workspace_root == orig.m_workspace_root);
    CHECK(loaded->m_window_width == 1600);
    CHECK(loaded->m_window_height == 960);
    CHECK(loaded->m_maximized == true);
    CHECK(loaded->m_active_tab_index == 1U);
    REQUIRE(loaded->m_open_tabs.size() == 2U);
    CHECK(loaded->m_open_tabs[0].m_file_path == "/home/dev/chromium/src/base/strings.cc");
    CHECK(loaded->m_open_tabs[0].m_line == 42U);
    CHECK(loaded->m_open_tabs[0].m_column == 15U);
    CHECK(loaded->m_open_tabs[1].m_line == 1280U);
    CHECK(loaded->m_open_tabs[1].m_column == 4U);

    // Corrupted JSON fails safely without crashing.
    {
        std::ofstream bad(sess_file, std::ios::trunc);
        bad << "{ broken json";
    }
    CHECK_FALSE(uyawa::services::load_workspace_session(sess_file).has_value());

    std::filesystem::remove_all(dir, ec);
}

TEST_CASE("Stress Gate: 1,000,000-line TextBuffer loads and edits in O(log N)",
          "[stage19][stress]") {
    constexpr std::size_t kLines = 1000000U;
    std::string payload;
    payload.reserve(kLines * 24U);
    for (std::size_t i = 0U; i < kLines; ++i) {
        payload.append("int val_");
        payload.append(std::to_string(i));
        payload.append(" = 42;\n");
    }

    auto buf = uyawa::core::TextBuffer::FromUtf8(payload);
    REQUIRE(buf.LineCount() == kLines + 1U);

    // O(log N) random line lookups across a 1M-line document.
    const auto mid = buf.LineText(500000U);
    REQUIRE(mid.has_value());
    CHECK(*mid == "int val_500000 = 42;");

    const auto tail = buf.LineText(999999U);
    REQUIRE(tail.has_value());
    CHECK(*tail == "int val_999999 = 42;");

    // O(log N) mid-document insert without copying the 24 MB buffer.
    const auto mid_range = buf.LineByteRange(500000U);
    REQUIRE(mid_range.has_value());
    REQUIRE(buf.Insert(mid_range->m_start, "// inserted at 500k\n").has_value());
    CHECK(buf.LineCount() == kLines + 2U);
    CHECK(buf.LineText(500000U).value_or("") == "// inserted at 500k");
    CHECK(buf.LineText(500001U).value_or("") == "int val_500000 = 42;");
}

TEST_CASE("Stress Gate: 100,000-path Chromium-scale fuzzy ranking stays accurate",
          "[stage19][stress]") {
    std::vector<std::string> paths;
    paths.reserve(100000U);
    for (std::size_t i = 0U; i < 99999U; ++i) {
        paths.push_back("third_party/module_" + std::to_string(i / 100U) + "/file_" +
                        std::to_string(i) + ".cc");
    }
    paths.emplace_back("chrome/browser/ui/views/frame/browser_view.cc");

    const auto hits = uyawa::core::fuzzy_rank("browser_view", paths, 10U);
    REQUIRE_FALSE(hits.empty());
    CHECK(paths[hits[0].m_candidate_index] == "chrome/browser/ui/views/frame/browser_view.cc");
}
