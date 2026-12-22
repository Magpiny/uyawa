// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/services/markdown_parser.hpp
// Purpose:     Lightweight CommonMark/GFM block parser for native Markdown Preview
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace uyawa::services {

enum class MarkdownBlockKind : std::uint8_t {
    HEADING,
    PARAGRAPH,
    CODE_BLOCK,
    BLOCKQUOTE,
    LIST_ITEM,
    THEMATIC_BREAK,
    TABLE
};

struct MarkdownBlock {
    MarkdownBlockKind m_kind{MarkdownBlockKind::PARAGRAPH};
    std::uint8_t m_heading_level{0};  // 1..6 for HEADING
    std::string m_language{};         // Info string for CODE_BLOCK (e.g. "cpp", "python")
    std::string m_text{};             // Content text (or joined lines for CODE_BLOCK)
    std::vector<std::vector<std::string>> m_table_rows{};  // Populated for TABLE
};

/// @brief Parses CommonMark/GFM source into structured display blocks (zero webview deps).
[[nodiscard]] std::vector<MarkdownBlock> parse_markdown_blocks(std::string_view markdown_utf8);

}  // namespace uyawa::services
