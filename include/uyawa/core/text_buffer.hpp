// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/core/text_buffer.hpp
// Purpose:     TextBuffer public API, tiered slab loader, EOL/encoding & large-file pager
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
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "uyawa/core/piece_summary.hpp"
#include "uyawa/core/slab_allocator.hpp"
#include "uyawa/core/sum_tree.hpp"
#include "uyawa/core/types.hpp"

namespace uyawa::core {

using PieceTree = SumTree<Piece, TextSummary, 16>;

inline constexpr std::uint64_t DEFAULT_LARGE_FILE_THRESHOLD = 64ULL * 1024ULL * 1024ULL;  // 64 MB

enum class LineEnding : std::uint8_t { LF, CRLF };

enum class TextEncoding : std::uint8_t { UTF8, UTF8_BOM, UTF16_LE, UTF16_BE, LATIN1 };

enum class BufferMode : std::uint8_t { EDITABLE_SLABS, READ_ONLY_PAGED };

enum class BinaryPolicy : std::uint8_t { REJECT_BINARY, ALLOW_BINARY };

struct LoadOptions {
    std::uint64_t m_large_file_threshold{DEFAULT_LARGE_FILE_THRESHOLD};
    BinaryPolicy m_binary_policy{BinaryPolicy::REJECT_BINARY};
};

/// @brief Immutable O(1) snapshot of a TextBuffer's piece tree for undo or background workers.
struct TextSnapshot {
    std::shared_ptr<const SlabPool> m_pool;
    PieceTree m_tree;
    std::uint64_t m_version{0};
};

/// @brief Core UTF-8 text buffer backed by a persistent B-Tree SumTree and immutable 64 KB slabs.
///
/// Files <= threshold load into immutable slabs and immediately close their OS file handle
/// (zero Windows file-locking errors, zero Linux SIGBUS hazards). Files > threshold open in
/// READ_ONLY_PAGED mode using a sparse line-offset index for instant low-memory viewing.
///
/// Thread-safety: Single-writer on owning thread; O(1) Snapshot() clones for read-only workers.
/// Invariant:     Internal editable buffer always stores normalized '\n' line endings;
///                m_line_ending records original LF vs CRLF for lossless disk serialization.
class TextBuffer {
   public:
    TextBuffer();
    ~TextBuffer() = default;

    TextBuffer(const TextBuffer &) = delete;
    TextBuffer &operator=(const TextBuffer &) = delete;
    TextBuffer(TextBuffer &&) noexcept = default;
    TextBuffer &operator=(TextBuffer &&) noexcept = default;

    /// @brief Creates an editable TextBuffer from an in-memory UTF-8 string (normalizing CRLF).
    [[nodiscard]] static TextBuffer FromUtf8(std::string_view text);

    /// @brief Loads a file from disk with BOM/encoding/EOL/binary detection and immediate FD close.
    [[nodiscard]] static auto FromFile(const std::filesystem::path &path, LoadOptions options = {})
        -> std::expected<TextBuffer, IoError>;

    // --- Metadata & State ---
    [[nodiscard]] BufferMode Mode() const noexcept { return m_mode; }
    [[nodiscard]] TextEncoding Encoding() const noexcept { return m_encoding; }
    [[nodiscard]] LineEnding LineEndingStyle() const noexcept { return m_line_ending; }
    [[nodiscard]] std::uint64_t Version() const noexcept { return m_version; }
    [[nodiscard]] bool IsEmpty() const noexcept { return ByteLength() == 0U; }

    [[nodiscard]] ByteOffset ByteLength() const noexcept;
    [[nodiscard]] LineIndex LineCount() const noexcept;
    [[nodiscard]] std::uint32_t MaxLineBytes() const noexcept;
    [[nodiscard]] std::uint64_t Utf16Length() const noexcept;

    [[nodiscard]] const PieceTree &Tree() const noexcept { return m_tree; }
    [[nodiscard]] TextSnapshot Snapshot() const noexcept;

    // --- O(log_16 N) Coordinate Conversions ---
    [[nodiscard]] auto ByteToPoint(ByteOffset offset) const -> std::expected<Point, BufferError>;
    [[nodiscard]] auto PointToByte(Point point) const -> std::expected<ByteOffset, BufferError>;
    [[nodiscard]] auto ByteToUtf16Point(ByteOffset offset) const
        -> std::expected<Utf16Point, BufferError>;
    [[nodiscard]] auto Utf16PointToByte(Utf16Point point) const
        -> std::expected<ByteOffset, BufferError>;

    // --- Content Access ---
    [[nodiscard]] auto LineByteRange(LineIndex line) const -> std::expected<ByteRange, BufferError>;
    [[nodiscard]] auto LineText(LineIndex line) const -> std::expected<std::string, BufferError>;
    [[nodiscard]] auto SliceText(ByteRange range) const -> std::expected<std::string, BufferError>;
    [[nodiscard]] std::string FullText() const;

    /// @brief Serializes buffer contents using m_line_ending (LF or CRLF) for atomic disk saves.
    [[nodiscard]] std::string SerializeForDisk() const;

    // --- Mutations ---
    [[nodiscard]] auto Insert(ByteOffset offset, std::string_view utf8_text)
        -> std::expected<void, BufferError>;
    [[nodiscard]] auto Erase(ByteRange range) -> std::expected<void, BufferError>;
    [[nodiscard]] auto Replace(ByteRange range, std::string_view utf8_text)
        -> std::expected<void, BufferError>;

    void SetLineEnding(LineEnding eol) noexcept { m_line_ending = eol; }

    /// @brief Restores a previously captured PieceTree root (O(1) undo/redo hook for Stage 0.1.4).
    [[nodiscard]] auto RestoreTree(PieceTree tree) -> std::expected<void, BufferError>;

   private:
    struct PagedFileIndex {
        std::filesystem::path m_path;
        std::uint64_t m_file_bytes{0};
        std::uint32_t m_max_line_bytes{0};
        std::vector<std::uint64_t> m_line_starts;  // Byte offset of every line start (0-indexed)
    };

    [[nodiscard]] std::pair<PieceTree, PieceTree> SplitTreeAtByte(ByteOffset offset) const;
    [[nodiscard]] bool IsValidUtf8Boundary(ByteOffset offset) const noexcept;
    [[nodiscard]] auto ReadPagedRange(ByteRange range) const
        -> std::expected<std::string, BufferError>;

    std::shared_ptr<SlabPool> m_pool;
    PieceTree m_tree;
    BufferMode m_mode{BufferMode::EDITABLE_SLABS};
    TextEncoding m_encoding{TextEncoding::UTF8};
    LineEnding m_line_ending{LineEnding::LF};
    std::uint64_t m_version{0};
    PagedFileIndex m_paged;
};

}  // namespace uyawa::core
