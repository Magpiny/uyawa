// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_stage17_git_diff_and_folding.cpp
// Purpose:     Stage 1.7 tests for Split Diff rows, Git HEAD reader & folding
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "uyawa/core/display_map.hpp"
#include "uyawa/core/text_buffer.hpp"
#include "uyawa/services/git_gutter_service.hpp"

TEST_CASE("split_lines_utf8 normalizes CRLF and LF lines cleanly", "[stage17][diff]") {
    const auto lines = uyawa::services::split_lines_utf8("alpha\r\nbeta\ngamma");
    REQUIRE(lines.size() == 3U);
    CHECK(lines[0] == "alpha");
    CHECK(lines[1] == "beta");
    CHECK(lines[2] == "gamma");
}

TEST_CASE("build_split_diff_rows aligns unchanged, modified, added, and deleted rows",
          "[stage17][diff]") {
    const std::vector<std::string> base{"int a = 1;", "int b = 2;", "int c = 3;", "return 0;"};
    const std::vector<std::string> cur{"int a = 1;", "int b = 20;", "int d = 4;", "return 0;"};

    const auto rows = uyawa::services::build_split_diff_rows(base, cur);
    REQUIRE(rows.size() == 4U);
    CHECK(rows[0].m_kind == uyawa::services::GutterDiffKind::UNCHANGED);
    CHECK(rows[0].m_left_line_no == 1U);
    CHECK(rows[0].m_right_line_no == 1U);

    CHECK(rows[1].m_kind == uyawa::services::GutterDiffKind::MODIFIED);
    CHECK(rows[1].m_left_text == "int b = 2;");
    CHECK(rows[1].m_right_text == "int b = 20;");

    CHECK(rows[2].m_kind == uyawa::services::GutterDiffKind::MODIFIED);
    CHECK(rows[3].m_kind == uyawa::services::GutterDiffKind::UNCHANGED);

    // Pure insertion aligns empty left side with populated right side.
    const std::vector<std::string> base2{"line1", "line3"};
    const std::vector<std::string> cur2{"line1", "line2", "line3"};
    const auto ins_rows = uyawa::services::build_split_diff_rows(base2, cur2);
    REQUIRE(ins_rows.size() == 3U);
    CHECK(ins_rows[1].m_kind == uyawa::services::GutterDiffKind::ADDED);
    CHECK_FALSE(ins_rows[1].m_left_line_no.has_value());
    CHECK(ins_rows[1].m_right_line_no == 2U);
    CHECK(ins_rows[1].m_right_text == "line2");

    // Pure deletion aligns populated left side with empty right side.
    const auto del_rows = uyawa::services::build_split_diff_rows(cur2, base2);
    REQUIRE(del_rows.size() == 3U);
    CHECK(del_rows[1].m_kind == uyawa::services::GutterDiffKind::DELETED_BELOW);
    CHECK(del_rows[1].m_left_line_no == 2U);
    CHECK_FALSE(del_rows[1].m_right_line_no.has_value());
}

TEST_CASE("DisplayMap preserves collapsed folds across buffer re-computation",
          "[stage17][folding]") {
    const auto buf = uyawa::core::TextBuffer::FromUtf8(
        "void f() {\n"
        "    int x = 1;\n"
        "}\n"
        "void g() {\n"
        "    int y = 2;\n"
        "}\n");

    uyawa::core::DisplayMap dm;
    dm.SetFoldRegions(uyawa::core::DisplayMap::ComputeBraceFoldRegions(buf));
    REQUIRE(dm.IsFoldHeader(0U));
    REQUIRE(dm.IsFoldHeader(3U));
    REQUIRE(dm.ToggleFoldAt(0U));
    CHECK(dm.IsFoldCollapsed(0U));
    CHECK_FALSE(dm.IsFoldCollapsed(3U));

    // Re-applying updated fold regions preserves collapsed state on line 0.
    dm.SetFoldRegions(uyawa::core::DisplayMap::ComputeBraceFoldRegions(buf));
    CHECK(dm.IsFoldCollapsed(0U));
    CHECK(dm.VisualRowToBufferLine(1U, buf.LineCount()) == 3U);

    dm.FoldAll();
    CHECK(dm.IsFoldCollapsed(0U));
    CHECK(dm.IsFoldCollapsed(3U));
    dm.UnfoldAll();
    CHECK_FALSE(dm.IsFoldCollapsed(0U));
    CHECK_FALSE(dm.IsFoldCollapsed(3U));
}

TEST_CASE("find_git_repo_root returns nullopt outside repositories", "[stage17][git]") {
    const auto tmp = std::filesystem::temp_directory_path() / "uyawa_non_git_probe_dir";
    std::error_code ec;
    std::filesystem::remove_all(tmp, ec);
    std::filesystem::create_directories(tmp, ec);
    // Only assert nullopt if /tmp itself is not inside a git repo.
    if (!uyawa::services::find_git_repo_root(std::filesystem::temp_directory_path()).has_value()) {
        CHECK_FALSE(uyawa::services::find_git_repo_root(tmp).has_value());
        CHECK_FALSE(uyawa::services::read_git_head_file_content(tmp / "missing.cpp").has_value());
    }
    std::filesystem::remove_all(tmp, ec);
}
