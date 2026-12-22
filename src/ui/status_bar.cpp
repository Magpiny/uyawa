// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/status_bar.cpp
// Purpose:     Owner-drawn MDL v2.0 status bar with Zed-compact telemetry & clock
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/status_bar.hpp"

#include <wx/dcbuffer.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <format>

#include "uyawa/ui/icon_library.hpp"
#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

namespace {

[[nodiscard]] std::uint32_t blend_rgb24(std::uint32_t a, std::uint32_t b, double t) noexcept {
    const auto lerp = [t](std::uint32_t c0, std::uint32_t c1) -> std::uint32_t {
        return static_cast<std::uint32_t>(std::clamp(
            std::lround((static_cast<double>(c0) * (1.0 - t)) + (static_cast<double>(c1) * t)), 0L,
            255L));
    };
    const std::uint32_t r = lerp((a >> 16U) & 0xFFU, (b >> 16U) & 0xFFU);
    const std::uint32_t g = lerp((a >> 8U) & 0xFFU, (b >> 8U) & 0xFFU);
    const std::uint32_t bl = lerp(a & 0xFFU, b & 0xFFU);
    return (r << 16U) | (g << 8U) | bl;
}

[[nodiscard]] std::string format_human_bytes(std::uint64_t bytes) {
    if (bytes < 1024U) {
        return std::format("{} B", bytes);
    }
    if (bytes < 1024U * 1024U) {
        return std::format("{:.1f} KB", static_cast<double>(bytes) / 1024.0);
    }
    return std::format("{:.1f} MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
}

}  // namespace

StatusBar::StatusBar(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                     std::function<void()> on_debug_clicked)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
      m_registry(&registry),
      m_on_debug_clicked(std::move(on_debug_clicked)),
      m_clock_text(FormatLocalDateTime()),
      m_clock_timer(this) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    // Compact Zed-style status bar typography (~8.5pt).
    m_base_font_pt = 9;
    SetUiScale(1.0F);

    Bind(wxEVT_PAINT, &StatusBar::OnPaint, this);
    Bind(wxEVT_MOTION, &StatusBar::OnMouseMove, this);
    Bind(wxEVT_LEAVE_WINDOW, &StatusBar::OnMouseLeave, this);
    Bind(wxEVT_LEFT_UP, &StatusBar::OnLeftUp, this);
    Bind(wxEVT_SIZE, [this](wxSizeEvent &evt) {
        Refresh(false);
        evt.Skip();
    });
    Bind(wxEVT_TIMER, &StatusBar::OnClockTick, this);
    m_clock_timer.Start(1000);
    ApplyTheme();
}

StatusBar::~StatusBar() {
    m_clock_timer.Stop();
}

std::string StatusBar::FormatLocalDateTime() {
    const std::time_t now = std::time(nullptr);
    std::tm local_tm{};
#ifdef _WIN32
    localtime_s(&local_tm, &now);
#else
    localtime_r(&now, &local_tm);
#endif
    std::array<char, 64> date_buf{};
    (void)std::strftime(date_buf.data(), date_buf.size(), "%a %d %B %Y", &local_tm);

    int hour12 = local_tm.tm_hour % 12;
    if (hour12 == 0) {
        hour12 = 12;
    }
    const char *ampm = (local_tm.tm_hour >= 12) ? "PM" : "AM";
    return std::format("{}|{}:{:02d}{}", date_buf.data(), hour12, local_tm.tm_min, ampm);
}

void StatusBar::UpdateStatus(StatusSnapshot snapshot) {
    m_snapshot = std::move(snapshot);
    Refresh(false);
}

void StatusBar::ApplyTheme() {
    SetBackgroundColour(to_wx_colour(m_registry->Active().m_ui.m_surface));
    Refresh(false);
}

int StatusBar::ScaledHeightPx() const {
    return std::max(FromDIP(22),
                    static_cast<int>(std::lround(static_cast<float>(FromDIP(24)) *
                                                 std::clamp(m_ui_scale, 0.85F, 1.25F))));
}

