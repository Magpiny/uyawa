// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_stage12_tasks_and_markdown.cpp
// Purpose:     Stage 1.2 unit tests for TaskRunner discovery & Markdown parser
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>

#include "uyawa/services/markdown_parser.hpp"
#include "uyawa/services/task_runner.hpp"

using namespace uyawa::services;

TEST_CASE("discover_workspace_tasks detects CMakePresets, Cargo, npm, Makefile, and tasks.json",
          "[stage12][tasks]") {
    namespace fs = std::filesystem;
    const fs::path tmp = fs::temp_directory_path() / "uyawa_stage12_tasks_test";
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp / ".uyawa", ec);

    {
        std::ofstream(tmp / ".uyawa" / "tasks.json")
            << R"({"tasks":[{"label":"Format Code","command":"clang-format -i src/*.cpp"}]})";
        std::ofstream(tmp / "CMakePresets.json")
            << R"({"buildPresets":[{"name":"linux-x64-release"}],"testPresets":[{"name":"linux-x64-asan"}]})";
        std::ofstream(tmp / "Cargo.toml") << "[package]\nname = \"demo\"\n";
        std::ofstream(tmp / "package.json") << R"({"scripts":{"dev":"vite","build":"vite build"}})";
        std::ofstream(tmp / "Makefile") << "all:\n\techo ok\nclean:\n\trm -rf build\n";
    }

    const auto tasks = discover_workspace_tasks(tmp);
    bool has_custom = false;
    bool has_cmake = false;
    bool has_ctest = false;
    bool has_cargo = false;
    bool has_npm = false;
    bool has_make = false;

    for (const auto &t : tasks) {
        if (t.m_source == TaskSource::UYAWA_TASKS_JSON && t.m_label == "Format Code") {
            has_custom = true;
        }
        if (t.m_source == TaskSource::CMAKE_PRESETS &&
            t.m_command == "cmake --build --preset linux-x64-release") {
            has_cmake = true;
        }
        if (t.m_source == TaskSource::CMAKE_PRESETS &&
            t.m_command.find("ctest --preset linux-x64-asan") != std::string::npos) {
            has_ctest = true;
        }
        if (t.m_source == TaskSource::CARGO && t.m_command == "cargo test") {
            has_cargo = true;
        }
        if (t.m_source == TaskSource::NPM_PACKAGE_JSON && t.m_command == "npm run dev") {
            has_npm = true;
        }
        if (t.m_source == TaskSource::MAKEFILE && t.m_command == "make all") {
            has_make = true;
        }
    }

    CHECK(has_custom);
    CHECK(has_cmake);
    CHECK(has_ctest);
    CHECK(has_cargo);
    CHECK(has_npm);
    CHECK(has_make);

    fs::remove_all(tmp, ec);
}

TEST_CASE("parse_markdown_blocks parses headings, code blocks, quotes, lists, rules, and tables",
          "[stage12][markdown]") {
    const std::string md =
        "# Uyawa Heading\n\n"
        "A crisp native paragraph.\n\n"
        "> Quoted note\n\n"
        "- First item\n"
        "- Second item\n\n"
        "```cpp\n"
        "int main() { return 0; }\n"
        "```\n\n"
        "---\n\n"
        "| Feature | Status |\n"
        "| --- | --- |\n"
        "| Terminal | Done |\n";

    const auto blocks = parse_markdown_blocks(md);
    REQUIRE(blocks.size() == 8U);

    CHECK(blocks[0].m_kind == MarkdownBlockKind::HEADING);
    CHECK(blocks[0].m_heading_level == 1U);
    CHECK(blocks[0].m_text == "Uyawa Heading");

    CHECK(blocks[1].m_kind == MarkdownBlockKind::PARAGRAPH);
    CHECK(blocks[2].m_kind == MarkdownBlockKind::BLOCKQUOTE);
    CHECK(blocks[3].m_kind == MarkdownBlockKind::LIST_ITEM);
    CHECK(blocks[4].m_kind == MarkdownBlockKind::LIST_ITEM);

    CHECK(blocks[5].m_kind == MarkdownBlockKind::CODE_BLOCK);
    CHECK(blocks[5].m_language == "cpp");
    CHECK(blocks[5].m_text == "int main() { return 0; }");

    CHECK(blocks[6].m_kind == MarkdownBlockKind::THEMATIC_BREAK);

    CHECK(blocks[7].m_kind == MarkdownBlockKind::TABLE);
    REQUIRE(blocks[7].m_table_rows.size() == 2U);
    CHECK(blocks[7].m_table_rows[0][0] == "Feature");
    CHECK(blocks[7].m_table_rows[1][1] == "Done");
}
