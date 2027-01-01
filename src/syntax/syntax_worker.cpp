// /////////////////////////////////////////////////////////////////////////////
// Name:        src/syntax/syntax_worker.cpp
// Purpose:     Background std::jthread Tree-sitter incremental parser & highlighter
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/syntax/syntax_worker.hpp"

#include <algorithm>
#include <array>
#include <cctype>

namespace uyawa::syntax {

namespace {

[[nodiscard]] bool is_ident_start(char ch) noexcept {
    const auto u = static_cast<unsigned char>(ch);
    return std::isalpha(u) != 0 || ch == '_';
}

[[nodiscard]] bool is_ident_body(char ch) noexcept {
    const auto u = static_cast<unsigned char>(ch);
    return std::isalnum(u) != 0 || ch == '_';
}

[[nodiscard]] bool is_keyword(std::string_view word, LanguageId lang) noexcept {
    constexpr std::array<std::string_view, 36> CPP_KW{{
        "auto",    "break",     "case",      "catch",    "class",   "concept",
        "const",   "consteval", "constexpr", "continue", "default", "delete",
        "do",      "else",      "enum",      "explicit", "false",   "for",
        "if",      "inline",    "namespace", "noexcept", "nullptr", "override",
        "private", "protected", "public",    "requires", "return",  "sizeof",
        "static",  "struct",    "switch",    "template", "true",    "using",
    }};
    constexpr std::array<std::string_view, 22> PY_KW{{
        "and",  "as",   "async", "await", "break",  "class", "continue", "def",
        "elif", "else", "False", "for",   "from",   "if",    "import",   "in",
        "None", "not",  "or",    "pass",  "return", "True",
    }};
    constexpr std::array<std::string_view, 20> RUST_KW{{
        "as",  "async", "await", "const", "else", "enum", "fn",     "for",    "if",    "impl",
        "let", "loop",  "match", "mod",   "mut",  "pub",  "return", "struct", "trait", "use",
    }};
    constexpr std::array<std::string_view, 27> QML_KW{{
        "alias",    "as",       "break",  "case",   "component", "const",    "continue",
        "default",  "else",     "enum",   "false",  "for",       "function", "if",
        "import",   "let",      "new",    "null",   "on",        "pragma",   "property",
        "readonly", "required", "return", "signal", "true",      "var",
    }};
    constexpr std::array<std::string_view, 44> JS_TS_KW{{
        "as",       "async",    "await",      "break",   "case",    "catch",      "class",
        "const",    "continue", "debugger",   "default", "delete",  "do",         "else",
        "enum",     "export",   "extends",    "false",   "finally", "for",        "from",
        "function", "if",       "implements", "import",  "in",      "instanceof", "interface",
        "let",      "new",      "null",       "of",      "private", "protected",  "public",
        "readonly", "return",   "static",     "super",   "switch",  "this",       "throw",
        "true",     "try",
    }};
    constexpr std::array<std::string_view, 7> JS_TS_KW2{{
        "type",
        "typeof",
        "undefined",
        "var",
        "void",
        "while",
        "yield",
    }};

    if (lang == LanguageId::PYTHON) {
        return std::find(PY_KW.begin(), PY_KW.end(), word) != PY_KW.end();
    }
    if (lang == LanguageId::RUST) {
        return std::find(RUST_KW.begin(), RUST_KW.end(), word) != RUST_KW.end();
    }
    if (lang == LanguageId::QML) {
        return std::find(QML_KW.begin(), QML_KW.end(), word) != QML_KW.end();
    }
    if (lang == LanguageId::JAVASCRIPT || lang == LanguageId::TYPESCRIPT) {
        return std::find(JS_TS_KW.begin(), JS_TS_KW.end(), word) != JS_TS_KW.end() ||
               std::find(JS_TS_KW2.begin(), JS_TS_KW2.end(), word) != JS_TS_KW2.end();
    }
    return std::find(CPP_KW.begin(), CPP_KW.end(), word) != CPP_KW.end();
}

[[nodiscard]] bool is_css_ident(char ch) noexcept {
    const auto u = static_cast<unsigned char>(ch);
    return std::isalnum(u) != 0 || ch == '-' || ch == '_';
}

void highlight_html_line(std::string_view line, std::vector<HighlightSpan> &spans) {
    const std::size_t n = line.size();
    std::size_t i = 0U;
    while (i < n) {
        if (line.substr(i).starts_with("<!--")) {
            const auto end = line.find("-->", i + 4U);
            const std::size_t stop = (end == std::string_view::npos) ? n : (end + 3U);
            spans.push_back(HighlightSpan{static_cast<std::uint32_t>(i),
                                          static_cast<std::uint32_t>(stop),
                                          SyntaxTokenKind::COMMENT});
            i = stop;
            continue;
        }
        if (line[i] == '&') {
            const auto semi = line.find(';', i + 1U);
            if (semi != std::string_view::npos && semi - i <= 10U) {
                spans.push_back(HighlightSpan{static_cast<std::uint32_t>(i),
                                              static_cast<std::uint32_t>(semi + 1U),
                                              SyntaxTokenKind::CONSTANT});
                i = semi + 1U;
                continue;
            }
        }
        if (line[i] == '<' && i + 1U < n &&
            (std::isalpha(static_cast<unsigned char>(line[i + 1U])) != 0 || line[i + 1U] == '/' ||
             line[i + 1U] == '!')) {
            const std::size_t lt = i;
            ++i;
            if (i < n && line[i] == '!') {
                const auto gt = line.find('>', i);
                const std::size_t stop = (gt == std::string_view::npos) ? n : (gt + 1U);
                spans.push_back(HighlightSpan{static_cast<std::uint32_t>(lt),
                                              static_cast<std::uint32_t>(stop),
                                              SyntaxTokenKind::MACRO});
                i = stop;
                continue;
            }
            if (i < n && line[i] == '/') {
                ++i;
            }
            spans.push_back(HighlightSpan{static_cast<std::uint32_t>(lt),
                                          static_cast<std::uint32_t>(i),
                                          SyntaxTokenKind::OPERATOR});
            const std::size_t tag_start = i;
            while (i < n && (is_css_ident(line[i]) || line[i] == ':')) {
                ++i;
            }
            if (i > tag_start) {
                spans.push_back(HighlightSpan{static_cast<std::uint32_t>(tag_start),
                                              static_cast<std::uint32_t>(i),
                                              SyntaxTokenKind::KEYWORD});
            }
            bool closed_self = false;
            while (i < n && line[i] != '>') {
                if (line[i] == '/' && i + 1U < n && line[i + 1U] == '>') {
                    spans.push_back(HighlightSpan{static_cast<std::uint32_t>(i),
                                                  static_cast<std::uint32_t>(i + 2U),
                                                  SyntaxTokenKind::OPERATOR});
                    i += 2U;
                    closed_self = true;
                    break;
                }
                if (line[i] == '"' || line[i] == '\'') {
                    const char q = line[i];
                    const std::size_t s0 = i++;
                    while (i < n && line[i] != q) {
                        ++i;
                    }
                    if (i < n) {
                        ++i;
                    }
                    spans.push_back(HighlightSpan{static_cast<std::uint32_t>(s0),
                                                  static_cast<std::uint32_t>(i),
                                                  SyntaxTokenKind::STRING});
                    continue;
                }
                if (is_css_ident(line[i]) || line[i] == ':' || line[i] == '@' || line[i] == '.') {
                    const std::size_t a0 = i++;
                    while (i < n && (is_css_ident(line[i]) || line[i] == ':')) {
                        ++i;
                    }
                    spans.push_back(HighlightSpan{static_cast<std::uint32_t>(a0),
                                                  static_cast<std::uint32_t>(i),
                                                  SyntaxTokenKind::PROPERTY});
                    continue;
                }
                if (line[i] == '=') {
                    spans.push_back(HighlightSpan{static_cast<std::uint32_t>(i),
                                                  static_cast<std::uint32_t>(i + 1U),
                                                  SyntaxTokenKind::OPERATOR});
                }
                ++i;
            }
            if (!closed_self && i < n && line[i] == '>') {
                spans.push_back(HighlightSpan{static_cast<std::uint32_t>(i),
                                              static_cast<std::uint32_t>(i + 1U),
                                              SyntaxTokenKind::OPERATOR});
                ++i;
            }
            continue;
        }
        ++i;
    }
}

void highlight_css_line(std::string_view line, std::vector<HighlightSpan> &spans) {
    const std::size_t n = line.size();
    std::size_t i = 0U;
    const bool has_colon_decl =
        line.find(':') != std::string_view::npos && line.find('{') == std::string_view::npos;

    while (i < n) {
        if (i + 1U < n && line[i] == '/' && line[i + 1U] == '*') {
            const auto end = line.find("*/", i + 2U);
            const std::size_t stop = (end == std::string_view::npos) ? n : (end + 2U);
            spans.push_back(HighlightSpan{static_cast<std::uint32_t>(i),
                                          static_cast<std::uint32_t>(stop),
                                          SyntaxTokenKind::COMMENT});
            i = stop;
            continue;
        }
        if (i + 1U < n && line[i] == '/' && line[i + 1U] == '/') {
            spans.push_back(HighlightSpan{static_cast<std::uint32_t>(i),
                                          static_cast<std::uint32_t>(n), SyntaxTokenKind::COMMENT});
            break;
        }
        if (line[i] == '"' || line[i] == '\'') {
            const char q = line[i];
            const std::size_t s0 = i++;
            while (i < n && line[i] != q) {
                if (line[i] == '\\' && i + 1U < n) {
                    ++i;
                }
                ++i;
            }
            if (i < n) {
                ++i;
            }
            spans.push_back(HighlightSpan{static_cast<std::uint32_t>(s0),
                                          static_cast<std::uint32_t>(i), SyntaxTokenKind::STRING});
            continue;
        }
        // @media, @keyframes, @import, @layer -> KEYWORD
        if (line[i] == '@') {
            const std::size_t s0 = i++;
            while (i < n && is_css_ident(line[i])) {
                ++i;
            }
            spans.push_back(HighlightSpan{static_cast<std::uint32_t>(s0),
                                          static_cast<std::uint32_t>(i), SyntaxTokenKind::KEYWORD});
            continue;
        }
        // CSS custom properties (--brand-color) -> MACRO
        if (i + 1U < n && line[i] == '-' && line[i + 1U] == '-') {
            const std::size_t s0 = i;
            i += 2U;
            while (i < n && is_css_ident(line[i])) {
                ++i;
            }
            spans.push_back(HighlightSpan{static_cast<std::uint32_t>(s0),
                                          static_cast<std::uint32_t>(i), SyntaxTokenKind::MACRO});
            continue;
        }
        // #id selector (BLUE -> FUNCTION) vs #hex color value (NUMBER)
        if (line[i] == '#' && i + 1U < n && is_css_ident(line[i + 1U])) {
            const std::size_t s0 = i++;
            while (i < n && is_css_ident(line[i])) {
                ++i;
            }
            const bool is_hex_val = has_colon_decl && (s0 > line.find(':'));
            spans.push_back(
                HighlightSpan{static_cast<std::uint32_t>(s0), static_cast<std::uint32_t>(i),
                              is_hex_val ? SyntaxTokenKind::NUMBER : SyntaxTokenKind::FUNCTION});
            continue;
        }
        // .class selector (YELLOW/GOLD -> TYPE)
        if (line[i] == '.' && i + 1U < n &&
            (std::isalpha(static_cast<unsigned char>(line[i + 1U])) != 0 || line[i + 1U] == '_' ||
             line[i + 1U] == '-')) {
            const std::size_t s0 = i++;
            while (i < n && is_css_ident(line[i])) {
                ++i;
            }
            spans.push_back(HighlightSpan{static_cast<std::uint32_t>(s0),
                                          static_cast<std::uint32_t>(i), SyntaxTokenKind::TYPE});
            continue;
        }
        // :pseudo-class / ::pseudo-element -> CONSTANT
        if (line[i] == ':' && !has_colon_decl && i + 1U < n &&
            (is_css_ident(line[i + 1U]) || line[i + 1U] == ':')) {
            const std::size_t s0 = i++;
            if (i < n && line[i] == ':') {
                ++i;
            }
            while (i < n && is_css_ident(line[i])) {
                ++i;
            }
            spans.push_back(HighlightSpan{static_cast<std::uint32_t>(s0),
                                          static_cast<std::uint32_t>(i),
                                          SyntaxTokenKind::CONSTANT});
            continue;
        }
        if (line[i] == '!' && line.substr(i).starts_with("!important")) {
            spans.push_back(HighlightSpan{static_cast<std::uint32_t>(i),
                                          static_cast<std::uint32_t>(i + 10U),
                                          SyntaxTokenKind::KEYWORD});
            i += 10U;
            continue;
        }
        if (std::isdigit(static_cast<unsigned char>(line[i])) != 0) {
            const std::size_t s0 = i++;
            while (i < n && (std::isalnum(static_cast<unsigned char>(line[i])) != 0 ||
                             line[i] == '.' || line[i] == '%')) {
                ++i;
            }
            spans.push_back(HighlightSpan{static_cast<std::uint32_t>(s0),
                                          static_cast<std::uint32_t>(i), SyntaxTokenKind::NUMBER});
            continue;
        }
        if (std::isalpha(static_cast<unsigned char>(line[i])) != 0 || line[i] == '_') {
            const std::size_t s0 = i++;
            while (i < n && is_css_ident(line[i])) {
                ++i;
            }
            std::size_t look = i;
            while (look < n && line[look] == ' ') {
                ++look;
            }
            if (look < n && line[look] == '(') {
                spans.push_back(HighlightSpan{static_cast<std::uint32_t>(s0),
                                              static_cast<std::uint32_t>(i),
                                              SyntaxTokenKind::FUNCTION});
            } else if (look < n && line[look] == ':' && has_colon_decl) {
                spans.push_back(HighlightSpan{static_cast<std::uint32_t>(s0),
                                              static_cast<std::uint32_t>(i),
                                              SyntaxTokenKind::PROPERTY});
            } else if (!has_colon_decl) {
                spans.push_back(HighlightSpan{static_cast<std::uint32_t>(s0),
                                              static_cast<std::uint32_t>(i),
                                              SyntaxTokenKind::KEYWORD});
            }
            continue;
        }
        ++i;
    }
}

void highlight_markdown_line(std::string_view line, std::vector<HighlightSpan> &spans) {
    const std::size_t n = line.size();
    std::size_t ws = 0U;
    while (ws < n && (line[ws] == ' ' || line[ws] == '\t')) {
        ++ws;
    }
    if (ws < n && line[ws] == '#') {
        spans.push_back(HighlightSpan{static_cast<std::uint32_t>(ws), static_cast<std::uint32_t>(n),
                                      SyntaxTokenKind::KEYWORD});
        return;
    }
    if (ws < n && line[ws] == '>') {
        spans.push_back(HighlightSpan{static_cast<std::uint32_t>(ws), static_cast<std::uint32_t>(n),
                                      SyntaxTokenKind::COMMENT});
        return;
    }
    if (line.substr(ws).starts_with("```")) {
        spans.push_back(HighlightSpan{static_cast<std::uint32_t>(ws), static_cast<std::uint32_t>(n),
                                      SyntaxTokenKind::MACRO});
        return;
    }
    if (line.find('<') != std::string_view::npos && line.find('>') != std::string_view::npos) {
        highlight_html_line(line, spans);
        return;
    }
    std::size_t i = 0U;
    while (i < n) {
        if (line[i] == '`') {
            const auto close = line.find('`', i + 1U);
            if (close != std::string_view::npos) {
                spans.push_back(HighlightSpan{static_cast<std::uint32_t>(i),
                                              static_cast<std::uint32_t>(close + 1U),
                                              SyntaxTokenKind::STRING});
                i = close + 1U;
                continue;
            }
        }
        if (i + 1U < n && line[i] == '*' && line[i + 1U] == '*') {
            const auto close = line.find("**", i + 2U);
            if (close != std::string_view::npos) {
                spans.push_back(HighlightSpan{static_cast<std::uint32_t>(i),
                                              static_cast<std::uint32_t>(close + 2U),
                                              SyntaxTokenKind::TYPE});
                i = close + 2U;
                continue;
            }
        }
        if (line[i] == '[') {
            const auto mid = line.find("](", i + 1U);
            if (mid != std::string_view::npos) {
                const auto end = line.find(')', mid + 2U);
                if (end != std::string_view::npos) {
                    spans.push_back(HighlightSpan{static_cast<std::uint32_t>(i),
                                                  static_cast<std::uint32_t>(mid + 1U),
                                                  SyntaxTokenKind::FUNCTION});
                    spans.push_back(HighlightSpan{static_cast<std::uint32_t>(mid + 1U),
                                                  static_cast<std::uint32_t>(end + 1U),
                                                  SyntaxTokenKind::STRING});
                    i = end + 1U;
                    continue;
                }
            }
        }
        ++i;
    }
}

[[nodiscard]] bool is_builtin_type(std::string_view word) noexcept {
    constexpr std::array<std::string_view, 32> TYPES{{
        "bool",      "char",
        "double",    "float",
        "int",       "long",
        "short",     "size_t",
        "std",       "uint8_t",
        "uint16_t",  "uint32_t",
        "uint64_t",  "int32_t",
        "int64_t",   "void",
        "i32",       "u32",
        "string",    "real",
        "color",     "url",
        "Item",      "Rectangle",
        "Window",    "ApplicationWindow",
        "Text",      "Column",
        "Row",       "ColumnLayout",
        "RowLayout", "MouseArea",
    }};
    return std::find(TYPES.begin(), TYPES.end(), word) != TYPES.end();
}

}  // namespace

[[nodiscard]] bool lang_supports_c_block_comments(LanguageId lang) noexcept {
    switch (lang) {
        case LanguageId::C:
        case LanguageId::CPP:
        case LanguageId::RUST:
        case LanguageId::JAVASCRIPT:
        case LanguageId::TYPESCRIPT:
        case LanguageId::GO:
        case LanguageId::KOTLIN:
        case LanguageId::QML:
        case LanguageId::CSS:
        case LanguageId::SQL:
            return true;
        default:
            return false;
    }
}

std::vector<HighlightSpan> highlight_line_fast(std::string_view line_utf8, LanguageId lang,
                                               LineHighlightState entry_state,
                                               LineHighlightState *out_exit_state) {
    LineHighlightState state = entry_state;
    auto finish = [&](std::vector<HighlightSpan> &&spans) -> std::vector<HighlightSpan> {
        if (out_exit_state != nullptr) {
            *out_exit_state = state;
        }
        return std::move(spans);
    };

    std::vector<HighlightSpan> spans;
    if (line_utf8.empty() || lang == LanguageId::PLAIN_TEXT) {
        return finish(std::move(spans));
    }

    const std::size_t n = line_utf8.size();

    if (lang == LanguageId::HTML) {
        std::size_t pos = 0U;
        if (state == LineHighlightState::BLOCK_COMMENT_HTML) {
            const auto close = line_utf8.find("-->");
            if (close == std::string_view::npos) {
                spans.push_back(
                    HighlightSpan{0U, static_cast<std::uint32_t>(n), SyntaxTokenKind::COMMENT});
                return finish(std::move(spans));
            }
            spans.push_back(HighlightSpan{0U, static_cast<std::uint32_t>(close + 3U),
                                          SyntaxTokenKind::COMMENT});
            pos = close + 3U;
            state = LineHighlightState::NORMAL;
        }
        // Check if the remainder opens an unclosed <!-- comment.
        const std::string_view rem = line_utf8.substr(pos);
        const auto open = rem.find("<!--");
        if (open != std::string_view::npos &&
            rem.find("-->", open + 4U) == std::string_view::npos) {
            std::vector<HighlightSpan> before;
            highlight_html_line(rem.substr(0U, open), before);
            for (auto &sp : before) {
                sp.m_start_byte += static_cast<std::uint32_t>(pos);
                sp.m_end_byte += static_cast<std::uint32_t>(pos);
                spans.push_back(sp);
            }
            spans.push_back(HighlightSpan{static_cast<std::uint32_t>(pos + open),
                                          static_cast<std::uint32_t>(n), SyntaxTokenKind::COMMENT});
            state = LineHighlightState::BLOCK_COMMENT_HTML;
            return finish(std::move(spans));
        }
        std::vector<HighlightSpan> sub;
        highlight_html_line(rem, sub);
        for (auto &sp : sub) {
            sp.m_start_byte += static_cast<std::uint32_t>(pos);
            sp.m_end_byte += static_cast<std::uint32_t>(pos);
            spans.push_back(sp);
        }
        return finish(std::move(spans));
    }

    if (lang == LanguageId::CSS) {
        std::size_t pos = 0U;
        if (state == LineHighlightState::BLOCK_COMMENT_C) {
            const auto close = line_utf8.find("*/");
            if (close == std::string_view::npos) {
                spans.push_back(
                    HighlightSpan{0U, static_cast<std::uint32_t>(n), SyntaxTokenKind::COMMENT});
                return finish(std::move(spans));
            }
            spans.push_back(HighlightSpan{0U, static_cast<std::uint32_t>(close + 2U),
                                          SyntaxTokenKind::COMMENT});
            pos = close + 2U;
            state = LineHighlightState::NORMAL;
        }
        const std::string_view rem = line_utf8.substr(pos);
        const auto open = rem.find("/*");
        if (open != std::string_view::npos && rem.find("*/", open + 2U) == std::string_view::npos) {
            std::vector<HighlightSpan> before;
            highlight_css_line(rem.substr(0U, open), before);
            for (auto &sp : before) {
                sp.m_start_byte += static_cast<std::uint32_t>(pos);
                sp.m_end_byte += static_cast<std::uint32_t>(pos);
                spans.push_back(sp);
            }
            spans.push_back(HighlightSpan{static_cast<std::uint32_t>(pos + open),
                                          static_cast<std::uint32_t>(n), SyntaxTokenKind::COMMENT});
            state = LineHighlightState::BLOCK_COMMENT_C;
            return finish(std::move(spans));
        }
        std::vector<HighlightSpan> sub;
        highlight_css_line(rem, sub);
        for (auto &sp : sub) {
            sp.m_start_byte += static_cast<std::uint32_t>(pos);
            sp.m_end_byte += static_cast<std::uint32_t>(pos);
            spans.push_back(sp);
        }
        return finish(std::move(spans));
    }

    if (lang == LanguageId::MARKDOWN) {
        highlight_markdown_line(line_utf8, spans);
        return finish(std::move(spans));
    }

    std::size_t i = 0U;

    // Handle active multi-line comment / Python docstring carried over from previous line.
    if (state == LineHighlightState::BLOCK_COMMENT_C) {
        const auto close = line_utf8.find("*/");
        if (close == std::string_view::npos) {
            spans.push_back(
                HighlightSpan{0U, static_cast<std::uint32_t>(n), SyntaxTokenKind::COMMENT});
            return finish(std::move(spans));
        }
        spans.push_back(
            HighlightSpan{0U, static_cast<std::uint32_t>(close + 2U), SyntaxTokenKind::COMMENT});
        i = close + 2U;
        state = LineHighlightState::NORMAL;
    } else if (state == LineHighlightState::PYTHON_TRIPLE_DOUBLE ||
               state == LineHighlightState::PYTHON_TRIPLE_SINGLE) {
        const std::string_view delim =
            (state == LineHighlightState::PYTHON_TRIPLE_DOUBLE) ? "\"\"\"" : "'''";
        const auto close = line_utf8.find(delim);
        if (close == std::string_view::npos) {
            spans.push_back(
                HighlightSpan{0U, static_cast<std::uint32_t>(n), SyntaxTokenKind::COMMENT});
            return finish(std::move(spans));
        }
        spans.push_back(
            HighlightSpan{0U, static_cast<std::uint32_t>(close + 3U), SyntaxTokenKind::COMMENT});
        i = close + 3U;
        state = LineHighlightState::NORMAL;
    }

    // Preprocessor / macro line (#include, #pragma, #define) for C/C++
    if (i == 0U && (lang == LanguageId::C || lang == LanguageId::CPP)) {
        std::size_t ws = 0U;
        while (ws < n && (line_utf8[ws] == ' ' || line_utf8[ws] == '\t')) {
            ++ws;
        }
        if (ws < n && line_utf8[ws] == '#') {
            std::size_t end = ws + 1U;
            while (end < n && is_ident_body(line_utf8[end])) {
                ++end;
            }
            spans.push_back(HighlightSpan{static_cast<std::uint32_t>(ws),
                                          static_cast<std::uint32_t>(end), SyntaxTokenKind::MACRO});
            i = end;
        }
    }

    const bool c_block_comments = lang_supports_c_block_comments(lang);

    while (i < n) {
        const char ch = line_utf8[i];

        // Multi-line C-style block comments: /* ... */ and /** ... */
        if (c_block_comments && ch == '/' && i + 1U < n && line_utf8[i + 1U] == '*') {
            const auto close = line_utf8.find("*/", i + 2U);
            if (close == std::string_view::npos) {
                spans.push_back(HighlightSpan{static_cast<std::uint32_t>(i),
                                              static_cast<std::uint32_t>(n),
                                              SyntaxTokenKind::COMMENT});
                state = LineHighlightState::BLOCK_COMMENT_C;
                break;
            }
            spans.push_back(HighlightSpan{static_cast<std::uint32_t>(i),
                                          static_cast<std::uint32_t>(close + 2U),
                                          SyntaxTokenKind::COMMENT});
            i = close + 2U;
            continue;
        }

        // Python triple-quoted docstrings/comments: """ ... """ or ''' ... '''
        if (lang == LanguageId::PYTHON && i + 2U < n &&
            ((ch == '"' && line_utf8[i + 1U] == '"' && line_utf8[i + 2U] == '"') ||
             (ch == '\'' && line_utf8[i + 1U] == '\'' && line_utf8[i + 2U] == '\''))) {
            const std::string_view delim = (ch == '"') ? "\"\"\"" : "'''";
            const auto close = line_utf8.find(delim, i + 3U);
            if (close == std::string_view::npos) {
                spans.push_back(HighlightSpan{static_cast<std::uint32_t>(i),
                                              static_cast<std::uint32_t>(n),
                                              SyntaxTokenKind::COMMENT});
                state = (ch == '"') ? LineHighlightState::PYTHON_TRIPLE_DOUBLE
                                    : LineHighlightState::PYTHON_TRIPLE_SINGLE;
                break;
            }
            spans.push_back(HighlightSpan{static_cast<std::uint32_t>(i),
                                          static_cast<std::uint32_t>(close + 3U),
                                          SyntaxTokenKind::COMMENT});
            i = close + 3U;
            continue;
        }

        // Line comments: // (C/C++/Rust/JS/TS), -- (SQL), or # (Python/Bash/CMake/Elixir/R)
        if ((ch == '/' && i + 1U < n && line_utf8[i + 1U] == '/') ||
            (ch == '-' && i + 1U < n && line_utf8[i + 1U] == '-' && lang == LanguageId::SQL) ||
            (ch == '#' &&
             (lang == LanguageId::PYTHON || lang == LanguageId::BASH || lang == LanguageId::CMAKE ||
              lang == LanguageId::ELIXIR || lang == LanguageId::R))) {
            spans.push_back(HighlightSpan{static_cast<std::uint32_t>(i),
                                          static_cast<std::uint32_t>(n), SyntaxTokenKind::COMMENT});
            break;
        }

        // Quoted strings ("...", '...', or JS/TS template literal `...`)
        if (ch == '"' || ch == '\'' ||
            (ch == '`' && (lang == LanguageId::JAVASCRIPT || lang == LanguageId::TYPESCRIPT))) {
            const std::size_t start = i;
            const char quote = ch;
            ++i;
            while (i < n) {
                if (line_utf8[i] == '\\' && i + 1U < n) {
                    i += 2U;
                    continue;
                }
                if (line_utf8[i] == quote) {
                    ++i;
                    break;
                }
                ++i;
            }
            spans.push_back(HighlightSpan{static_cast<std::uint32_t>(start),
                                          static_cast<std::uint32_t>(i), SyntaxTokenKind::STRING});
            continue;
        }

        // Numeric literals
        if (std::isdigit(static_cast<unsigned char>(ch)) != 0) {
            const std::size_t start = i;
            ++i;
            while (i < n && (std::isalnum(static_cast<unsigned char>(line_utf8[i])) != 0 ||
                             line_utf8[i] == '.' || line_utf8[i] == '_')) {
                ++i;
            }
            spans.push_back(HighlightSpan{static_cast<std::uint32_t>(start),
                                          static_cast<std::uint32_t>(i), SyntaxTokenKind::NUMBER});
            continue;
        }

        // Identifiers, keywords, types, and function calls
        if (is_ident_start(ch)) {
            const std::size_t start = i;
            ++i;
            while (i < n && is_ident_body(line_utf8[i])) {
                ++i;
            }
            const std::string_view word = line_utf8.substr(start, i - start);
            SyntaxTokenKind kind = SyntaxTokenKind::PLAIN;
            if (is_keyword(word, lang)) {
                kind = SyntaxTokenKind::KEYWORD;
            } else if (is_builtin_type(word) ||
                       (std::isupper(static_cast<unsigned char>(word[0])) != 0 &&
                        word.size() > 1U)) {
                kind = SyntaxTokenKind::TYPE;
            } else if (i < n && line_utf8[i] == '(') {
                kind = SyntaxTokenKind::FUNCTION;
            }
            if (kind != SyntaxTokenKind::PLAIN) {
                spans.push_back(HighlightSpan{static_cast<std::uint32_t>(start),
                                              static_cast<std::uint32_t>(i), kind});
            }
            continue;
        }

        ++i;
    }
    return finish(std::move(spans));
}

LineHighlightState advance_line_highlight_state(std::string_view line_utf8, LanguageId lang,
                                                LineHighlightState entry_state) noexcept {
    if (line_utf8.empty() || lang == LanguageId::PLAIN_TEXT || lang == LanguageId::MARKDOWN) {
        return entry_state;
    }
    const std::size_t n = line_utf8.size();
    LineHighlightState state = entry_state;
    std::size_t i = 0U;

    if (lang == LanguageId::HTML) {
        while (i < n) {
            if (state == LineHighlightState::BLOCK_COMMENT_HTML) {
                const auto close = line_utf8.find("-->", i);
                if (close == std::string_view::npos) {
                    return LineHighlightState::BLOCK_COMMENT_HTML;
                }
                state = LineHighlightState::NORMAL;
                i = close + 3U;
            } else {
                const auto open = line_utf8.find("<!--", i);
                if (open == std::string_view::npos) {
                    return LineHighlightState::NORMAL;
                }
                state = LineHighlightState::BLOCK_COMMENT_HTML;
                i = open + 4U;
            }
        }
        return state;
    }

    const bool c_block = lang_supports_c_block_comments(lang);
    const bool py = (lang == LanguageId::PYTHON);
    if (!c_block && !py) {
        return LineHighlightState::NORMAL;
    }

    while (i < n) {
        if (state == LineHighlightState::BLOCK_COMMENT_C) {
            const auto close = line_utf8.find("*/", i);
            if (close == std::string_view::npos) {
                return LineHighlightState::BLOCK_COMMENT_C;
            }
            state = LineHighlightState::NORMAL;
            i = close + 2U;
            continue;
        }
        if (state == LineHighlightState::PYTHON_TRIPLE_DOUBLE ||
            state == LineHighlightState::PYTHON_TRIPLE_SINGLE) {
            const std::string_view delim =
                (state == LineHighlightState::PYTHON_TRIPLE_DOUBLE) ? "\"\"\"" : "'''";
            const auto close = line_utf8.find(delim, i);
            if (close == std::string_view::npos) {
                return state;
            }
            state = LineHighlightState::NORMAL;
            i = close + 3U;
            continue;
        }

        const char ch = line_utf8[i];
        if (c_block && ch == '/' && i + 1U < n && line_utf8[i + 1U] == '/') {
            return LineHighlightState::NORMAL;
        }
        if (py && ch == '#') {
            return LineHighlightState::NORMAL;
        }
        if (c_block && ch == '/' && i + 1U < n && line_utf8[i + 1U] == '*') {
            state = LineHighlightState::BLOCK_COMMENT_C;
            i += 2U;
            continue;
        }
        if (py && i + 2U < n &&
            ((ch == '"' && line_utf8[i + 1U] == '"' && line_utf8[i + 2U] == '"') ||
             (ch == '\'' && line_utf8[i + 1U] == '\'' && line_utf8[i + 2U] == '\''))) {
            state = (ch == '"') ? LineHighlightState::PYTHON_TRIPLE_DOUBLE
                                : LineHighlightState::PYTHON_TRIPLE_SINGLE;
            i += 3U;
            continue;
        }
        if (ch == '"' || ch == '\'' ||
            (ch == '`' && (lang == LanguageId::JAVASCRIPT || lang == LanguageId::TYPESCRIPT))) {
            const char q = ch;
            ++i;
            while (i < n) {
                if (line_utf8[i] == '\\' && i + 1U < n) {
                    i += 2U;
                    continue;
                }
                if (line_utf8[i] == q) {
                    ++i;
                    break;
                }
                ++i;
            }
            continue;
        }
        ++i;
    }
    return state;
}

uyawa::core::ByteRange expand_selection_ast(const TSTree *tree,
                                            uyawa::core::ByteRange current) noexcept {
    if (tree == nullptr) {
        return current;
    }
    const TSNode root = ts_tree_root_node(tree);
    TSNode node = ts_node_descendant_for_byte_range(root, static_cast<uint32_t>(current.m_start),
                                                    static_cast<uint32_t>(current.m_end));

    while (!ts_node_is_null(node)) {
        const uyawa::core::ByteRange nr{ts_node_start_byte(node), ts_node_end_byte(node)};
        if (nr.m_start < current.m_start || nr.m_end > current.m_end) {
            return nr;
        }
        node = ts_node_parent(node);
    }
    return current;
}

SyntaxWorker::SyntaxWorker(ParseCompletedCallback on_completed)
    : m_on_completed(std::move(on_completed)),
      m_thread([this](std::stop_token stop) { WorkerLoop(stop); }) {}

SyntaxWorker::~SyntaxWorker() {
    m_thread.request_stop();
    m_cv.notify_all();
}

void SyntaxWorker::SubmitParse(std::string source_utf8, std::uint64_t version,
                               const TSLanguage *language,
                               std::optional<uyawa::core::EditEvent> edit) {
    {
        std::lock_guard lock(m_mutex);
        m_pending = ParseRequest{std::move(source_utf8), version, language, std::move(edit)};
    }
    m_cv.notify_one();
}

ParseSnapshot SyntaxWorker::LatestSnapshot() const {
    std::lock_guard lock(m_mutex);
    return m_latest_snapshot;
}

uyawa::core::ByteRange SyntaxWorker::ExpandSelection(uyawa::core::ByteRange current) const {
    std::lock_guard lock(m_mutex);
    return expand_selection_ast(m_latest_tree.get(), current);
}

void SyntaxWorker::CollectErrors(TSNode node, std::vector<SyntaxDiagnostic> &out) {
    if (ts_node_is_null(node) || !ts_node_has_error(node)) {
        return;
    }
    if (ts_node_is_error(node) || ts_node_is_missing(node)) {
        const TSPoint pt = ts_node_start_point(node);
        out.push_back(SyntaxDiagnostic{
            uyawa::core::ByteRange{ts_node_start_byte(node), ts_node_end_byte(node)},
            uyawa::core::Point{pt.row, pt.column},
            ts_node_is_missing(node) ? "Missing syntax token" : "Syntax error"});
        return;
    }
    const uint32_t count = ts_node_child_count(node);
    for (uint32_t i = 0U; i < count; ++i) {
        CollectErrors(ts_node_child(node, i), out);
    }
}

void SyntaxWorker::WorkerLoop(std::stop_token stop) {
    TsParserPtr parser(ts_parser_new());
    const TSLanguage *active_lang = nullptr;

    while (!stop.stop_requested()) {
        ParseRequest req;
        {
            std::unique_lock lock(m_mutex);
            m_cv.wait(lock, stop, [this]() { return m_pending.has_value(); });
            if (stop.stop_requested() || !m_pending.has_value()) {
                break;
            }
            req = std::move(*m_pending);
            m_pending.reset();
        }

        if (req.m_language == nullptr) {
            continue;
        }
        if (req.m_language != active_lang) {
            ts_parser_set_language(parser.get(), req.m_language);
            active_lang = req.m_language;
        }

        TsTreePtr prev_tree;
        {
            std::lock_guard lock(m_mutex);
            if (m_latest_tree != nullptr && req.m_edit.has_value()) {
                prev_tree = TsTreePtr(ts_tree_copy(m_latest_tree.get()));
                const TSInputEdit ts_edit = to_ts_input_edit(*req.m_edit);
                ts_tree_edit(prev_tree.get(), &ts_edit);
            }
        }

        TsTreePtr next_tree(ts_parser_parse_string(parser.get(), prev_tree.get(),
                                                   req.m_source.data(),
                                                   static_cast<uint32_t>(req.m_source.size())));

        std::vector<SyntaxDiagnostic> diags;
        if (next_tree != nullptr) {
            CollectErrors(ts_tree_root_node(next_tree.get()), diags);
        }

        ParseSnapshot snap;
        snap.m_version = req.m_version;
        snap.m_diagnostics = std::move(diags);
        snap.m_has_tree = (next_tree != nullptr);

        {
            std::lock_guard lock(m_mutex);
            m_latest_tree = std::move(next_tree);
            m_latest_snapshot = snap;
        }

        if (m_on_completed) {
            m_on_completed(snap);
        }
    }
}

}  // namespace uyawa::syntax
