// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/core/edit_event.hpp
// Purpose:     Incremental edit delta mapping 1:1 to Tree-sitter TSInputEdit & LSP
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <string>

#include "uyawa/core/types.hpp"

namespace uyawa::core {

/// @brief Atomic text mutation delta emitted by CommandBus for Tree-sitter and LSP sync.
struct EditEvent {
    ByteOffset m_start_byte{0};
    ByteOffset m_old_end_byte{0};
    ByteOffset m_new_end_byte{0};
    Point m_start_point{};
    Point m_old_end_point{};
    Point m_new_end_point{};
    Utf16Point m_start_utf16{};
    Utf16Point m_old_end_utf16{};
    std::string m_inserted_text;
};

}  // namespace uyawa::core
