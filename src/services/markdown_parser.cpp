// /////////////////////////////////////////////////////////////////////////////
// Name:        src/services/markdown_parser.cpp
// Purpose:     Lightweight CommonMark/GFM block parser implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/services/markdown_parser.hpp"

#include <algorithm>
#include <cctype>

namespace uyawa::services {

namespace {

[[nodiscard]] std::string_view trim_sv(std::string_view sv) noexcept {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r')) {
        sv.remove_prefix(1U);
    }
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r')) {
        sv.remove_suffix(1U);
    }
    return sv;
}

[[nodiscard]] bool is_thematic_break(std::string_view line) noexcept {
    const auto t = trim_sv(line);
    if (t.size() < 3U) {
        return false;
    }
    const char mark = t[0];
    if (mark != '-' && mark != '*' && mark != '_') {
        return false;
    }
    std::size_t count = 0U;
    for (const char ch : t) {
        if (ch == mark) {
            ++count;
        } else if (ch != ' ' && ch != '\t') {
            return false;
        }
    }
    return count >= 3U;
}

[[nodiscard]] bool is_table_separator(std::string_view line) noexcept {
    const auto t = trim_sv(line);
    if (t.find('|') == std::string_view::npos || t.find('-') == std::string_view::npos) {
        return false;
    }
    for (const char ch : t) {
        if (ch != '|' && ch != '-' && ch != ':' && ch != ' ' && ch != '\t') {
            return false;
        }
    }
    return true;
}

[[nodiscard]] std::vector<std::string> split_table_row(std::string_view line) {
    std::vector<std::string> cells;
    auto t = trim_sv(line);
    if (!t.empty() && t.front() == '|') {
        t.remove_prefix(1U);
    }
    if (!t.empty() && t.back() == '|') {
        t.remove_suffix(1U);
    }
    std::size_t start = 0U;
    while (start <= t.size()) {
        const auto bar = t.find('|', start);
        const std::string_view cell =
            (bar == std::string_view::npos) ? t.substr(start) : t.substr(start, bar - start);
        cells.emplace_back(trim_sv(cell));
        if (bar == std::string_view::npos) {
            break;
        }
        start = bar + 1U;
    }
    return cells;
}

[[nodiscard]] std::vector<std::string_view> split_lines(std::string_view text) {
    std::vector<std::string_view> lines;
    std::size_t start = 0U;
    while (start <= text.size()) {
        const auto nl = text.find('\n', start);
        if (nl == std::string_view::npos) {
            lines.push_back(text.substr(start));
            break;
        }
        auto seg = text.substr(start, nl - start);
        if (!seg.empty() && seg.back() == '\r') {
            seg.remove_suffix(1U);
        }
        lines.push_back(seg);
        start = nl + 1U;
    }
    return lines;
}

}  // namespace

