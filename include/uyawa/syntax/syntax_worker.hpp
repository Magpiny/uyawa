// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/syntax/syntax_worker.hpp
// Purpose:     Background std::jthread Tree-sitter incremental parser & highlighter
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "uyawa/core/edit_event.hpp"
#include "uyawa/core/types.hpp"
#include "uyawa/syntax/grammar_loader.hpp"
#include "uyawa/syntax/ts_raii.hpp"
#include "uyawa/theme/tulivu_theme.hpp"

namespace uyawa::syntax {

enum class SyntaxTokenKind : std::uint8_t {
    PLAIN,
    KEYWORD,
    TYPE,
    FUNCTION,
    VARIABLE,
    PARAMETER,
    PROPERTY,
    STRING,
    NUMBER,
    CONSTANT,
    OPERATOR,
    COMMENT,
    MACRO
};

struct HighlightSpan {
    std::uint32_t m_start_byte{0};
    std::uint32_t m_end_byte{0};
    SyntaxTokenKind m_kind{SyntaxTokenKind::PLAIN};
};

struct SyntaxDiagnostic {
    uyawa::core::ByteRange m_range;
    uyawa::core::Point m_start_point;
    std::string m_message;
};

struct ParseSnapshot {
    std::uint64_t m_version{0};
    std::vector<SyntaxDiagnostic> m_diagnostics;
    bool m_has_tree{false};
};

using ParseCompletedCallback = std::function<void(const ParseSnapshot &)>;

/// @brief Maps a SyntaxTokenKind to the active MDL/Tulivu theme colour.
[[nodiscard]] constexpr std::uint32_t resolve_token_rgb(
    SyntaxTokenKind kind, const uyawa::theme::ThemeVariant &theme) noexcept {
    switch (kind) {
        case SyntaxTokenKind::PLAIN:
            return theme.m_ui.m_text_primary;
        case SyntaxTokenKind::KEYWORD:
            return theme.m_syntax.m_keyword;
        case SyntaxTokenKind::TYPE:
            return theme.m_syntax.m_type;
        case SyntaxTokenKind::FUNCTION:
            return theme.m_syntax.m_function;
        case SyntaxTokenKind::VARIABLE:
            return theme.m_syntax.m_variable;
        case SyntaxTokenKind::PARAMETER:
            return theme.m_syntax.m_parameter;
        case SyntaxTokenKind::PROPERTY:
            return theme.m_syntax.m_property;
        case SyntaxTokenKind::STRING:
            return theme.m_syntax.m_string;
        case SyntaxTokenKind::NUMBER:
            return theme.m_syntax.m_number;
        case SyntaxTokenKind::CONSTANT:
            return theme.m_syntax.m_constant;
        case SyntaxTokenKind::OPERATOR:
            return theme.m_syntax.m_operator_tok;
        case SyntaxTokenKind::COMMENT:
            return theme.m_syntax.m_comment;
        case SyntaxTokenKind::MACRO:
            return theme.m_syntax.m_macro;
    }
    return theme.m_ui.m_text_primary;
}

/// @brief Carry-over lexical state across line boundaries for multi-line comments/docstrings.
enum class LineHighlightState : std::uint8_t {
    NORMAL = 0,
    BLOCK_COMMENT_C = 1,       // /* ... */ and /** ... */
    BLOCK_COMMENT_HTML = 2,    // <!-- ... -->
    PYTHON_TRIPLE_DOUBLE = 3,  // """ ... """
    PYTHON_TRIPLE_SINGLE = 4,  // ''' ... '''
};

/// @brief Fast viewport line highlighter guaranteeing instant syntax colors before/without grammar.
[[nodiscard]] std::vector<HighlightSpan> highlight_line_fast(
    std::string_view line_utf8, LanguageId lang,
    LineHighlightState entry_state = LineHighlightState::NORMAL,
    LineHighlightState *out_exit_state = nullptr);

/// @brief Advances carry-over multi-line comment state across one line.
[[nodiscard]] LineHighlightState advance_line_highlight_state(
    std::string_view line_utf8, LanguageId lang, LineHighlightState entry_state) noexcept;

/// @brief Expands a byte selection outward to the smallest enclosing Tree-sitter AST node.
[[nodiscard]] uyawa::core::ByteRange expand_selection_ast(const TSTree *tree,
                                                          uyawa::core::ByteRange current) noexcept;

/// @brief Background std::jthread Tree-sitter incremental parser.
///
/// Thread-safety: SubmitParse() and LatestSnapshot() are thread-safe (guarded by m_mutex).
///                Never touches wxWidgets UI directly; callbacks should post via wxQueueEvent.
class SyntaxWorker {
   public:
    explicit SyntaxWorker(ParseCompletedCallback on_completed = {});
    ~SyntaxWorker();

    SyntaxWorker(const SyntaxWorker &) = delete;
    SyntaxWorker &operator=(const SyntaxWorker &) = delete;
    SyntaxWorker(SyntaxWorker &&) = delete;
    SyntaxWorker &operator=(SyntaxWorker &&) = delete;

    /// @brief Enqueues an incremental or full Tree-sitter parse off the UI thread.
    void SubmitParse(std::string source_utf8, std::uint64_t version, const TSLanguage *language,
                     std::optional<uyawa::core::EditEvent> edit = std::nullopt);

    [[nodiscard]] ParseSnapshot LatestSnapshot() const;

    /// @brief Structural AST selection expansion on the latest completed tree (thread-safe).
    [[nodiscard]] uyawa::core::ByteRange ExpandSelection(uyawa::core::ByteRange current) const;

   private:
    struct ParseRequest {
        std::string m_source;
        std::uint64_t m_version{0};
        const TSLanguage *m_language{nullptr};
        std::optional<uyawa::core::EditEvent> m_edit;
    };

    void WorkerLoop(std::stop_token stop);
    static void CollectErrors(TSNode node, std::vector<SyntaxDiagnostic> &out);

    ParseCompletedCallback m_on_completed;
    mutable std::mutex m_mutex;
    std::condition_variable_any m_cv;
    std::optional<ParseRequest> m_pending;
    TsTreePtr m_latest_tree;
    ParseSnapshot m_latest_snapshot;
    std::jthread m_thread;
};

}  // namespace uyawa::syntax
