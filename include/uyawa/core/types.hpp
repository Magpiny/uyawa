// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/core/types.hpp
// Purpose:     Core coordinate, range, and typed error definitions for uyawa_core
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <compare>
#include <cstdint>
#include <string_view>

namespace uyawa::core {

using ByteOffset = std::uint64_t;
using LineIndex = std::uint32_t;
using ColumnOffset = std::uint32_t;
using SlabId = std::uint32_t;

/// @brief 0-based (row, UTF-8 byte column) coordinate matching Tree-sitter TSPoint.
struct Point {
    LineIndex m_row{0};
    ColumnOffset m_column{0};

    [[nodiscard]] constexpr auto operator<=>(const Point &) const noexcept = default;
};

/// @brief 0-based (row, UTF-16 code-unit column) coordinate matching LSP 3.17 Position.
struct Utf16Point {
    LineIndex m_row{0};
    ColumnOffset m_column{0};

    [[nodiscard]] constexpr auto operator<=>(const Utf16Point &) const noexcept = default;
};

/// @brief Half-open UTF-8 byte interval [m_start, m_end).
struct ByteRange {
    ByteOffset m_start{0};
    ByteOffset m_end{0};

    [[nodiscard]] constexpr ByteOffset Length() const noexcept {
        return m_end >= m_start ? (m_end - m_start) : 0U;
    }

    [[nodiscard]] constexpr bool IsEmpty() const noexcept { return m_start >= m_end; }

    [[nodiscard]] constexpr auto operator<=>(const ByteRange &) const noexcept = default;
};

enum class BufferError : std::uint8_t {
    OUT_OF_RANGE,
    INVALID_UTF8_BOUNDARY,
    EMPTY_BUFFER,
    READ_ONLY_LARGE_FILE
};

enum class IoError : std::uint8_t {
    FILE_NOT_FOUND,
    ACCESS_DENIED,
    READ_FAILED,
    WRITE_FAILED,
    SYNC_FAILED,
    RENAME_FAILED,
    BINARY_FILE_DETECTED
};

[[nodiscard]] constexpr std::string_view buffer_error_name(BufferError err) noexcept {
    switch (err) {
        case BufferError::OUT_OF_RANGE:
            return "OUT_OF_RANGE";
        case BufferError::INVALID_UTF8_BOUNDARY:
            return "INVALID_UTF8_BOUNDARY";
        case BufferError::EMPTY_BUFFER:
            return "EMPTY_BUFFER";
        case BufferError::READ_ONLY_LARGE_FILE:
            return "READ_ONLY_LARGE_FILE";
    }
    return "UNKNOWN_BUFFER_ERROR";
}

[[nodiscard]] constexpr std::string_view io_error_name(IoError err) noexcept {
    switch (err) {
        case IoError::FILE_NOT_FOUND:
            return "FILE_NOT_FOUND";
        case IoError::ACCESS_DENIED:
            return "ACCESS_DENIED";
        case IoError::READ_FAILED:
            return "READ_FAILED";
        case IoError::WRITE_FAILED:
            return "WRITE_FAILED";
        case IoError::SYNC_FAILED:
            return "SYNC_FAILED";
        case IoError::RENAME_FAILED:
            return "RENAME_FAILED";
        case IoError::BINARY_FILE_DETECTED:
            return "BINARY_FILE_DETECTED";
    }
    return "UNKNOWN_IO_ERROR";
}

}  // namespace uyawa::core
