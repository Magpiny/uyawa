// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/ime_bridge.hpp
// Purpose:     Native IME pre-edit state & OS candidate-window caret positioning
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/gdicmn.h>
#include <wx/window.h>

#include <cstdint>
#include <string>
#include <string_view>

namespace uyawa::ui {

/// @brief Tracks active inline IME composition text (CJK, dead keys, accented input).
struct ImeCompositionState {
    std::string m_preedit_utf8;
    std::uint32_t m_cursor_byte{0};
    bool m_active{false};
};

/// @brief Cross-platform bridge positioning the OS IME candidate popup at the active caret.
class ImeBridge {
   public:
    ImeBridge() = default;
    ~ImeBridge() = default;

    ImeBridge(const ImeBridge &) = delete;
    ImeBridge &operator=(const ImeBridge &) = delete;
    ImeBridge(ImeBridge &&) noexcept = default;
    ImeBridge &operator=(ImeBridge &&) noexcept = default;

    void BeginOrUpdatePreedit(std::string_view utf8, std::uint32_t cursor_byte);
    void EndPreedit() noexcept;

    /// @brief Reports the active caret screen-relative rect to Win32 Imm32 / GTK IMContext.
    void UpdateCaretRect(wxWindow *window, const wxRect &caret_rect) noexcept;

    [[nodiscard]] const ImeCompositionState &State() const noexcept { return m_state; }

   private:
    ImeCompositionState m_state;
};

}  // namespace uyawa::ui
