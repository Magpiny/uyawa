// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/status_bar.hpp
// Purpose:     Owner-drawn MDL v2.0 status bar with live telemetry & clock
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/panel.h>
#include <wx/timer.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

#include "uyawa/theme/theme_registry.hpp"

namespace uyawa::ui {

struct StatusSnapshot {
    bool m_has_active_file{false};
    std::uint32_t m_line{1};
    std::uint32_t m_column{1};
    std::size_t m_cursor_count{1};
    std::size_t m_selected_bytes{0};
    std::uint64_t m_total_lines{1};
    std::uint64_t m_byte_length{0};
    std::uint32_t m_error_count{0};
    std::uint32_t m_warning_count{0};
    std::uint32_t m_info_count{0};
    std::uint8_t m_tab_width{4};
    bool m_insert_spaces{true};
    bool m_is_dirty{false};
    std::string m_language{"Plain Text"};
    std::string m_encoding{"UTF-8"};
    std::string m_eol{"LF"};
    std::string m_git_branch{};
    std::string m_vim_mode_badge{};
    std::string m_renderer_badge{"CPU: SIMD"};
};

/// @brief Owner-drawn 28-DIP MDL status bar with live diagnostics, indentation,
///        language, Git branch, centered date/time clock, Debug icon, and renderer telemetry.
class StatusBar final : public wxPanel {
   public:
    StatusBar(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
              std::function<void()> on_debug_clicked = {});
    ~StatusBar() override;

    void UpdateStatus(StatusSnapshot snapshot);
    void ApplyTheme();
    void SetUiScale(float scale);
    void SetUiFontFamily(const std::string &family);
    [[nodiscard]] int ScaledHeightPx() const;

    /// @brief Formats the current local time as e.g. "Mon December 2026|7:33AM".
    [[nodiscard]] static std::string FormatLocalDateTime();

   private:
    void OnPaint(wxPaintEvent &evt);
    void OnClockTick(wxTimerEvent &evt);
    void OnMouseMove(wxMouseEvent &evt);
    void OnMouseLeave(wxMouseEvent &evt);
    void OnLeftUp(wxMouseEvent &evt);

    const uyawa::theme::ThemeRegistry *m_registry{nullptr};
    std::function<void()> m_on_debug_clicked;
    wxRect m_debug_rect{};
    bool m_hover_debug{false};
    StatusSnapshot m_snapshot;
    std::string m_clock_text;
    wxTimer m_clock_timer;
    float m_ui_scale{1.0F};
    int m_base_font_pt{10};
    std::string m_font_family;
};

}  // namespace uyawa::ui
