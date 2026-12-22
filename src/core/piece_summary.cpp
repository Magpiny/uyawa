// /////////////////////////////////////////////////////////////////////////////
// Name:        src/core/piece_summary.cpp
// Purpose:     Associative TextSummary monoid, Piece splitting, and UTF-8/16 helpers
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/core/piece_summary.hpp"

#include <algorithm>
#include <stdexcept>

namespace uyawa::core {

namespace {

/// @brief Returns UTF-16 code units contributed by a single UTF-8 byte.
/// Leading 4-byte sequence (0xF0..0xF7) -> 2 (surrogate pair);
/// ASCII / 2-byte / 3-byte leading byte -> 1;
/// Continuation byte (0x80..0xBF) -> 0.
[[nodiscard]] constexpr std::uint32_t utf8_byte_to_utf16_units(unsigned char ch) noexcept {
    if (ch < 0x80U) {
        return 1U;
    }
    if ((ch & 0xC0U) == 0x80U) {
        return 0U;
    }
    if (ch >= 0xF0U) {
        return 2U;
    }
    return 1U;
}

}  // namespace

TextSummary compute_text_summary(std::string_view utf8) noexcept {
    TextSummary sum;
    if (utf8.empty()) {
        return sum;
    }

    sum.m_bytes = utf8.size();
    std::uint32_t cur_line_bytes = 0;
    std::uint32_t cur_line_utf16 = 0;

    for (const char raw_ch : utf8) {
        const auto ch = static_cast<unsigned char>(raw_ch);
        if (ch == '\n') {
            if (sum.m_lines == 0U) {
                sum.m_first_line_bytes = cur_line_bytes;
                sum.m_first_line_utf16 = cur_line_utf16;
            }
            sum.m_max_line_bytes = std::max(sum.m_max_line_bytes, cur_line_bytes);
            sum.m_lines += 1U;
            sum.m_utf16_units += 1U;
            cur_line_bytes = 0U;
            cur_line_utf16 = 0U;
        } else {
            const auto u16 = utf8_byte_to_utf16_units(ch);
            cur_line_bytes += 1U;
            cur_line_utf16 += u16;
            sum.m_utf16_units += u16;
        }
    }

    if (sum.m_lines == 0U) {
        sum.m_first_line_bytes = cur_line_bytes;
        sum.m_first_line_utf16 = cur_line_utf16;
    }
    sum.m_last_line_bytes = cur_line_bytes;
    sum.m_last_line_utf16 = cur_line_utf16;
    sum.m_max_line_bytes = std::max(sum.m_max_line_bytes, cur_line_bytes);
    return sum;
}

Piece make_piece(const SlabPool &pool, const SlabSlice &slice) {
    const auto view = pool.SliceView(slice);
    return Piece{slice, compute_text_summary(view)};
}

std::pair<Piece, Piece> split_piece(const SlabPool &pool, const Piece &piece,
                                    std::uint32_t local_byte_offset) {
    if (local_byte_offset > piece.m_slice.m_length) [[unlikely]] {
        throw std::out_of_range("split_piece — local_byte_offset exceeds piece length");
    }

    const SlabSlice left_slice{piece.m_slice.m_slab_id, piece.m_slice.m_offset, local_byte_offset};
    const SlabSlice right_slice{piece.m_slice.m_slab_id, piece.m_slice.m_offset + local_byte_offset,
                                piece.m_slice.m_length - local_byte_offset};
    return {make_piece(pool, left_slice), make_piece(pool, right_slice)};
}

Point local_byte_to_point(std::string_view utf8, std::size_t local_byte) noexcept {
    const std::size_t limit = std::min(local_byte, utf8.size());
    Point pt;
    for (std::size_t i = 0; i < limit; ++i) {
        if (utf8[i] == '\n') {
            pt.m_row += 1U;
            pt.m_column = 0U;
        } else {
            pt.m_column += 1U;
        }
    }
    return pt;
}

Utf16Point local_byte_to_utf16_point(std::string_view utf8, std::size_t local_byte) noexcept {
    const std::size_t limit = std::min(local_byte, utf8.size());
    Utf16Point pt;
    for (std::size_t i = 0; i < limit; ++i) {
        const auto ch = static_cast<unsigned char>(utf8[i]);
        if (ch == '\n') {
            pt.m_row += 1U;
            pt.m_column = 0U;
        } else {
            pt.m_column += utf8_byte_to_utf16_units(ch);
        }
    }
    return pt;
}

std::size_t local_point_to_byte(std::string_view utf8, Point target) noexcept {
    LineIndex row = 0;
    ColumnOffset col = 0;
    for (std::size_t i = 0; i < utf8.size(); ++i) {
        if (row == target.m_row && col >= target.m_column) {
            return i;
        }
        if (utf8[i] == '\n') {
            if (row == target.m_row) {
                return i;  // Clamp column to end of target line before '\n'
            }
            row += 1U;
            col = 0U;
        } else {
            col += 1U;
        }
    }
    return utf8.size();
}

std::size_t local_utf16_point_to_byte(std::string_view utf8, Utf16Point target) noexcept {
    LineIndex row = 0;
    ColumnOffset u16_col = 0;
    for (std::size_t i = 0; i < utf8.size(); ++i) {
        if (row == target.m_row && u16_col >= target.m_column) {
            // Advance past any trailing continuation bytes if we landed mid-codepoint.
            if ((static_cast<unsigned char>(utf8[i]) & 0xC0U) != 0x80U) {
                return i;
            }
        }
        const auto ch = static_cast<unsigned char>(utf8[i]);
        if (ch == '\n') {
            if (row == target.m_row) {
                return i;
            }
            row += 1U;
            u16_col = 0U;
        } else {
            u16_col += utf8_byte_to_utf16_units(ch);
        }
    }
    return utf8.size();
}

}  // namespace uyawa::core
