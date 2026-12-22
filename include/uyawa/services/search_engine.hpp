// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/services/search_engine.hpp
// Purpose:     In-file & multi-file workspace literal and regex SearchEngine
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

#include "uyawa/core/text_buffer.hpp"
#include "uyawa/core/types.hpp"

namespace uyawa::services {

enum class CaseSensitivity : std::uint8_t { SENSITIVE, INSENSITIVE };

enum class SearchMode : std::uint8_t { LITERAL, REGEX };

enum class SearchError : std::uint8_t { EMPTY_PATTERN, INVALID_REGEX };

struct SearchOptions {
    CaseSensitivity m_case{CaseSensitivity::SENSITIVE};
    SearchMode m_mode{SearchMode::LITERAL};
    std::size_t m_max_matches{5000U};
};

struct SearchMatch {
    uyawa::core::ByteRange m_range;
    uyawa::core::Point m_point;
    std::string m_line_preview;
};

struct WorkspaceFileMatches {
    std::string m_relative_path;
    std::vector<SearchMatch> m_matches;
};

/// @brief Searches a single TextBuffer using literal or ECMAScript regex matching.
[[nodiscard]] auto search_buffer(const uyawa::core::TextBuffer &buffer, std::string_view pattern,
                                 SearchOptions options = {})
    -> std::expected<std::vector<SearchMatch>, SearchError>;

/// @brief Searches indexed workspace files off-thread, skipping binary files and respecting stop.
[[nodiscard]] auto search_workspace(const std::filesystem::path &root,
                                    std::span<const std::string> rel_paths,
                                    std::string_view pattern, SearchOptions options = {},
                                    std::stop_token stop = {})
    -> std::expected<std::vector<WorkspaceFileMatches>, SearchError>;

}  // namespace uyawa::services
