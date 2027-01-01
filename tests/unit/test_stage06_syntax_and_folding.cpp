// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_stage06_syntax_and_folding.cpp
// Purpose:     Tests for DisplayMap folding, syntax highlighting, & Tree-sitter worker
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <thread>

#include "uyawa/core/display_map.hpp"
#include "uyawa/syntax/grammar_loader.hpp"
#include "uyawa/syntax/query_highlighter.hpp"
#include "uyawa/syntax/syntax_worker.hpp"

TEST_CASE("DisplayMap computes brace folds and maps buffer lines <-> visual rows",
          "[core][folding]") {
    const auto buf = uyawa::core::TextBuffer::FromUtf8(
        "int main() {\n"        // line 0 (fold header 0..3)
        "    int x = 1;\n"      // line 1
        "    return x;\n"       // line 2
        "}\n"                   // line 3
        "void helper() {}\n");  // line 4

    uyawa::core::DisplayMap dm;
    dm.SetFoldRegions(uyawa::core::DisplayMap::ComputeBraceFoldRegions(buf));
    CHECK(dm.IsFoldHeader(0U));
    CHECK_FALSE(dm.IsFoldCollapsed(0U));
    CHECK(dm.VisualRowCount(buf.LineCount()) == 6U);

    // Collapse lines 1..3 under line 0 -> 3 lines hidden.
    CHECK(dm.ToggleFoldAt(0U));
    CHECK(dm.IsFoldCollapsed(0U));
    CHECK(dm.VisualRowCount(buf.LineCount()) == 3U);
    CHECK(dm.VisualRowToBufferLine(0U, buf.LineCount()) == 0U);
    CHECK(dm.VisualRowToBufferLine(1U, buf.LineCount()) == 4U);
    CHECK(dm.BufferLineToVisualRow(4U) == 1U);

    dm.UnfoldAll();
    CHECK(dm.VisualRowCount(buf.LineCount()) == 6U);
}

TEST_CASE("Fast viewport syntax highlighter classifies C++23 tokens accurately",
          "[syntax][highlight]") {
    using uyawa::syntax::LanguageId;
    using uyawa::syntax::SyntaxTokenKind;

    CHECK(uyawa::syntax::detect_language_from_path("src/main.cpp") == LanguageId::CPP);
    CHECK(uyawa::syntax::detect_language_from_path("CMakeLists.txt") == LanguageId::CMAKE);

    const auto inc = uyawa::syntax::highlight_line_fast("#include <print>", LanguageId::CPP);
    REQUIRE_FALSE(inc.empty());
    CHECK(inc[0].m_kind == SyntaxTokenKind::MACRO);

    const auto line = uyawa::syntax::highlight_line_fast("const int x = foo(\"hi\", 42); // note",
                                                         LanguageId::CPP);
    bool saw_kw = false, saw_type = false, saw_fn = false, saw_str = false, saw_num = false,
         saw_cmt = false;
    for (const auto &s : line) {
        if (s.m_kind == SyntaxTokenKind::KEYWORD)
            saw_kw = true;
        if (s.m_kind == SyntaxTokenKind::TYPE)
            saw_type = true;
        if (s.m_kind == SyntaxTokenKind::FUNCTION)
            saw_fn = true;
        if (s.m_kind == SyntaxTokenKind::STRING)
            saw_str = true;
        if (s.m_kind == SyntaxTokenKind::NUMBER)
            saw_num = true;
        if (s.m_kind == SyntaxTokenKind::COMMENT)
            saw_cmt = true;
    }
    CHECK(saw_kw);
    CHECK(saw_type);
    CHECK(saw_fn);
    CHECK(saw_str);
    CHECK(saw_num);
    CHECK(saw_cmt);
}

