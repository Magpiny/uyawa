// /////////////////////////////////////////////////////////////////////////////
// Name:        src/services/search_engine.cpp
// Purpose:     In-file & multi-file workspace literal and regex SearchEngine
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/services/search_engine.hpp"

#include <algorithm>
#include <cctype>
#include <regex>

namespace uyawa::services {

namespace {

[[nodiscard]] std::string to_lower_copy(std::string_view sv) {
    std::string out(sv);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

}  // namespace

auto search_buffer(const uyawa::core::TextBuffer &buffer, std::string_view pattern,
                   SearchOptions options) -> std::expected<std::vector<SearchMatch>, SearchError> {
    if (pattern.empty()) {
        return std::unexpected(SearchError::EMPTY_PATTERN);
    }

    std::vector<SearchMatch> results;
    const uyawa::core::LineIndex total_lines = buffer.LineCount();

    if (options.m_mode == SearchMode::REGEX) {
        std::regex re;
        try {
            auto flags = std::regex_constants::ECMAScript;
            if (options.m_case == CaseSensitivity::INSENSITIVE) {
                flags |= std::regex_constants::icase;
            }
            re = std::regex(pattern.begin(), pattern.end(), flags);
        } catch (const std::regex_error &) {
            return std::unexpected(SearchError::INVALID_REGEX);
        }

        for (uyawa::core::LineIndex row = 0U; row < total_lines; ++row) {
            const auto line_range = buffer.LineByteRange(row);
            const auto line_text = buffer.LineText(row);
            if (!line_range || !line_text) {
                continue;
            }
            auto it = std::sregex_iterator(line_text->begin(), line_text->end(), re);
            auto end = std::sregex_iterator();
            for (; it != end; ++it) {
                const auto pos = static_cast<std::uint64_t>(it->position());
                const auto len = static_cast<std::uint64_t>(it->length());
                results.push_back(SearchMatch{
                    uyawa::core::ByteRange{line_range->m_start + pos,
                                           line_range->m_start + pos + len},
                    uyawa::core::Point{row, static_cast<uyawa::core::ColumnOffset>(pos)},
                    *line_text});
                if (results.size() >= options.m_max_matches) {
                    return results;
                }
            }
        }
        return results;
    }

    // Fast literal search line-by-line.
    const std::string needle = (options.m_case == CaseSensitivity::INSENSITIVE)
                                   ? to_lower_copy(pattern)
                                   : std::string(pattern);
    for (uyawa::core::LineIndex row = 0U; row < total_lines; ++row) {
        const auto line_range = buffer.LineByteRange(row);
        const auto line_text = buffer.LineText(row);
        if (!line_range || !line_text || line_text->size() < needle.size()) {
            continue;
        }
        const std::string haystack_lower = (options.m_case == CaseSensitivity::INSENSITIVE)
                                               ? to_lower_copy(*line_text)
                                               : std::string{};
        const std::string_view haystack = (options.m_case == CaseSensitivity::INSENSITIVE)
                                              ? std::string_view(haystack_lower)
                                              : std::string_view(*line_text);

        std::size_t pos = 0U;
        while ((pos = haystack.find(needle, pos)) != std::string_view::npos) {
            results.push_back(SearchMatch{
                uyawa::core::ByteRange{line_range->m_start + pos,
                                       line_range->m_start + pos + needle.size()},
                uyawa::core::Point{row, static_cast<uyawa::core::ColumnOffset>(pos)}, *line_text});
            if (results.size() >= options.m_max_matches) {
                return results;
            }
            pos += std::max<std::size_t>(1U, needle.size());
        }
    }
    return results;
}

auto search_workspace(const std::filesystem::path &root, std::span<const std::string> rel_paths,
                      std::string_view pattern, SearchOptions options, std::stop_token stop)
    -> std::expected<std::vector<WorkspaceFileMatches>, SearchError> {
    if (pattern.empty()) {
        return std::unexpected(SearchError::EMPTY_PATTERN);
    }

    // Validate regex upfront before scanning files.
    if (options.m_mode == SearchMode::REGEX) {
        try {
            auto flags = std::regex_constants::ECMAScript;
            if (options.m_case == CaseSensitivity::INSENSITIVE) {
                flags |= std::regex_constants::icase;
            }
            (void)std::regex(pattern.begin(), pattern.end(), flags);
        } catch (const std::regex_error &) {
            return std::unexpected(SearchError::INVALID_REGEX);
        }
    }

    std::vector<WorkspaceFileMatches> out;
    std::size_t total_hits = 0U;

    for (const auto &rel : rel_paths) {
        if (stop.stop_requested() || total_hits >= options.m_max_matches) {
            break;
        }
        auto loaded = uyawa::core::TextBuffer::FromFile(root / rel);
        if (!loaded) {
            continue;  // Skip binary or unreadable files cleanly.
        }
        SearchOptions per_file = options;
        per_file.m_max_matches = options.m_max_matches - total_hits;
        auto matches = search_buffer(*loaded, pattern, per_file);
        if (!matches) {
            return std::unexpected(matches.error());
        }
        if (!matches->empty()) {
            total_hits += matches->size();
            out.push_back(WorkspaceFileMatches{rel, std::move(*matches)});
        }
    }
    return out;
}

}  // namespace uyawa::services
