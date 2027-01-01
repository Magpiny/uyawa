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

[[nodiscard]] std::string format_session_duration(std::chrono::steady_clock::time_point start) {
    const auto elapsed_min =
        std::chrono::duration_cast<std::chrono::minutes>(std::chrono::steady_clock::now() - start)
            .count();
    if (elapsed_min < 60) {
        return std::format("{}m", elapsed_min);
    }
    const auto hrs = elapsed_min / 60;
    const auto mins = elapsed_min % 60;
    if (mins == 0) {
        return std::format("{}h", hrs);
    }
    return std::format("{}h {:02d}m", hrs, mins);
}

}  // namespace

StatusBar::StatusBar(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                     StatusBarCallbacks callbacks)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
      m_registry(&registry),
      m_callbacks(std::move(callbacks)),
      m_clock_text(FormatLocalDateTime()),
      m_session_text("0m"),
      m_session_start(std::chrono::steady_clock::now()),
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
    return std::format("{} | {}:{:02d}{}", date_buf.data(), hour12, local_tm.tm_min, ampm);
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
    const std::string next_sess = format_session_duration(m_session_start);
    if (next != m_clock_text || next_sess != m_session_text) {
        m_clock_text = next;
        m_session_text = next_sess;
        Refresh(false);
    }
}

void StatusBar::OnMouseMove(wxMouseEvent &evt) {
    const wxPoint pos = evt.GetPosition();
    const bool over_dbg = m_debug_rect.Contains(pos);
    const bool over_git = !m_snapshot.m_git_branch.empty() && m_git_rect.Contains(pos);
    const bool over_diag = m_snapshot.m_has_active_file && m_diag_rect.Contains(pos);
    const bool over_pos = m_snapshot.m_has_active_file && m_pos_rect.Contains(pos);
    const bool over_indent = m_snapshot.m_has_active_file && m_indent_rect.Contains(pos);
    const bool over_lang = m_snapshot.m_has_active_file && m_lang_rect.Contains(pos);
    const bool over_theme = m_theme_rect.Contains(pos);
    const bool any_hover =
        over_dbg || over_git || over_diag || over_pos || over_indent || over_lang || over_theme;
    SetCursor(wxCursor(any_hover ? wxCURSOR_HAND : wxCURSOR_ARROW));
    if (over_dbg != m_hover_debug || over_git != m_hover_git || over_diag != m_hover_diag ||
        over_pos != m_hover_pos || over_indent != m_hover_indent || over_lang != m_hover_lang ||
        over_theme != m_hover_theme) {
        m_hover_debug = over_dbg;
        m_hover_git = over_git;
        m_hover_diag = over_diag;
        m_hover_pos = over_pos;
        m_hover_indent = over_indent;
        m_hover_lang = over_lang;
        m_hover_theme = over_theme;
        if (over_dbg) {
            SetToolTip("Open C++ / Rust Debugger (F5)");
        } else if (over_git) {
            std::string tip = "Git branch: " + m_snapshot.m_git_branch;
            if (m_snapshot.m_git_status_known) {
                if (m_snapshot.m_git_added == 0U && m_snapshot.m_git_modified == 0U &&
                    m_snapshot.m_git_deleted == 0U) {
                    tip += " (clean working tree)";
                } else {
                    tip +=
                        std::format(" — {} added, {} modified, {} deleted", m_snapshot.m_git_added,
                                    m_snapshot.m_git_modified, m_snapshot.m_git_deleted);
                }
                if (m_snapshot.m_git_ahead > 0U || m_snapshot.m_git_behind > 0U) {
                    tip += std::format(" (ahead {}, behind {})", m_snapshot.m_git_ahead,
                                       m_snapshot.m_git_behind);
                }
            }
            tip += " · Click to open Split Diff";
            SetToolTip(wxString::FromUTF8(tip));
        } else if (over_diag) {
            SetToolTip("Jump to next diagnostic in file");
        } else if (over_pos) {
            SetToolTip("Go to Line (Ctrl+G)");
        } else if (over_indent) {
            SetToolTip("Click to cycle tab width (2 / 4 / 8)");
        } else if (over_lang) {
            SetToolTip("Language Servers — " + m_snapshot.m_language);
        } else if (over_theme) {
            SetToolTip("Switch color theme (F8)");
        } else {
            UnsetToolTip();
        }
        Refresh(false);
    }
}