void StatusBar::SetUiScale(float scale) {
    m_ui_scale = std::clamp(scale, 0.85F, 1.25F);
    const double pt = std::clamp(8.5 * static_cast<double>(m_ui_scale), 7.5, 10.5);
    wxFontInfo info(pt);
    if (!m_font_family.empty()) {
        info.FaceName(wxString::FromUTF8(m_font_family));
    }
    wxFont f(info);
    if (f.IsOk()) {
        SetFont(f);
    }
    SetMinSize(wxSize(-1, ScaledHeightPx()));
    Refresh(false);
}

void StatusBar::SetUiFontFamily(const std::string &family) {
    m_font_family = family;
    SetUiScale(m_ui_scale);
}

void StatusBar::OnClockTick(wxTimerEvent & /*evt*/) {
    const std::string next = FormatLocalDateTime();
    if (next != m_clock_text) {
        m_clock_text = next;
        Refresh(false);
    }
}

void StatusBar::OnMouseMove(wxMouseEvent &evt) {
    const bool over = m_debug_rect.Contains(evt.GetPosition());
    SetCursor(wxCursor(over ? wxCURSOR_HAND : wxCURSOR_ARROW));
    if (over != m_hover_debug) {
        m_hover_debug = over;
        if (over) {
            SetToolTip("Open C++ / Rust Debugger (F5)");
        } else {
            UnsetToolTip();
        }
        Refresh(false);
    }
}

void StatusBar::OnMouseLeave(wxMouseEvent & /*evt*/) {
    if (m_hover_debug) {
        m_hover_debug = false;
        SetCursor(wxCursor(wxCURSOR_ARROW));
        UnsetToolTip();
        Refresh(false);
    }
}

void StatusBar::OnLeftUp(wxMouseEvent &evt) {
    if (m_debug_rect.Contains(evt.GetPosition()) && m_on_debug_clicked) {
        m_on_debug_clicked();
    }
}

