// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/core/transaction.hpp
// Purpose:     O(1) copy-on-write Transaction records and Undo/Redo history stack
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "uyawa/core/edit_event.hpp"
#include "uyawa/core/selection.hpp"
#include "uyawa/core/text_buffer.hpp"

namespace uyawa::core {

using TransactionId = std::uint64_t;

inline constexpr std::size_t DEFAULT_MAX_UNDO_HISTORY = 1000U;

struct TransactionRecord {
    TransactionId m_id{0};
    std::string m_label;
    PieceTree m_before_tree;
    SelectionSet m_before_selections;
    std::uint64_t m_before_revision{0};
    PieceTree m_after_tree;
    SelectionSet m_after_selections;
    std::uint64_t m_after_revision{0};
    std::vector<EditEvent> m_edits;
};

struct HistoryTransition {
    PieceTree m_target_tree;
    SelectionSet m_target_selections;
    std::uint64_t m_target_revision{0};
    TransactionId m_transaction_id{0};
};

/// @brief Bounded O(1) Undo/Redo history leveraging SumTree structural sharing.
///
/// Invariant: Clean/dirty state automatically resets to clean if the user undoes
///            all the way back to the revision last persisted to disk.
class UndoHistory {
   public:
    explicit UndoHistory(std::size_t max_entries = DEFAULT_MAX_UNDO_HISTORY);
    ~UndoHistory() = default;

    UndoHistory(const UndoHistory &) = delete;
    UndoHistory &operator=(const UndoHistory &) = delete;
    UndoHistory(UndoHistory &&) noexcept = default;
    UndoHistory &operator=(UndoHistory &&) noexcept = default;

    void Push(TransactionRecord record);

    [[nodiscard]] std::optional<HistoryTransition> Undo();
    [[nodiscard]] std::optional<HistoryTransition> Redo();

    void MarkSaved(std::uint64_t revision) noexcept { m_saved_revision = revision; }

    [[nodiscard]] bool CanUndo() const noexcept { return !m_undo_stack.empty(); }
    [[nodiscard]] bool CanRedo() const noexcept { return !m_redo_stack.empty(); }
    [[nodiscard]] bool IsDirty(std::uint64_t current_revision) const noexcept {
        return current_revision != m_saved_revision;
    }
    [[nodiscard]] std::size_t UndoDepth() const noexcept { return m_undo_stack.size(); }
    [[nodiscard]] std::size_t RedoDepth() const noexcept { return m_redo_stack.size(); }

   private:
    std::size_t m_max_entries{DEFAULT_MAX_UNDO_HISTORY};
    std::uint64_t m_saved_revision{0};
    std::vector<TransactionRecord> m_undo_stack;
    std::vector<TransactionRecord> m_redo_stack;
};

}  // namespace uyawa::core