std::vector<MarkdownBlock> parse_markdown_blocks(std::string_view markdown_utf8) {
    std::vector<MarkdownBlock> blocks;
    const auto lines = split_lines(markdown_utf8);

    std::size_t i = 0U;
    while (i < lines.size()) {
        const std::string_view raw = lines[i];
        const std::string_view trimmed = trim_sv(raw);

        if (trimmed.empty()) {
            ++i;
            continue;
        }

        // Fenced code block (``` or ~~~)
        if (trimmed.starts_with("```") || trimmed.starts_with("~~~")) {
            const char fence_ch = trimmed[0];
            std::string lang(trim_sv(trimmed.substr(3U)));
            std::string code;
            ++i;
            while (i < lines.size()) {
                const auto cur = trim_sv(lines[i]);
                if (cur.size() >= 3U && cur[0] == fence_ch && cur[1] == fence_ch &&
                    cur[2] == fence_ch) {
                    ++i;
                    break;
                }
                if (!code.empty()) {
                    code.push_back('\n');
                }
                code.append(lines[i]);
                ++i;
            }
            blocks.push_back(MarkdownBlock{
                .m_kind = MarkdownBlockKind::CODE_BLOCK,
                .m_heading_level = 0U,
                .m_language = std::move(lang),
                .m_text = std::move(code),
            });
            continue;
        }

        // ATX Heading (# .. ######)
        if (trimmed[0] == '#') {
            std::size_t level = 0U;
            while (level < trimmed.size() && level < 6U && trimmed[level] == '#') {
                ++level;
            }
            if (level < trimmed.size() && trimmed[level] == ' ') {
                blocks.push_back(MarkdownBlock{
                    .m_kind = MarkdownBlockKind::HEADING,
                    .m_heading_level = static_cast<std::uint8_t>(level),
                    .m_text = std::string(trim_sv(trimmed.substr(level + 1U))),
                });
                ++i;
                continue;
            }
        }

        // Thematic break (---, ***, ___)
        if (is_thematic_break(trimmed)) {
            blocks.push_back(MarkdownBlock{.m_kind = MarkdownBlockKind::THEMATIC_BREAK});
            ++i;
            continue;
        }

        // GFM Table (header | ... + separator | --- |)
        if (trimmed.find('|') != std::string_view::npos && i + 1U < lines.size() &&
            is_table_separator(lines[i + 1U])) {
            MarkdownBlock tbl;
            tbl.m_kind = MarkdownBlockKind::TABLE;
            tbl.m_table_rows.push_back(split_table_row(trimmed));
            i += 2U;  // Skip separator row
            while (i < lines.size()) {
                const auto row_t = trim_sv(lines[i]);
                if (row_t.empty() || row_t.find('|') == std::string_view::npos) {
                    break;
                }
                tbl.m_table_rows.push_back(split_table_row(row_t));
                ++i;
            }
            blocks.push_back(std::move(tbl));
            continue;
        }

        // Blockquote (> ...)
        if (trimmed.starts_with(">")) {
            std::string quote;
            while (i < lines.size()) {
                const auto q = trim_sv(lines[i]);
                if (!q.starts_with(">")) {
                    break;
                }
                if (!quote.empty()) {
                    quote.push_back('\n');
                }
                quote.append(trim_sv(q.substr(1U)));
                ++i;
            }
            blocks.push_back(MarkdownBlock{
                .m_kind = MarkdownBlockKind::BLOCKQUOTE,
                .m_text = std::move(quote),
            });
            continue;
        }

        // Unordered or ordered list item (- / * / 1.)
        if ((trimmed.size() >= 2U && (trimmed[0] == '-' || trimmed[0] == '*') &&
             trimmed[1] == ' ') ||
            (std::isdigit(static_cast<unsigned char>(trimmed[0])) != 0 &&
             trimmed.find(". ") != std::string_view::npos && trimmed.find(". ") <= 3U)) {
            const auto text = (trimmed[0] == '-' || trimmed[0] == '*')
                                  ? trim_sv(trimmed.substr(2U))
                                  : trim_sv(trimmed.substr(trimmed.find(". ") + 2U));
            blocks.push_back(MarkdownBlock{
                .m_kind = MarkdownBlockKind::LIST_ITEM,
                .m_text = std::string(text),
            });
            ++i;
            continue;
        }

        // Paragraph: merge consecutive non-special lines
        std::string para(trimmed);
        ++i;
        while (i < lines.size()) {
            const auto next_t = trim_sv(lines[i]);
            if (next_t.empty() || next_t.starts_with("#") || next_t.starts_with("```") ||
                next_t.starts_with("~~~") || next_t.starts_with(">") || is_thematic_break(next_t) ||
                (next_t.size() >= 2U && (next_t[0] == '-' || next_t[0] == '*') &&
                 next_t[1] == ' ')) {
                break;
            }
            para.push_back(' ');
            para.append(next_t);
            ++i;
        }
        blocks.push_back(MarkdownBlock{
            .m_kind = MarkdownBlockKind::PARAGRAPH,
            .m_text = std::move(para),
        });
    }

    return blocks;
}

}  // namespace uyawa::services
