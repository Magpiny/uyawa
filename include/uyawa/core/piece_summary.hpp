// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/core/piece_summary.hpp
// Purpose:     Associative TextSummary monoid, Piece descriptor, and UTF-8/16 helpers
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <cstdint>
#include <string_view>
#include <utility>

#include "uyawa/core/slab_allocator.hpp"
#include "uyawa/core/types.hpp"

namespace uyawa::core {

/// @brief Associative monoid cached on every SumTree internal node and leaf Piece.
///
/// Enables O(log_16 N) byte <-> (line, col) and UTF-8 <-> UTF-16 LSP coordinate conversion
/// as well as instant O(1) longest-line detection for ultra-long minified line protection.
struct TextSummary {
    std::uint64_t m_bytes{0};
    std::uint64_t m_utf16_units{0};
    std::uint32_t m_lines{0};
    std::uint32_t m_first_line_bytes{0};
    std::uint32_t m_last_line_bytes{0};
    std::uint32_t m_max_line_bytes{0};
    std::uint32_t m_first_line_utf16{0};
    std::uint32_t m_last_line_utf16{0};

    [[nodiscard]] constexpr bool operator==(const TextSummary &) const noexcept = default;

    /// @brief Associative monoid combination: Combine(a, Combine(b, c)) == Combine(Combine(a, b),
    /// c).
    [[nodiscard]] static constexpr TextSummary Combine(const TextSummary &a,
                                                       const TextSummary &b) noexcept {
        if (a.m_bytes == 0U) {
            return b;
        }
        if (b.m_bytes == 0U) {
            return a;
        }

        TextSummary out;
        out.m_bytes = a.m_bytes + b.m_bytes;
        out.m_utf16_units = a.m_utf16_units + b.m_utf16_units;
        out.m_lines = a.m_lines + b.m_lines;

        if (a.m_lines == 0U && b.m_lines == 0U) {
            out.m_first_line_bytes = a.m_first_line_bytes + b.m_first_line_bytes;
            out.m_last_line_bytes = out.m_first_line_bytes;
            out.m_max_line_bytes = out.m_first_line_bytes;
            out.m_first_line_utf16 = a.m_first_line_utf16 + b.m_first_line_utf16;
            out.m_last_line_utf16 = out.m_first_line_utf16;
        } else if (a.m_lines == 0U) {
            out.m_first_line_bytes = a.m_first_line_bytes + b.m_first_line_bytes;
            out.m_first_line_utf16 = a.m_first_line_utf16 + b.m_first_line_utf16;
            out.m_last_line_bytes = b.m_last_line_bytes;
            out.m_last_line_utf16 = b.m_last_line_utf16;
            out.m_max_line_bytes = std::max(out.m_first_line_bytes, b.m_max_line_bytes);
        } else if (b.m_lines == 0U) {
            out.m_first_line_bytes = a.m_first_line_bytes;
            out.m_first_line_utf16 = a.m_first_line_utf16;
            out.m_last_line_bytes = a.m_last_line_bytes + b.m_first_line_bytes;
            out.m_last_line_utf16 = a.m_last_line_utf16 + b.m_first_line_utf16;
            out.m_max_line_bytes = std::max(a.m_max_line_bytes, out.m_last_line_bytes);
        } else {
            out.m_first_line_bytes = a.m_first_line_bytes;
            out.m_first_line_utf16 = a.m_first_line_utf16;
            out.m_last_line_bytes = b.m_last_line_bytes;
            out.m_last_line_utf16 = b.m_last_line_utf16;
            const auto joined_middle = a.m_last_line_bytes + b.m_first_line_bytes;
            out.m_max_line_bytes =
                std::max({a.m_max_line_bytes, b.m_max_line_bytes, joined_middle});
        }
        return out;
    }

    /// @brief Returns the ending (row, UTF-8 byte column) reached after traversing this summary.
    [[nodiscard]] constexpr Point EndPoint() const noexcept {
        return Point{m_lines, m_last_line_bytes};
    }

    /// @brief Returns the ending (row, UTF-16 column) reached after traversing this summary.
    [[nodiscard]] constexpr Utf16Point EndUtf16Point() const noexcept {
        return Utf16Point{m_lines, m_last_line_utf16};
    }
};

/// @brief Leaf item stored inside Uyawa's B-Tree SumTree.
struct Piece {
    SlabSlice m_slice;
    TextSummary m_summary;

    [[nodiscard]] constexpr const TextSummary &Summary() const noexcept { return m_summary; }
};

/// @brief Computes exact TextSummary (bytes, lines, max line, UTF-16 units) in one pass.
[[nodiscard]] TextSummary compute_text_summary(std::string_view utf8) noexcept;

/// @brief Constructs a Piece from a SlabSlice and its backing SlabPool.
[[nodiscard]] Piece make_piece(const SlabPool &pool, const SlabSlice &slice);

/// @brief Splits a Piece at `local_byte_offset` into (left, right) with recomputed summaries.
[[nodiscard]] std::pair<Piece, Piece> split_piece(const SlabPool &pool, const Piece &piece,
                                                  std::uint32_t local_byte_offset);

/// @brief Converts a local UTF-8 byte offset within a UTF-8 slice into a relative Point.
[[nodiscard]] Point local_byte_to_point(std::string_view utf8, std::size_t local_byte) noexcept;

/// @brief Converts a local UTF-8 byte offset within a UTF-8 slice into a relative Utf16Point.
[[nodiscard]] Utf16Point local_byte_to_utf16_point(std::string_view utf8,
                                                   std::size_t local_byte) noexcept;

/// @brief Finds the local byte offset matching a (row, byte_col) relative to the start of `utf8`.
[[nodiscard]] std::size_t local_point_to_byte(std::string_view utf8, Point target) noexcept;

/// @brief Finds the local byte offset matching a (row, utf16_col) relative to the start of `utf8`.
[[nodiscard]] std::size_t local_utf16_point_to_byte(std::string_view utf8,
                                                    Utf16Point target) noexcept;

}  // namespace uyawa::core
