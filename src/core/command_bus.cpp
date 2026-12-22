// /////////////////////////////////////////////////////////////////////////////
// Name:        src/core/command_bus.cpp
// Purpose:     Central Command & Transaction Bus implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/core/command_bus.hpp"

#include <algorithm>
#include <cctype>
#include <optional>

namespace uyawa::core {

namespace {

[[nodiscard]] bool is_word_char(char ch) noexcept {
    const auto u = static_cast<unsigned char>(ch);
    return std::isalnum(u) != 0 || ch == '_' || u >= 0x80U;
}

[[nodiscard]] std::optional<char> matching_closing_pair(char opener) noexcept {
    switch (opener) {
        case '(':
            return ')';
        case '[':
            return ']';
        case '{':
            return '}';
        case '"':
            return '"';
        case '\'':
            return '\'';
        default:
            return std::nullopt;
    }
}

}  // namespace

CommandBus::CommandBus(TextBuffer buffer) : m_buffer(std::move(buffer)) {}

std::string CommandBus::ExtractSelectedText() const {
    std::string out;
    const auto sels = m_selections.Selections();
    for (std::size_t i = 0U; i < sels.size(); ++i) {
        if (i > 0U) {
            out.push_back('\n');
        }
        if (!sels[i].IsCaret()) {
            if (const auto slice = m_buffer.SliceText(sels[i].Range()); slice) {
                out.append(*slice);
            }
        }
    }
    return out;
}

ByteRange CommandBus::WordRangeAt(ByteOffset offset) const {
    const auto pt = m_buffer.ByteToPoint(std::min(offset, m_buffer.ByteLength()));
    if (!pt) {
        return ByteRange{offset, offset};
    }
    const auto line_range = m_buffer.LineByteRange(pt->m_row);
    const auto line_text = m_buffer.LineText(pt->m_row);
    if (!line_range || !line_text || line_text->empty()) {
        return ByteRange{offset, offset};
    }

    std::size_t col = std::min<std::size_t>(pt->m_column, line_text->size());
    if (col == line_text->size() && col > 0U) {
        --col;
    }
    if (!is_word_char((*line_text)[col])) {
        if (col > 0U && is_word_char((*line_text)[col - 1U])) {
            --col;
        } else {
            return ByteRange{line_range->m_start + col, line_range->m_start + col};
        }
    }

    std::size_t start = col;
    while (start > 0U && is_word_char((*line_text)[start - 1U])) {
        --start;
    }
    std::size_t end = col + 1U;
    while (end < line_text->size() && is_word_char((*line_text)[end])) {
        ++end;
    }
    return ByteRange{line_range->m_start + start, line_range->m_start + end};
}

ByteOffset CommandBus::StepPrevUtf8Char(ByteOffset offset) const noexcept {
    if (offset == 0U) {
        return 0U;
    }
    const ByteOffset window_start = offset > 4U ? (offset - 4U) : 0U;
    const auto slice = m_buffer.SliceText(ByteRange{window_start, offset});
    if (!slice || slice->empty()) {
        return offset - 1U;
    }
    std::size_t idx = slice->size() - 1U;
    while (idx > 0U && (static_cast<unsigned char>((*slice)[idx]) & 0xC0U) == 0x80U) {
        --idx;
    }
    return window_start + idx;
}

ByteOffset CommandBus::StepNextUtf8Char(ByteOffset offset) const noexcept {
    const ByteOffset max_len = m_buffer.ByteLength();
    if (offset >= max_len) {
        return max_len;
    }
    const ByteOffset window_end = std::min<ByteOffset>(max_len, offset + 4U);
    const auto slice = m_buffer.SliceText(ByteRange{offset, window_end});
    if (!slice || slice->empty()) {
        return offset + 1U;
    }
    std::size_t idx = 1U;
    while (idx < slice->size() && (static_cast<unsigned char>((*slice)[idx]) & 0xC0U) == 0x80U) {
        ++idx;
    }
    return offset + idx;
}

void CommandBus::NotifyObservers(const CommandResult &result) const {
    for (const auto &observer : m_observers) {
        observer(result);
    }
}

auto CommandBus::ApplyMultiCursorReplace(std::string_view label,
                                         const std::vector<ByteRange> &ranges,
                                         std::string_view replacement)
    -> std::expected<CommandResult, BufferError> {
    if (m_buffer.Mode() == BufferMode::READ_ONLY_PAGED) {
        return std::unexpected(BufferError::READ_ONLY_LARGE_FILE);
    }

    const PieceTree before_tree = m_buffer.Tree();
    const SelectionSet before_sel = m_selections;
    const auto before_rev = m_logical_revision;

    std::vector<EditEvent> edits;
    edits.reserve(ranges.size());

    // Apply edits from highest offset to lowest so earlier byte offsets never shift.
    for (auto it = ranges.rbegin(); it != ranges.rend(); ++it) {
        const ByteRange range = *it;
        if (range.IsEmpty() && replacement.empty()) {
            continue;
        }

        const auto start_pt = m_buffer.ByteToPoint(range.m_start);
        const auto old_end_pt = m_buffer.ByteToPoint(range.m_end);
        const auto start_u16 = m_buffer.ByteToUtf16Point(range.m_start);
        const auto old_u16 = m_buffer.ByteToUtf16Point(range.m_end);
        if (!start_pt || !old_end_pt || !start_u16 || !old_u16) {
            (void)m_buffer.RestoreTree(before_tree);
            return std::unexpected(BufferError::OUT_OF_RANGE);
        }

        const auto prev_len = m_buffer.ByteLength();
        if (auto res = m_buffer.Replace(range, replacement); !res) {
            (void)m_buffer.RestoreTree(before_tree);
            return std::unexpected(res.error());
        }
        const auto inserted_bytes = (m_buffer.ByteLength() + range.Length()) - prev_len;
        const ByteOffset new_end_byte = range.m_start + inserted_bytes;
        const auto new_end_pt = m_buffer.ByteToPoint(new_end_byte);

        EditEvent ev;
        ev.m_start_byte = range.m_start;
        ev.m_old_end_byte = range.m_end;
        ev.m_new_end_byte = new_end_byte;
        ev.m_start_point = *start_pt;
        ev.m_old_end_point = *old_end_pt;
        ev.m_new_end_point = new_end_pt.value_or(*start_pt);
        ev.m_start_utf16 = *start_u16;
        ev.m_old_end_utf16 = *old_u16;
        ev.m_inserted_text = std::string(replacement);
        edits.push_back(std::move(ev));
    }

    if (edits.empty()) {
        return CommandResult{0U, {}, false};
    }

    // Recompute post-edit caret positions in ascending order accounting for cumulative delta.
    std::vector<Selection> after_carets;
    after_carets.reserve(ranges.size());
    std::int64_t cumulative_delta = 0;
    // `edits` is reverse-ordered; map each original range's actual inserted length.
    for (std::size_t i = 0; i < ranges.size(); ++i) {
        const auto &r = ranges[i];
        std::size_t inserted_len = 0U;
        for (const auto &ev : edits) {
            if (ev.m_start_byte == r.m_start && ev.m_old_end_byte == r.m_end) {
                inserted_len = static_cast<std::size_t>(ev.m_new_end_byte - ev.m_start_byte);
                break;
            }
        }
        const auto new_pos =
            static_cast<ByteOffset>(static_cast<std::int64_t>(r.m_start) + cumulative_delta +
                                    static_cast<std::int64_t>(inserted_len));
        after_carets.push_back(Selection::Caret(new_pos));
        cumulative_delta +=
            static_cast<std::int64_t>(inserted_len) - static_cast<std::int64_t>(r.Length());
    }

    m_selections = SelectionSet(std::move(after_carets));
    m_selections.ClampTo(m_buffer.ByteLength());

    const TransactionId tx_id = m_next_tx_id++;
    ++m_logical_revision;

    TransactionRecord rec;
    rec.m_id = tx_id;
    rec.m_label = std::string(label);
    rec.m_before_tree = before_tree;
    rec.m_before_selections = before_sel;
    rec.m_before_revision = before_rev;
    rec.m_after_tree = m_buffer.Tree();
    rec.m_after_selections = m_selections;
    rec.m_after_revision = m_logical_revision;
    rec.m_edits = edits;
    m_history.Push(std::move(rec));

    CommandResult result{tx_id, std::move(edits), true};
    NotifyObservers(result);
    return result;
}

auto CommandBus::Dispatch(CommandId id, const CommandPayload &payload)
    -> std::expected<CommandResult, BufferError> {
    switch (id) {
        case CommandId::INSERT_TEXT: {
            std::vector<ByteRange> ranges;
            ranges.reserve(m_selections.Count());
            for (const auto &sel : m_selections.Selections()) {
                ranges.push_back(sel.Range());
            }
            return ApplyMultiCursorReplace("Insert text", ranges, payload.m_text);
        }
        case CommandId::INSERT_AUTO_PAIR: {
            if (payload.m_text.size() == 1U) {
                if (const auto closer = matching_closing_pair(payload.m_text[0]); closer) {
                    const std::string pair_str{payload.m_text[0], *closer};
                    std::vector<ByteRange> ranges;
                    ranges.reserve(m_selections.Count());
                    bool all_carets = true;
                    for (const auto &sel : m_selections.Selections()) {
                        ranges.push_back(sel.Range());
                        if (!sel.IsCaret()) {
                            all_carets = false;
                        }
                    }
                    if (all_carets) {
                        auto res = ApplyMultiCursorReplace("Insert auto-pair", ranges, pair_str);
                        if (res && res->m_mutated) {
                            // Place each caret cleanly between the opener and closer.
                            std::vector<Selection> centered;
                            centered.reserve(m_selections.Count());
                            for (const auto &sel : m_selections.Selections()) {
                                const ByteOffset inside = sel.m_head > 0U ? (sel.m_head - 1U) : 0U;
                                centered.push_back(Selection::Caret(inside));
                            }
                            m_selections = SelectionSet(std::move(centered));
                        }
                        return res;
                    }
                }
            }
            return Dispatch(CommandId::INSERT_TEXT, payload);
        }
        case CommandId::ERASE_BACKWARD: {
            std::vector<ByteRange> ranges;
            ranges.reserve(m_selections.Count());
            for (const auto &sel : m_selections.Selections()) {
                if (!sel.IsCaret()) {
                    ranges.push_back(sel.Range());
                } else if (sel.m_head > 0U) {
                    ranges.push_back(ByteRange{StepPrevUtf8Char(sel.m_head), sel.m_head});
                }
            }
            return ApplyMultiCursorReplace("Erase backward", ranges, {});
        }
        case CommandId::ERASE_FORWARD: {
            std::vector<ByteRange> ranges;
            ranges.reserve(m_selections.Count());
            for (const auto &sel : m_selections.Selections()) {
                if (!sel.IsCaret()) {
                    ranges.push_back(sel.Range());
                } else if (sel.m_head < m_buffer.ByteLength()) {
                    ranges.push_back(ByteRange{sel.m_head, StepNextUtf8Char(sel.m_head)});
                }
            }
            return ApplyMultiCursorReplace("Erase forward", ranges, {});
        }
        case CommandId::UNDO: {
            auto transition = m_history.Undo();
            if (!transition) {
                return CommandResult{0U, {}, false};
            }
            if (auto res = m_buffer.RestoreTree(std::move(transition->m_target_tree)); !res) {
                return std::unexpected(res.error());
            }
            m_selections = std::move(transition->m_target_selections);
            m_logical_revision = transition->m_target_revision;
            CommandResult result{transition->m_transaction_id, {}, true};
            NotifyObservers(result);
            return result;
        }
        case CommandId::REDO: {
            auto transition = m_history.Redo();
            if (!transition) {
                return CommandResult{0U, {}, false};
            }
            if (auto res = m_buffer.RestoreTree(std::move(transition->m_target_tree)); !res) {
                return std::unexpected(res.error());
            }
            m_selections = std::move(transition->m_target_selections);
            m_logical_revision = transition->m_target_revision;
            CommandResult result{transition->m_transaction_id, {}, true};
            NotifyObservers(result);
            return result;
        }
        case CommandId::SET_LINE_ENDING: {
            if (m_buffer.LineEndingStyle() == payload.m_line_ending) {
                return CommandResult{0U, {}, false};
            }
            m_buffer.SetLineEnding(payload.m_line_ending);
            ++m_logical_revision;
            CommandResult result{m_next_tx_id++, {}, true};
            NotifyObservers(result);
            return result;
        }
        case CommandId::SELECT_ALL: {
            m_selections.SetSingle(Selection::Span(0U, m_buffer.ByteLength()));
            return CommandResult{0U, {}, false};
        }
        case CommandId::SELECT_NEXT_OCCURRENCE: {
            const auto &primary = m_selections.Primary();
            if (primary.IsCaret()) {
                const auto word = WordRangeAt(primary.m_head);
                if (!word.IsEmpty()) {
                    m_selections.SetSingle(Selection::Span(word.m_start, word.m_end));
                }
                return CommandResult{0U, {}, false};
            }
            const auto needle = m_buffer.SliceText(primary.Range());
            if (!needle || needle->empty()) {
                return CommandResult{0U, {}, false};
            }
            const std::string full = m_buffer.FullText();
            const ByteOffset search_from = m_selections.Selections().back().End();
            std::size_t found = full.find(*needle, static_cast<std::size_t>(search_from));
            if (found == std::string::npos) {
                found = full.find(*needle, 0U);
            }
            if (found != std::string::npos) {
                m_selections.Add(Selection::Span(found, found + needle->size()));
            }
            return CommandResult{0U, {}, false};
        }
        case CommandId::MOVE_LEFT:
        case CommandId::MOVE_RIGHT:
        case CommandId::MOVE_UP:
        case CommandId::MOVE_DOWN:
        case CommandId::MOVE_LINE_START:
        case CommandId::MOVE_LINE_END: {
            const bool extend = (payload.m_move_mode == SelectionMoveMode::EXTEND);
            std::vector<Selection> moved;
            moved.reserve(m_selections.Count());
            for (const auto &sel : m_selections.Selections()) {
                ByteOffset new_head = sel.m_head;
                std::optional<ColumnOffset> new_col = std::nullopt;

                if (id == CommandId::MOVE_LEFT) {
                    new_head =
                        (!extend && !sel.IsCaret()) ? sel.Start() : StepPrevUtf8Char(sel.m_head);
                } else if (id == CommandId::MOVE_RIGHT) {
                    new_head =
                        (!extend && !sel.IsCaret()) ? sel.End() : StepNextUtf8Char(sel.m_head);
                } else if (id == CommandId::MOVE_LINE_START) {
                    if (const auto pt = m_buffer.ByteToPoint(sel.m_head); pt) {
                        if (const auto r = m_buffer.LineByteRange(pt->m_row); r) {
                            new_head = r->m_start;
                        }
                    }
                } else if (id == CommandId::MOVE_LINE_END) {
                    if (const auto pt = m_buffer.ByteToPoint(sel.m_head); pt) {
                        if (const auto r = m_buffer.LineByteRange(pt->m_row); r) {
                            new_head = r->m_end;
                        }
                    }
                } else if (id == CommandId::MOVE_UP || id == CommandId::MOVE_DOWN) {
                    if (const auto pt = m_buffer.ByteToPoint(sel.m_head); pt) {
                        const ColumnOffset goal = sel.m_goal_column.value_or(pt->m_column);
                        new_col = goal;
                        LineIndex target_row = pt->m_row;
                        if (id == CommandId::MOVE_UP && target_row > 0U) {
                            --target_row;
                        } else if (id == CommandId::MOVE_DOWN &&
                                   target_row + 1U < m_buffer.LineCount()) {
                            ++target_row;
                        }
                        if (const auto target_byte = m_buffer.PointToByte(Point{target_row, goal});
                            target_byte) {
                            new_head = *target_byte;
                        }
                    }
                }

                if (extend) {
                    moved.push_back(Selection{sel.m_anchor, new_head, new_col});
                } else {
                    moved.push_back(Selection{new_head, new_head, new_col});
                }
            }
            m_selections = SelectionSet(std::move(moved));
            return CommandResult{0U, {}, false};
        }
        case CommandId::DUPLICATE_LINE: {
            const auto pt = m_buffer.ByteToPoint(m_selections.Primary().m_head);
            if (!pt) {
                return CommandResult{0U, {}, false};
            }
            const auto line_range = m_buffer.LineByteRange(pt->m_row);
            const auto line_text = m_buffer.LineText(pt->m_row);
            if (!line_range || !line_text) {
                return CommandResult{0U, {}, false};
            }
            const std::vector<ByteRange> insert_at{ByteRange{line_range->m_end, line_range->m_end}};
            return ApplyMultiCursorReplace("Duplicate line", insert_at, "\n" + *line_text);
        }
    }
    return CommandResult{0U, {}, false};
}

}  // namespace uyawa::core
