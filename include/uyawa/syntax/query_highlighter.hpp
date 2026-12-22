// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/syntax/query_highlighter.hpp
// Purpose:     Async Tree-sitter highlights.scm query compiler & AST extractor
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "uyawa/syntax/grammar_loader.hpp"
#include "uyawa/syntax/syntax_worker.hpp"
#include "uyawa/syntax/ts_raii.hpp"

namespace uyawa::syntax {

using AsyncParseDoneCallback =
    std::function<void(std::uint64_t parsed_version, std::uint32_t error_count)>;

/// @brief Maps a Tree-sitter capture name (e.g. "keyword", "function.call") to SyntaxTokenKind.
[[nodiscard]] SyntaxTokenKind capture_name_to_token_kind(std::string_view capture_name) noexcept;

/// @brief Locates the `assets/queries` directory from CWD or standard install roots.
[[nodiscard]] std::filesystem::path locate_queries_directory();

/// @brief Compiles `assets/queries/<lang>/highlights.scm` against a loaded Tree-sitter grammar
///        and extracts true AST highlight spans & error counts (sync or off-thread std::jthread).
class QueryHighlighter {
   public:
    QueryHighlighter() = default;
    ~QueryHighlighter();

    QueryHighlighter(const QueryHighlighter &) = delete;
    QueryHighlighter &operator=(const QueryHighlighter &) = delete;
    QueryHighlighter(QueryHighlighter &&) = delete;
    QueryHighlighter &operator=(QueryHighlighter &&) = delete;

    /// @brief Attempts to load the Tree-sitter grammar `.so`/`.dll` and compile its
    /// `highlights.scm`.
    bool LoadLanguage(LanguageId lang, const std::filesystem::path &queries_root = {});

    /// @brief Parses `source_utf8` synchronously (used by unit tests and tiny buffers).
    void ParseSource(std::string_view source_utf8);

    /// @brief Enqueues an off-thread Tree-sitter parse; invokes `on_done` when ready.
    void SubmitParseAsync(std::string source_utf8, std::uint64_t version,
                          AsyncParseDoneCallback on_done);

    void StopAsyncWorker();

    /// @brief Returns sorted HighlightSpans relative to `line_start_byte` (thread-safe).
    [[nodiscard]] std::vector<HighlightSpan> HighlightLineRange(std::uint32_t line_start_byte,
                                                                std::uint32_t line_end_byte) const;

    [[nodiscard]] bool IsActive() const noexcept;
    [[nodiscard]] bool HasGrammarAndQuery() const noexcept;
    [[nodiscard]] std::uint32_t SyntaxErrorCount() const noexcept;

   private:
    struct PendingParse {
        std::string m_source;
        std::uint64_t m_version{0};
        AsyncParseDoneCallback m_on_done;
    };

    void AsyncWorkerLoop(std::stop_token stop);
    static void CountSyntaxErrors(TSNode node, std::uint32_t &out) noexcept;

    mutable std::mutex m_tree_mutex;
    GrammarLoader m_loader;
    const TSLanguage *m_language{nullptr};
    TsParserPtr m_parser;
    TsQueryPtr m_query;
    TsTreePtr m_tree;
    std::vector<SyntaxTokenKind> m_capture_kinds;
    std::uint32_t m_error_count{0};

    std::mutex m_queue_mutex;
    std::condition_variable_any m_queue_cv;
    std::optional<PendingParse> m_pending;
    std::jthread m_worker;
};

}  // namespace uyawa::syntax
