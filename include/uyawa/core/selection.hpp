// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/core/selection.hpp
// Purpose:     Multi-cursor Selection and auto-merging SelectionSet
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include "uyawa/core/types.hpp"

namespace uyawa::core {

/// @brief Directed cursor or text range from m_anchor to m_head (active caret end).
struct Selection {
    ByteOffset m_anchor{0};
    ByteOffset m_head{0};
    std::optional<ColumnOffset> m_goal_column;

    [[nodiscard]] constexpr ByteOffset Start() const noexcept { return std::min(m_anchor, m_head); }
    [[nodiscard]] constexpr ByteOffset End() const noexcept { return std::max(m_anchor, m_head); }
    [[nodiscard]] constexpr ByteRange Range() const noexcept { return ByteRange{Start(), End()}; }
    [[nodiscard]] constexpr bool IsCaret() const noexcept { return m_anchor == m_head; }
    [[nodiscard]] constexpr bool IsReversed() const noexcept { return m_head < m_anchor; }

    [[nodiscard]] static constexpr Selection Caret(ByteOffset offset) noexcept {
        return Selection{offset, offset, std::nullopt};
    }
    [[nodiscard]] static constexpr Selection Span(ByteOffset anchor, ByteOffset head) noexcept {
        return Selection{anchor, head, std::nullopt};
    }

    [[nodiscard]] constexpr bool operator==(const Selection &) const noexcept = default;
};

/// @brief Sorted, non-overlapping collection of one or more selections/cursors.
///
/// Invariant: m_selections is never empty, sorted ascending by Start(), and contains no
///            overlapping selections or duplicate carets.
class SelectionSet {
   public:
    SelectionSet();
    explicit SelectionSet(Selection primary);
    explicit SelectionSet(std::vector<Selection> selections);
    ~SelectionSet() = default;

    SelectionSet(const SelectionSet &) = default;
    SelectionSet &operator=(const SelectionSet &) = default;
    SelectionSet(SelectionSet &&) noexcept = default;
    SelectionSet &operator=(SelectionSet &&) noexcept = default;

    void SetSingle(Selection selection);
    void Add(Selection selection);
    void ClampTo(ByteOffset max_byte) noexcept;
    void NormalizeAndMerge();

    [[nodiscard]] std::span<const Selection> Selections() const noexcept { return m_selections; }
    [[nodiscard]] const Selection &Primary() const noexcept { return m_selections.front(); }
    [[nodiscard]] std::size_t Count() const noexcept { return m_selections.size(); }

    [[nodiscard]] bool operator==(const SelectionSet &) const noexcept = default;

   private:
    std::vector<Selection> m_selections;
};

}  // namespace uyawa::core
