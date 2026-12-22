// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/core/display_map.hpp
// Purpose:     Code folding DisplayMap translating buffer lines <-> visual rows
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <vector>

#include "uyawa/core/text_buffer.hpp"
#include "uyawa/core/types.hpp"

namespace uyawa::core {

/// @brief Foldable range [m_start_line, m_end_line] where lines (start+1..end) hide when collapsed.
struct FoldRegion {
    LineIndex m_start_line{0};
    LineIndex m_end_line{0};
    bool m_collapsed{false};
};

/// @brief Maps logical TextBuffer lines to folded visual display rows in O(log F).
class DisplayMap {
   public:
    DisplayMap() = default;
    ~DisplayMap() = default;

    DisplayMap(const DisplayMap &) = default;
    DisplayMap &operator=(const DisplayMap &) = default;
    DisplayMap(DisplayMap &&) noexcept = default;
    DisplayMap &operator=(DisplayMap &&) noexcept = default;

    /// @brief Replaces available fold regions while preserving collapsed state on matching lines.
    void SetFoldRegions(std::vector<FoldRegion> regions);

    /// @brief Toggles collapsed state for a fold starting at `start_line`.
    bool ToggleFoldAt(LineIndex start_line) noexcept;
    void FoldAll() noexcept;
    void UnfoldAll() noexcept;

    [[nodiscard]] bool IsFoldHeader(LineIndex buffer_line) const noexcept;
    [[nodiscard]] bool IsFoldCollapsed(LineIndex buffer_line) const noexcept;

    [[nodiscard]] LineIndex VisualRowCount(LineIndex total_buffer_lines) const noexcept;
    [[nodiscard]] LineIndex VisualRowToBufferLine(LineIndex visual_row,
                                                  LineIndex total_buffer_lines) const noexcept;
    [[nodiscard]] LineIndex BufferLineToVisualRow(LineIndex buffer_line) const noexcept;

    /// @brief Computes brace/indentation-based fold regions from `buffer` (fallback/fast pass).
    [[nodiscard]] static std::vector<FoldRegion> ComputeBraceFoldRegions(const TextBuffer &buffer);

   private:
    struct HiddenSpan {
        LineIndex m_first_hidden{0};  // inclusive
        LineIndex m_last_hidden{0};   // inclusive
        LineIndex m_cumulative_hidden{0};
    };

    void RebuildHiddenSpans();

    std::vector<FoldRegion> m_regions;
    std::vector<HiddenSpan> m_hidden_spans;
};

}  // namespace uyawa::core
