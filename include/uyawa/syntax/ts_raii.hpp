// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/syntax/ts_raii.hpp
// Purpose:     Zero-leak C++23 RAII wrappers for Tree-sitter C API handles
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <tree_sitter/api.h>

#include <cstdint>
#include <memory>

#include "uyawa/core/edit_event.hpp"

namespace uyawa::syntax {

struct TsParserDeleter {
    void operator()(TSParser *p) const noexcept {
        if (p != nullptr) {
            ts_parser_delete(p);
        }
    }
};

struct TsTreeDeleter {
    void operator()(TSTree *t) const noexcept {
        if (t != nullptr) {
            ts_tree_delete(t);
        }
    }
};

struct TsQueryDeleter {
    void operator()(TSQuery *q) const noexcept {
        if (q != nullptr) {
            ts_query_delete(q);
        }
    }
};

struct TsQueryCursorDeleter {
    void operator()(TSQueryCursor *c) const noexcept {
        if (c != nullptr) {
            ts_query_cursor_delete(c);
        }
    }
};

using TsParserPtr = std::unique_ptr<TSParser, TsParserDeleter>;
using TsTreePtr = std::unique_ptr<TSTree, TsTreeDeleter>;
using TsQueryPtr = std::unique_ptr<TSQuery, TsQueryDeleter>;
using TsQueryCursorPtr = std::unique_ptr<TSQueryCursor, TsQueryCursorDeleter>;

/// @brief Maps Uyawa's core EditEvent 1:1 into Tree-sitter's incremental TSInputEdit.
[[nodiscard]] inline TSInputEdit to_ts_input_edit(const uyawa::core::EditEvent &ev) noexcept {
    TSInputEdit edit{};
    edit.start_byte = static_cast<uint32_t>(ev.m_start_byte);
    edit.old_end_byte = static_cast<uint32_t>(ev.m_old_end_byte);
    edit.new_end_byte = static_cast<uint32_t>(ev.m_new_end_byte);
    edit.start_point = TSPoint{ev.m_start_point.m_row, ev.m_start_point.m_column};
    edit.old_end_point = TSPoint{ev.m_old_end_point.m_row, ev.m_old_end_point.m_column};
    edit.new_end_point = TSPoint{ev.m_new_end_point.m_row, ev.m_new_end_point.m_column};
    return edit;
}

}  // namespace uyawa::syntax
