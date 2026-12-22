// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/ime_bridge.cpp
// Purpose:     Native IME pre-edit state & OS candidate-window positioning
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/ime_bridge.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <imm.h>
#include <windows.h>
#endif

namespace uyawa::ui {

void ImeBridge::BeginOrUpdatePreedit(std::string_view utf8, std::uint32_t cursor_byte) {
    m_state.m_preedit_utf8.assign(utf8);
    m_state.m_cursor_byte = cursor_byte;
    m_state.m_active = !m_state.m_preedit_utf8.empty();
}

void ImeBridge::EndPreedit() noexcept {
    m_state.m_preedit_utf8.clear();
    m_state.m_cursor_byte = 0U;
    m_state.m_active = false;
}

void ImeBridge::UpdateCaretRect(wxWindow *window, const wxRect &caret_rect) noexcept {
    if (window == nullptr) {
        return;
    }
#ifdef _WIN32
    HWND hwnd = static_cast<HWND>(window->GetHWND());
    if (hwnd == nullptr) {
        return;
    }
    if (HIMC himc = ImmGetContext(hwnd); himc != nullptr) {
        COMPOSITIONFORM cf{};
        cf.dwStyle = CFS_POINT;
        cf.ptCurrentPos.x = caret_rect.GetX();
        cf.ptCurrentPos.y = caret_rect.GetY();
        ImmSetCompositionWindow(himc, &cf);
        ImmReleaseContext(hwnd, himc);
    }
#else
    (void)caret_rect;
#endif
}

}  // namespace uyawa::ui
