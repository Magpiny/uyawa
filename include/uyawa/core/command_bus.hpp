// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/core/command_bus.hpp
// Purpose:     Central Command & Transaction Bus for multi-cursor editing & undo/redo
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <expected>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "uyawa/core/edit_event.hpp"
#include "uyawa/core/selection.hpp"
#include "uyawa/core/text_buffer.hpp"
#include "uyawa/core/transaction.hpp"

namespace uyawa::core {

enum class CommandId : std::uint8_t {
    INSERT_TEXT,
    INSERT_AUTO_PAIR,
    ERASE_BACKWARD,
    ERASE_FORWARD,
    UNDO,
    REDO,
    SET_LINE_ENDING,
    SELECT_ALL,
    SELECT_NEXT_OCCURRENCE,
    MOVE_LEFT,
    MOVE_RIGHT,
    MOVE_UP,
    MOVE_DOWN,
    MOVE_LINE_START,
    MOVE_LINE_END,
    DUPLICATE_LINE
};

enum class SelectionMoveMode : std::uint8_t { MOVE, EXTEND };

struct CommandPayload {
    std::string m_text{};
    LineEnding m_line_ending{LineEnding::LF};
    SelectionMoveMode m_move_mode{SelectionMoveMode::MOVE};
};

struct CommandResult {
    TransactionId m_transaction_id{0};
    std::vector<EditEvent> m_edits;
    bool m_mutated{false};
};

using EditObserver = std::function<void(const CommandResult &)>;

/// @brief Central Command & Transaction Bus executing atomic multi-cursor buffer mutations.
///
/// Every user keystroke, refactor, or future AI patch flows through Dispatch(), guaranteeing
/// consistent EditEvent emission, cursor merging, and O(1) atomic undo/redo.
class CommandBus {
   public:
    explicit CommandBus(TextBuffer buffer);
    ~CommandBus() = default;

    CommandBus(const CommandBus &) = delete;
    CommandBus &operator=(const CommandBus &) = delete;
    CommandBus(CommandBus &&) noexcept = default;
    CommandBus &operator=(CommandBus &&) noexcept = default;

    [[nodiscard]] auto Dispatch(CommandId id, const CommandPayload &payload = {})
        -> std::expected<CommandResult, BufferError>;

    void Subscribe(EditObserver observer) { m_observers.push_back(std::move(observer)); }

    [[nodiscard]] TextBuffer &Buffer() noexcept { return m_buffer; }
    [[nodiscard]] const TextBuffer &Buffer() const noexcept { return m_buffer; }

    [[nodiscard]] SelectionSet &Selections() noexcept { return m_selections; }
    [[nodiscard]] const SelectionSet &Selections() const noexcept { return m_selections; }

    [[nodiscard]] const UndoHistory &History() const noexcept { return m_history; }

    [[nodiscard]] std::uint64_t LogicalRevision() const noexcept { return m_logical_revision; }
    [[nodiscard]] bool IsDirty() const noexcept { return m_history.IsDirty(m_logical_revision); }
    void MarkSaved() noexcept { m_history.MarkSaved(m_logical_revision); }

    /// @brief Returns concatenated selected text across all cursors (newline-joined).
    [[nodiscard]] std::string ExtractSelectedText() const;

    /// @brief Computes identifier/word ByteRange surrounding `offset` (for Ctrl+D & double-click).
    [[nodiscard]] ByteRange WordRangeAt(ByteOffset offset) const;

   private:
    [[nodiscard]] auto ApplyMultiCursorReplace(std::string_view label,
                                               const std::vector<ByteRange> &ranges,
                                               std::string_view replacement)
        -> std::expected<CommandResult, BufferError>;

    [[nodiscard]] ByteOffset StepPrevUtf8Char(ByteOffset offset) const noexcept;
    [[nodiscard]] ByteOffset StepNextUtf8Char(ByteOffset offset) const noexcept;
    void NotifyObservers(const CommandResult &result) const;

    TextBuffer m_buffer;
    SelectionSet m_selections;
    UndoHistory m_history;
    TransactionId m_next_tx_id{1};
    std::uint64_t m_logical_revision{0};
    std::vector<EditObserver> m_observers;
};

}  // namespace uyawa::core