TEST_CASE("Tree-sitter SyntaxWorker runs incremental jthread parses and AST selection expansion",
          "[syntax][treesitter]") {
    std::error_code ec;
    const std::filesystem::path c_grammar("/usr/lib/libtree-sitter-c.so");
    if (!std::filesystem::is_regular_file(c_grammar, ec)) {
        SUCCEED("System libtree-sitter-c.so not present on this host; skipping live grammar test.");
        return;
    }

    uyawa::syntax::GrammarLoader loader;
    const auto lang =
        loader.LoadFromLibrary(uyawa::syntax::LanguageId::C, c_grammar, "tree_sitter_c");
    REQUIRE(lang.has_value());

    std::atomic<std::uint64_t> done_version{0};
    uyawa::syntax::SyntaxWorker worker(
        [&](const uyawa::syntax::ParseSnapshot &snap) { done_version.store(snap.m_version); });

    // Valid C code -> 0 diagnostics + AST selection expands outward from identifier to function.
    worker.SubmitParse("int main(void) { return 42; }\n", 1U, *lang);
    for (int i = 0; i < 200 && done_version.load() < 1U; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    REQUIRE(done_version.load() == 1U);
    const auto snap1 = worker.LatestSnapshot();
    CHECK(snap1.m_has_tree);
    CHECK(snap1.m_diagnostics.empty());

    const auto expanded = worker.ExpandSelection(uyawa::core::ByteRange{24U, 26U});  // "42"
    CHECK((expanded.m_start < 24U || expanded.m_end > 26U));

    // Broken C code -> Tree-sitter worker emits syntax error diagnostic off the UI thread.
    worker.SubmitParse("int main( { return ; }\n", 2U, *lang);
    for (int i = 0; i < 200 && done_version.load() < 2U; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    REQUIRE(done_version.load() == 2U);
    CHECK_FALSE(worker.LatestSnapshot().m_diagnostics.empty());
}

TEST_CASE("Multi-line block comments stay colored as COMMENT across lines", "[stage06][syntax]") {
    using uyawa::syntax::advance_line_highlight_state;
    using uyawa::syntax::highlight_line_fast;
    using uyawa::syntax::LanguageId;
    using uyawa::syntax::LineHighlightState;
    using uyawa::syntax::SyntaxTokenKind;

    LineHighlightState st = LineHighlightState::NORMAL;
    const auto s0 = highlight_line_fast("/**", LanguageId::JAVASCRIPT, st, &st);
    REQUIRE(st == LineHighlightState::BLOCK_COMMENT_C);
    REQUIRE(s0.size() == 1U);
    CHECK(s0[0].m_kind == SyntaxTokenKind::COMMENT);

    const auto s1 = highlight_line_fast("Canvas: An alternative way of \"2d\" for OpenGL interface",
                                        LanguageId::JAVASCRIPT, st, &st);
    REQUIRE(st == LineHighlightState::BLOCK_COMMENT_C);
    REQUIRE(s1.size() == 1U);
    CHECK(s1[0].m_kind == SyntaxTokenKind::COMMENT);

    const auto s2 = highlight_line_fast("*/ let x = 1;", LanguageId::JAVASCRIPT, st, &st);
    REQUIRE(st == LineHighlightState::NORMAL);
    REQUIRE(s2.size() >= 2U);
    CHECK(s2[0].m_kind == SyntaxTokenKind::COMMENT);
    CHECK(s2[1].m_kind == SyntaxTokenKind::KEYWORD);

    // Verify fast state-only scanner matches highlight_line_fast.
    auto fast_st = LineHighlightState::NORMAL;
    fast_st = advance_line_highlight_state("/*", LanguageId::JAVASCRIPT, fast_st);
    CHECK(fast_st == LineHighlightState::BLOCK_COMMENT_C);
    fast_st = advance_line_highlight_state("Paths are not values", LanguageId::JAVASCRIPT, fast_st);
    CHECK(fast_st == LineHighlightState::BLOCK_COMMENT_C);
    fast_st = advance_line_highlight_state("*/", LanguageId::JAVASCRIPT, fast_st);
    CHECK(fast_st == LineHighlightState::NORMAL);
}

TEST_CASE("QueryHighlighter compiles assets/queries/c/highlights.scm and extracts AST spans",
          "[stage06][syntax][queries]") {
    uyawa::syntax::QueryHighlighter qh;
    if (!qh.LoadLanguage(uyawa::syntax::LanguageId::C)) {
        SKIP("System libtree-sitter-c.so or assets/queries/c/highlights.scm not present");
    }

    const std::string src = "int main(void) { return 42; }\n";
    qh.ParseSource(src);
    REQUIRE(qh.IsActive());
    CHECK(qh.SyntaxErrorCount() == 0U);

    const auto spans = qh.HighlightLineRange(0U, static_cast<std::uint32_t>(src.size()));
    bool has_type = false;
    bool has_func = false;
    bool has_kw = false;
    bool has_num = false;
    for (const auto &sp : spans) {
        if (sp.m_kind == uyawa::syntax::SyntaxTokenKind::TYPE) {
            has_type = true;
        }
        if (sp.m_kind == uyawa::syntax::SyntaxTokenKind::FUNCTION) {
            has_func = true;
        }
        if (sp.m_kind == uyawa::syntax::SyntaxTokenKind::KEYWORD) {
            has_kw = true;
        }
        if (sp.m_kind == uyawa::syntax::SyntaxTokenKind::NUMBER) {
            has_num = true;
        }
    }
    CHECK(has_type);
    CHECK(has_func);
    CHECK(has_kw);
    CHECK(has_num);

    qh.ParseSource("int main( { return ; }\n");
    CHECK(qh.SyntaxErrorCount() > 0U);

    // Stage 1.6: Verify non-blocking off-thread SubmitParseAsync() on std::jthread.
    std::atomic<std::uint64_t> async_ver{0};
    std::atomic<std::uint32_t> async_err{99};
    qh.SubmitParseAsync("int ok(void) { return 0; }\n", 7U,
                        [&](std::uint64_t ver, std::uint32_t errs) {
                            async_err.store(errs);
                            async_ver.store(ver);
                        });
    for (int i = 0; i < 200 && async_ver.load() < 7U; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    REQUIRE(async_ver.load() == 7U);
    CHECK(async_err.load() == 0U);
    CHECK(qh.SyntaxErrorCount() == 0U);
    qh.StopAsyncWorker();
}
