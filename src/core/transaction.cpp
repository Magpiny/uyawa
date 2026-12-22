// /////////////////////////////////////////////////////////////////////////////
// Name:        src/core/transaction.cpp
// Purpose:     O(1) Undo/Redo history stack implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/core/transaction.hpp"

#include <stdexcept>

namespace uyawa::core {

UndoHistory::UndoHistory(std::size_t max_entries) : m_max_entries(max_entries) {
    if (max_entries == 0U) {
        throw std::invalid_argument("UndoHistory: max_entries cannot be zero");
    }
}

void UndoHistory::Push(TransactionRecord record) {
    m_redo_stack.clear();
    if (m_undo_stack.size() >= m_max_entries) {
        m_undo_stack.erase(m_undo_stack.begin());
    }
    m_undo_stack.push_back(std::move(record));
}

std::optional<HistoryTransition> UndoHistory::Undo() {
    if (m_undo_stack.empty()) {
        return std::nullopt;
    }
    TransactionRecord rec = std::move(m_undo_stack.back());
    m_undo_stack.pop_back();

    HistoryTransition transition{rec.m_before_tree, rec.m_before_selections, rec.m_before_revision,
                                 rec.m_id};
    m_redo_stack.push_back(std::move(rec));
    return transition;
}

std::optional<HistoryTransition> UndoHistory::Redo() {
    if (m_redo_stack.empty()) {
        return std::nullopt;
    }
    TransactionRecord rec = std::move(m_redo_stack.back());
    m_redo_stack.pop_back();

    HistoryTransition transition{rec.m_after_tree, rec.m_after_selections, rec.m_after_revision,
                                 rec.m_id};
    m_undo_stack.push_back(std::move(rec));
    return transition;
}

}  // namespace uyawa::core