void StatusBar::OnMouseLeave(wxMouseEvent & /*evt*/) {
    if (m_hover_debug || m_hover_git || m_hover_diag || m_hover_pos || m_hover_indent ||
        m_hover_lang || m_hover_theme) {
        m_hover_debug = false;
        m_hover_git = false;
        m_hover_diag = false;
        m_hover_pos = false;
        m_hover_indent = false;
        m_hover_lang = false;
        m_hover_theme = false;
        SetCursor(wxCursor(wxCURSOR_ARROW));
        UnsetToolTip();
        Refresh(false);
    }
}

void StatusBar::OnLeftUp(wxMouseEvent &evt) {
    const wxPoint pos = evt.GetPosition();
    if (m_debug_rect.Contains(pos) && m_callbacks.m_on_debug_clicked) {
        m_callbacks.m_on_debug_clicked();
    } else if (!m_snapshot.m_git_branch.empty() && m_git_rect.Contains(pos) &&
               m_callbacks.m_on_git_clicked) {
        m_callbacks.m_on_git_clicked();
    } else if (m_snapshot.m_has_active_file && m_diag_rect.Contains(pos) &&
               m_callbacks.m_on_diagnostics_clicked) {
        m_callbacks.m_on_diagnostics_clicked();
    } else if (m_snapshot.m_has_active_file && m_pos_rect.Contains(pos) &&
               m_callbacks.m_on_position_clicked) {
        m_callbacks.m_on_position_clicked();
    } else if (m_snapshot.m_has_active_file && m_indent_rect.Contains(pos) &&
               m_callbacks.m_on_indent_clicked) {
        m_callbacks.m_on_indent_clicked();
    } else if (m_snapshot.m_has_active_file && m_lang_rect.Contains(pos) &&
               m_callbacks.m_on_language_clicked) {
        m_callbacks.m_on_language_clicked(m_snapshot.m_language);
    } else if (m_theme_rect.Contains(pos) && m_callbacks.m_on_theme_clicked) {
        m_callbacks.m_on_theme_clicked();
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

    m_git_rect = wxRect();
    m_diag_rect = wxRect();
    m_pos_rect = wxRect();
    if (!m_snapshot.m_git_branch.empty()) {
        const int git_start = left_x;
        // Measure total git segment width so we can paint a clean hover pill behind it.
        const std::string branch_txt = "git:" + m_snapshot.m_git_branch;
        int git_w = dc.GetTextExtent(wxString::FromUTF8(branch_txt)).GetWidth();
        const bool is_clean = m_snapshot.m_git_status_known && m_snapshot.m_git_added == 0U &&
                              m_snapshot.m_git_modified == 0U && m_snapshot.m_git_deleted == 0U;
        std::string added_txt;
        std::string mod_txt;
        std::string del_txt;
        std::string sync_txt;
        if (m_snapshot.m_git_status_known) {
            if (is_clean) {
                git_w += FromDIP(5) + dc.GetTextExtent(wxString::FromUTF8("✓")).GetWidth();
            } else {
                if (m_snapshot.m_git_added > 0U) {
                    added_txt = std::format("+{}", m_snapshot.m_git_added);
                    git_w +=
                        FromDIP(5) + dc.GetTextExtent(wxString::FromUTF8(added_txt)).GetWidth();
                }
                if (m_snapshot.m_git_modified > 0U) {
                    mod_txt = std::format("~{}", m_snapshot.m_git_modified);
                    git_w += FromDIP(5) + dc.GetTextExtent(wxString::FromUTF8(mod_txt)).GetWidth();
                }
                if (m_snapshot.m_git_deleted > 0U) {
                    del_txt = std::format("-{}", m_snapshot.m_git_deleted);
                    git_w += FromDIP(5) + dc.GetTextExtent(wxString::FromUTF8(del_txt)).GetWidth();
                }
            }
            if (m_snapshot.m_git_ahead > 0U) {
                sync_txt += std::format("↑{}", m_snapshot.m_git_ahead);
            }
            if (m_snapshot.m_git_behind > 0U) {
                if (!sync_txt.empty()) {
                    sync_txt.push_back(' ');
                }
                sync_txt += std::format("↓{}", m_snapshot.m_git_behind);
            }
            if (!sync_txt.empty()) {
                git_w += FromDIP(5) + dc.GetTextExtent(wxString::FromUTF8(sync_txt)).GetWidth();
            }
        }
        m_git_rect = wxRect(git_start - FromDIP(3), FromDIP(2), git_w + FromDIP(6),
                            sz.GetHeight() - FromDIP(4));
        if (m_hover_git) {
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface_elev)));
            dc.DrawRoundedRectangle(m_git_rect,
                                    static_cast<double>(FromDIP(uyawa::theme::radius::XS)));
        }
        draw_seg(left_x, branch_txt, ui.m_accent);
        if (m_snapshot.m_git_status_known) {
            if (is_clean) {
                left_x += FromDIP(5);
                draw_seg(left_x, "✓", status.m_success);
            } else {
                if (!added_txt.empty()) {
                    left_x += FromDIP(5);
                    draw_seg(left_x, added_txt, status.m_success);
                }
                if (!mod_txt.empty()) {
                    left_x += FromDIP(5);
                    draw_seg(left_x, mod_txt, status.m_warning);
                }
                if (!del_txt.empty()) {
                    left_x += FromDIP(5);
                    draw_seg(left_x, del_txt, status.m_error);
                }
            }
            if (!sync_txt.empty()) {
                left_x += FromDIP(5);
                draw_seg(left_x, sync_txt, ui.m_text_muted);
            }
        }
        if (m_snapshot.m_has_active_file) {
            draw_sep(left_x);
        }
    }

    if (m_snapshot.m_has_active_file) {
        const int diag_start_x = left_x;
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

        if (m_hover_diag && !m_diag_rect.IsEmpty()) {
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface_elev)));
            dc.DrawRoundedRectangle(m_diag_rect,
                                    static_cast<double>(FromDIP(uyawa::theme::radius::XS)));
        }
        draw_diag_item(UiIconId::ERROR_CIRCLE, m_snapshot.m_error_count, err_icon_rgb, err_txt_rgb,
                       FromDIP(9));
        draw_diag_item(UiIconId::WARNING_TRIANGLE, m_snapshot.m_warning_count, warn_icon_rgb,
                       warn_txt_rgb, FromDIP(9));
        draw_diag_item(UiIconId::INFO, m_snapshot.m_info_count, info_icon_rgb, info_txt_rgb, 0);
        m_diag_rect = wxRect(diag_start_x - FromDIP(3), FromDIP(2),
                             (left_x - diag_start_x) + FromDIP(6), sz.GetHeight() - FromDIP(4));
        draw_sep(left_x);

        std::string pos_text = std::format("Ln {}, Col {}", m_snapshot.m_line, m_snapshot.m_column);
        if (m_snapshot.m_cursor_count > 1U) {
            pos_text += std::format(" ({} cursors)", m_snapshot.m_cursor_count);
        } else if (m_snapshot.m_selected_bytes > 0U) {
            pos_text += std::format(" ({} sel)", m_snapshot.m_selected_bytes);
        }
        const int pos_w = dc.GetTextExtent(wxString::FromUTF8(pos_text)).GetWidth();
        m_pos_rect = wxRect(left_x - FromDIP(3), FromDIP(2), pos_w + FromDIP(6),
                            sz.GetHeight() - FromDIP(4));
        if (m_hover_pos) {
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface_elev)));
            dc.DrawRoundedRectangle(m_pos_rect,
                                    static_cast<double>(FromDIP(uyawa::theme::radius::XS)));
        }
        draw_seg(left_x, pos_text, m_hover_pos ? ui.m_accent : ui.m_text_primary);

        if (m_snapshot.m_is_dirty) {
            left_x += FromDIP(6);
            draw_seg(left_x, "●", ui.m_accent);
        }
    }

    // --- RIGHT-ALIGNED ZONE: Spaces, Encoding, EOL, Lines/Size, [LSP dot] Language, Theme ---
    m_lang_rect = wxRect();
    m_indent_rect = wxRect();
    m_theme_rect = wxRect();
    std::string right_indent;
    std::string right_mid;
    std::string right_lang;
    std::string right_theme_sep;
    const std::string right_theme = m_registry->ActiveDisplayName();
    if (m_snapshot.m_has_active_file) {
        right_indent = std::format("{}: {}", m_snapshot.m_insert_spaces ? "Spaces" : "Tabs",
                                   m_snapshot.m_tab_width);
        const std::string size_str = std::format("{}L · {}", m_snapshot.m_total_lines,
                                                 format_human_bytes(m_snapshot.m_byte_length));
        right_mid =
            std::format(" | {} | {} | {} | ", m_snapshot.m_encoding, m_snapshot.m_eol, size_str);
        right_lang = m_snapshot.m_language;
        right_theme_sep = " | ";
    }

    const wxString ind_ws = wxString::FromUTF8(right_indent);
    const wxString mid_ws = wxString::FromUTF8(right_mid);
    const wxString lang_ws = wxString::FromUTF8(right_lang);
    const wxString tsep_ws = wxString::FromUTF8(right_theme_sep);
    const wxString theme_ws = wxString::FromUTF8(right_theme);
    const int ind_w = ind_ws.empty() ? 0 : dc.GetTextExtent(ind_ws).GetWidth();
    const int mid_w = mid_ws.empty() ? 0 : dc.GetTextExtent(mid_ws).GetWidth();
    const int dot_d = FromDIP(6);
    const int dot_slot = lang_ws.empty() ? 0 : (dot_d + FromDIP(5));
    const int lang_w = lang_ws.empty() ? 0 : dc.GetTextExtent(lang_ws).GetWidth();
    const int tsep_w = tsep_ws.empty() ? 0 : dc.GetTextExtent(tsep_ws).GetWidth();
    const int theme_w = theme_ws.empty() ? 0 : dc.GetTextExtent(theme_ws).GetWidth();
    const int total_right_w = ind_w + mid_w + dot_slot + lang_w + tsep_w + theme_w;
    const int right_x = sz.GetWidth() - pad_x - total_right_w;
    if (right_x > left_x + FromDIP(8)) {
        int cur_rx = right_x;
        if (!ind_ws.empty()) {
            m_indent_rect = wxRect(cur_rx - FromDIP(3), FromDIP(2), ind_w + FromDIP(6),
                                   sz.GetHeight() - FromDIP(4));
            if (m_hover_indent) {
                dc.SetPen(*wxTRANSPARENT_PEN);
                dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface_elev)));
                dc.DrawRoundedRectangle(m_indent_rect,
                                        static_cast<double>(FromDIP(uyawa::theme::radius::XS)));
            }
            dc.SetTextForeground(to_wx_colour(m_hover_indent ? ui.m_accent : ui.m_text_muted));
            dc.DrawText(ind_ws, cur_rx, ty);
            cur_rx += ind_w;
        }
        if (!mid_ws.empty()) {
            dc.SetTextForeground(to_wx_colour(ui.m_text_muted));
            dc.DrawText(mid_ws, cur_rx, ty);
            cur_rx += mid_w;
        }
        if (!lang_ws.empty()) {
            m_lang_rect = wxRect(cur_rx - FromDIP(3), FromDIP(2), dot_slot + lang_w + FromDIP(6),
                                 sz.GetHeight() - FromDIP(4));
            if (m_hover_lang) {
                dc.SetPen(*wxTRANSPARENT_PEN);
                dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface_elev)));
                dc.DrawRoundedRectangle(m_lang_rect,
                                        static_cast<double>(FromDIP(uyawa::theme::radius::XS)));
            }
            // Subtle 6px LSP indicator dot next to language name.
            const int dot_y = (sz.GetHeight() - dot_d) / 2;
            if (m_snapshot.m_lsp_active) {
                dc.SetPen(*wxTRANSPARENT_PEN);
                dc.SetBrush(wxBrush(to_wx_colour(status.m_success)));
                dc.DrawEllipse(cur_rx, dot_y, dot_d, dot_d);
            } else {
                dc.SetBrush(*wxTRANSPARENT_BRUSH);
                dc.SetPen(wxPen(to_wx_colour(ui.m_text_muted), 1));
                dc.DrawEllipse(cur_rx, dot_y, dot_d, dot_d);
            }
            dc.SetTextForeground(to_wx_colour(m_hover_lang ? ui.m_accent : ui.m_text_muted));
            dc.DrawText(lang_ws, cur_rx + dot_slot, ty);
            cur_rx += dot_slot + lang_w;
        }
        if (!tsep_ws.empty()) {
            dc.SetTextForeground(to_wx_colour(ui.m_text_muted));
            dc.DrawText(tsep_ws, cur_rx, ty);
            cur_rx += tsep_w;
        }
        if (!theme_ws.empty()) {
            m_theme_rect = wxRect(cur_rx - FromDIP(4), FromDIP(2), theme_w + FromDIP(8),
                                  sz.GetHeight() - FromDIP(4));
            if (m_hover_theme) {
                dc.SetPen(*wxTRANSPARENT_PEN);
                dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface_elev)));
                dc.DrawRoundedRectangle(m_theme_rect,
                                        static_cast<double>(FromDIP(uyawa::theme::radius::XS)));
            }
            dc.SetTextForeground(to_wx_colour(m_hover_theme ? ui.m_accent : ui.m_text_muted));
            dc.DrawText(theme_ws, cur_rx, ty);
        }
    }

    // --- CENTER-ALIGNED ZONE: Live Local Date, Time & Session Timer ("Fri 01 January 2027 | 2:26PM
    // · 7m") ---
    const wxString clock_ws = wxString::FromUTF8(m_clock_text + " · " + m_session_text);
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