void StatusBar::OnPaint(wxPaintEvent & /*evt*/) {
    wxAutoBufferedPaintDC dc(this);
    const wxSize sz = GetClientSize();
    const auto &theme = m_registry->Active();
    const auto &ui = theme.m_ui;
    const auto &status = theme.m_status;

    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface)));
    dc.DrawRectangle(wxRect(sz));

    // Top 1px structural hairline.
    dc.SetPen(wxPen(to_wx_colour(ui.m_border), 1));
    dc.DrawLine(0, 0, sz.GetWidth(), 0);

    wxFont font = GetFont();
    dc.SetFont(font);

    const int pad_x = FromDIP(uyawa::theme::space::SM);
    const int sep_gap = FromDIP(6);
    const wxSize ref_ext = dc.GetTextExtent("Ag");
    const int ty = (sz.GetHeight() - ref_ext.GetHeight()) / 2;

    auto draw_seg = [&](int &x, const std::string &text, std::uint32_t rgb24) {
        const wxString ws = wxString::FromUTF8(text);
        dc.SetTextForeground(to_wx_colour(rgb24));
        dc.DrawText(ws, x, ty);
        x += dc.GetTextExtent(ws).GetWidth();
    };

    auto draw_sep = [&](int &x) {
        x += sep_gap;
        draw_seg(x, "|", ui.m_border_strong);
        x += sep_gap;
    };

    // --- LEFT-ALIGNED ZONE: Debug icon, Vim mode, Git branch, Diagnostics, Ln/Col, Dirty ---
    int left_x = pad_x;

    // Clickable Debug icon (opens C++/Rust GDB/LLDB Debug panel).
    const int dbg_icon_dip =
        static_cast<int>(std::clamp(std::lround(14.0 * static_cast<double>(m_ui_scale)), 12L, 19L));
    const int dbg_px = FromDIP(dbg_icon_dip);
    const int dbg_btn_w = dbg_px + FromDIP(6);
    const int dbg_btn_h = sz.GetHeight() - FromDIP(4);
    m_debug_rect = wxRect(left_x, FromDIP(2), dbg_btn_w, dbg_btn_h);
    if (m_hover_debug) {
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface_elev)));
        dc.DrawRoundedRectangle(m_debug_rect,
                                static_cast<double>(FromDIP(uyawa::theme::radius::XS)));
    }
    if (const auto bmp =
            render_tinted_svg(UiIconId::DEBUG_BUG, m_hover_debug ? ui.m_accent : ui.m_text_muted,
                              wxSize(dbg_icon_dip, dbg_icon_dip))
                .GetBitmapFor(this);
        bmp.IsOk()) {
        dc.DrawBitmap(bmp, left_x + FromDIP(3), (sz.GetHeight() - dbg_px) / 2, true);
    }
    left_x += dbg_btn_w + FromDIP(4);

    if (!m_snapshot.m_vim_mode_badge.empty()) {
        const wxString vw = wxString::FromUTF8(m_snapshot.m_vim_mode_badge);
        const wxSize vext = dc.GetTextExtent(vw);
        const int vpad = FromDIP(6);
        const int vbw = vext.GetWidth() + (vpad * 2);
        const int vbh = sz.GetHeight() - FromDIP(6);
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(to_wx_colour(ui.m_accent)));
        dc.DrawRoundedRectangle(left_x, (sz.GetHeight() - vbh) / 2, vbw, vbh,
                                static_cast<double>(FromDIP(uyawa::theme::radius::XS)));
        dc.SetTextForeground(to_wx_colour(ui.m_on_accent));
        dc.DrawText(vw, left_x + vpad, (sz.GetHeight() - vext.GetHeight()) / 2);
        left_x += vbw + FromDIP(6);
    }

    if (!m_snapshot.m_git_branch.empty()) {
        draw_seg(left_x, "git:" + m_snapshot.m_git_branch, ui.m_accent);
        if (m_snapshot.m_has_active_file) {
            draw_sep(left_x);
        }
    }

    if (m_snapshot.m_has_active_file) {
        const int diag_icon_dip = static_cast<int>(
            std::clamp(std::lround(14.0 * static_cast<double>(m_ui_scale)), 12L, 19L));
        const int diag_icon_px = FromDIP(diag_icon_dip);
        const int diag_icon_y = (sz.GetHeight() - diag_icon_px) / 2;

        // Always render semantic Red (error), Amber (warning), and Blue (info) icons:
        // softly tinted at 0 and full saturation when non-zero.
        const std::uint32_t err_icon_rgb = m_snapshot.m_error_count > 0U
                                               ? status.m_error
                                               : blend_rgb24(ui.m_text_muted, status.m_error, 0.75);
        const std::uint32_t warn_icon_rgb =
            m_snapshot.m_warning_count > 0U ? status.m_warning
                                            : blend_rgb24(ui.m_text_muted, status.m_warning, 0.75);
        const std::uint32_t info_icon_rgb = m_snapshot.m_info_count > 0U
                                                ? status.m_info
                                                : blend_rgb24(ui.m_text_muted, status.m_info, 0.75);

        const std::uint32_t err_txt_rgb =
            m_snapshot.m_error_count > 0U ? status.m_error : ui.m_text_muted;
        const std::uint32_t warn_txt_rgb =
            m_snapshot.m_warning_count > 0U ? status.m_warning : ui.m_text_muted;
        const std::uint32_t info_txt_rgb =
            m_snapshot.m_info_count > 0U ? status.m_info : ui.m_text_muted;

        auto draw_diag_item = [&](UiIconId icon_id, std::uint32_t count, std::uint32_t icon_rgb,
                                  std::uint32_t txt_rgb, int gap) {
            if (const auto bmp =
                    render_tinted_svg(icon_id, icon_rgb, wxSize(diag_icon_dip, diag_icon_dip))
                        .GetBitmapFor(this);
                bmp.IsOk()) {
                dc.DrawBitmap(bmp, left_x, diag_icon_y, true);
                left_x += diag_icon_px + FromDIP(4);
            }
            draw_seg(left_x, std::to_string(count), txt_rgb);
            left_x += gap;
        };

        draw_diag_item(UiIconId::ERROR_CIRCLE, m_snapshot.m_error_count, err_icon_rgb, err_txt_rgb,
                       FromDIP(9));
        draw_diag_item(UiIconId::WARNING_TRIANGLE, m_snapshot.m_warning_count, warn_icon_rgb,
                       warn_txt_rgb, FromDIP(9));
        draw_diag_item(UiIconId::INFO, m_snapshot.m_info_count, info_icon_rgb, info_txt_rgb, 0);
        draw_sep(left_x);

        std::string pos_text = std::format("Ln {}, Col {}", m_snapshot.m_line, m_snapshot.m_column);
        if (m_snapshot.m_cursor_count > 1U) {
            pos_text += std::format(" ({} cursors)", m_snapshot.m_cursor_count);
        } else if (m_snapshot.m_selected_bytes > 0U) {
            pos_text += std::format(" ({} sel)", m_snapshot.m_selected_bytes);
        }
        draw_seg(left_x, pos_text, ui.m_text_primary);

        if (m_snapshot.m_is_dirty) {
            left_x += FromDIP(6);
            draw_seg(left_x, "●", ui.m_accent);
        }
    }

    // --- RIGHT-ALIGNED ZONE: Spaces, Encoding, EOL, Lines/Size, Language, Theme, Renderer ---
    const wxString badge_ws = wxString::FromUTF8(m_snapshot.m_renderer_badge);
    const wxSize badge_ext = dc.GetTextExtent(badge_ws);
    const int badge_pad = FromDIP(6);
    const int badge_w = badge_ext.GetWidth() + (badge_pad * 2);
    const int badge_h = sz.GetHeight() - FromDIP(6);
    const int badge_x = sz.GetWidth() - pad_x - badge_w;
    const int badge_y = (sz.GetHeight() - badge_h) / 2;

    // Softly dimmed accent pill (low-glare MDL badge).
    const std::uint32_t badge_bg = blend_rgb24(ui.m_surface_elev, ui.m_accent, 0.28);
    const std::uint32_t badge_border = blend_rgb24(ui.m_border_strong, ui.m_accent, 0.45);
    const std::uint32_t badge_fg = blend_rgb24(ui.m_text_primary, ui.m_accent, 0.35);

    dc.SetPen(wxPen(to_wx_colour(badge_border), 1));
    dc.SetBrush(wxBrush(to_wx_colour(badge_bg)));
    dc.DrawRoundedRectangle(badge_x, badge_y, badge_w, badge_h,
                            static_cast<double>(FromDIP(uyawa::theme::radius::XS)));

    dc.SetTextForeground(to_wx_colour(badge_fg));
    dc.DrawText(badge_ws, badge_x + badge_pad, badge_y + ((badge_h - badge_ext.GetHeight()) / 2));

    std::string right_text;
    if (m_snapshot.m_has_active_file) {
        const std::string indent_str = std::format(
            "{}: {}", m_snapshot.m_insert_spaces ? "Spaces" : "Tabs", m_snapshot.m_tab_width);
        const std::string size_str = std::format("{}L · {}", m_snapshot.m_total_lines,
                                                 format_human_bytes(m_snapshot.m_byte_length));
        right_text = std::format("{} | {} | {} | {} | {} | {}", indent_str, m_snapshot.m_encoding,
                                 m_snapshot.m_eol, size_str, m_snapshot.m_language,
                                 m_registry->ActiveDisplayName());
    } else {
        right_text = std::string(m_registry->ActiveDisplayName());
    }

    const wxString right_ws = wxString::FromUTF8(right_text);
    const wxSize right_ext = dc.GetTextExtent(right_ws);
    const int right_x = badge_x - FromDIP(uyawa::theme::space::SM) - right_ext.GetWidth();
    if (right_x > left_x + FromDIP(8)) {
        dc.SetTextForeground(to_wx_colour(ui.m_text_muted));
        dc.DrawText(right_ws, right_x, ty);
    }

    // --- CENTER-ALIGNED ZONE: Live Local Date & Time ("Mon December 2026|8:03AM") ---
    const wxString clock_ws = wxString::FromUTF8(m_clock_text);
    const wxSize clock_ext = dc.GetTextExtent(clock_ws);
    const int min_gap = FromDIP(8);
    int clock_x = (sz.GetWidth() - clock_ext.GetWidth()) / 2;
    if (clock_x < left_x + min_gap) {
        clock_x = left_x + min_gap;
    }
    if (clock_x + clock_ext.GetWidth() + min_gap <= right_x) {
        dc.SetTextForeground(to_wx_colour(ui.m_text_primary));
        dc.DrawText(clock_ws, clock_x, ty);
    }
}

}  // namespace uyawa::ui
