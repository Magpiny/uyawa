// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/breadcrumbs_bar.cpp
// Purpose:     Compact MDL v2.0 Breadcrumbs bar & Toast pill implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-22
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/breadcrumbs_bar.hpp"

#include <wx/dcbuffer.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>

#include "uyawa/ui/icon_library.hpp"
#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

BreadcrumbsBar::BreadcrumbsBar(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                               std::function<void(const std::string &)> on_copy_path)
    : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
      m_registry(&registry),
      m_on_copy_path(std::move(on_copy_path)) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetCursor(wxCursor(wxCURSOR_HAND));
    SetToolTip("Click to copy file path");
    SetMinSize(wxSize(100, ScaledHeightPx()));

    Bind(wxEVT_PAINT, &BreadcrumbsBar::OnPaint, this);
    Bind(wxEVT_LEFT_UP, &BreadcrumbsBar::OnLeftUp, this);
    Bind(wxEVT_ENTER_WINDOW, [this](wxMouseEvent &evt) {
        m_hovered = true;
        Refresh(false);
        evt.Skip();
    });
    Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent &evt) {
        m_hovered = false;
        Refresh(false);
        evt.Skip();
    });
    m_toast_timer.Bind(wxEVT_TIMER, [this](wxTimerEvent &) {
        m_toast_message.clear();
        m_on_toast_click = {};
        m_toast_rect = wxRect();
        Refresh(false);
    });
}

int BreadcrumbsBar::ScaledHeightPx() const {
    return std::max(20,
                    static_cast<int>(std::lround(static_cast<float>(FromDIP(22)) * m_ui_scale)));
}

void BreadcrumbsBar::SetUiScale(float scale) {
    m_ui_scale = std::clamp(scale, 0.80F, 1.55F);
    SetMinSize(wxSize(100, ScaledHeightPx()));
    Refresh(false);
}

void BreadcrumbsBar::ApplyTheme() {
    Refresh(false);
}

void BreadcrumbsBar::SetActivePath(const std::filesystem::path &workspace_root,
                                   const std::filesystem::path &file_path,
                                   std::string fallback_label) {
    m_file_path = file_path;
    m_segments.clear();
    m_display_rel_path.clear();

    if (!file_path.empty()) {
        std::error_code ec;
        std::filesystem::path rel = (!workspace_root.empty())
                                        ? std::filesystem::relative(file_path, workspace_root, ec)
                                        : file_path;
        if (ec || rel.empty() || rel.generic_string().starts_with("..")) {
            rel = file_path;
        }
        m_display_rel_path = rel.generic_string();

        // Display the full path (shortening $HOME / %USERPROFILE% to `~`) so even root-level
        // workspace files show real directory context instead of duplicating the tab title.
        std::filesystem::path display_path = file_path;
#ifdef _WIN32
        const char *home_env = std::getenv("USERPROFILE");
#else
        const char *home_env = std::getenv("HOME");
#endif
        if (home_env != nullptr && home_env[0] != '\0') {
            std::error_code home_ec;
            const std::filesystem::path home_dir(home_env);
            const auto from_home = std::filesystem::relative(file_path, home_dir, home_ec);
            if (!home_ec && !from_home.empty() && !from_home.generic_string().starts_with("..")) {
                m_segments.emplace_back("~");
                display_path = from_home;
            }
        }
        for (const auto &part : display_path) {
            const std::string s = part.string();
            if (!s.empty() && s != "/" && s != "\\") {
                m_segments.push_back(s);
            }
        }
        SetToolTip(wxString::FromUTF8(file_path.string() +
                                      "\nClick to copy full path · Shift+Click for relative path"));
    } else if (!fallback_label.empty()) {
        m_display_rel_path = fallback_label;
        m_segments.push_back(std::move(fallback_label));
        SetToolTip("Click to copy path");
    }
    Refresh(false);
}

void BreadcrumbsBar::ShowToast(std::string message, int duration_ms,
                               std::function<void()> on_click) {
    m_toast_message = std::move(message);
    m_on_toast_click = std::move(on_click);
    m_toast_timer.Stop();
    if (!m_toast_message.empty() && duration_ms > 0) {
        m_toast_timer.StartOnce(duration_ms);
    }
    Refresh(false);
}

void BreadcrumbsBar::OnLeftUp(wxMouseEvent &evt) {
    if (!m_toast_message.empty() && m_on_toast_click && m_toast_rect.Contains(evt.GetPosition())) {
        auto cb = std::move(m_on_toast_click);
        m_toast_message.clear();
        m_toast_rect = wxRect();
        m_toast_timer.Stop();
        Refresh(false);
        cb();
        return;
    }
    if (!m_on_copy_path) {
        return;
    }
    if (evt.ShiftDown() && !m_display_rel_path.empty()) {
        m_on_copy_path(m_display_rel_path);
        ShowToast("Copied relative path", 1800);
    } else if (!m_file_path.empty()) {
        m_on_copy_path(m_file_path.string());
        ShowToast("Copied full path", 1800);
    } else if (!m_display_rel_path.empty()) {
        m_on_copy_path(m_display_rel_path);
        ShowToast("Copied path", 1800);
    }
}

void BreadcrumbsBar::OnPaint(wxPaintEvent & /*evt*/) {
    wxAutoBufferedPaintDC dc(this);
    const wxSize sz = GetClientSize();
    if (sz.GetWidth() <= 0 || sz.GetHeight() <= 0) {
        return;
    }

    const auto &ui = m_registry->Active().m_ui;
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(to_wx_colour(ui.m_canvas)));
    dc.DrawRectangle(wxRect(sz));

    dc.SetPen(wxPen(to_wx_colour(ui.m_border), 1));
    dc.DrawLine(0, sz.GetHeight() - 1, sz.GetWidth(), sz.GetHeight() - 1);

    const double pt = std::clamp(7.8 * static_cast<double>(m_ui_scale), 7.0, 11.5);
    wxFont norm_font(wxFontInfo(pt).Family(wxFONTFAMILY_SWISS));
    wxFont toast_font(wxFontInfo(pt).Family(wxFONTFAMILY_SWISS).Bold());

    const auto blend_rgb = [](std::uint32_t a, std::uint32_t b, float t) -> std::uint32_t {
        const auto ar = static_cast<float>((a >> 16U) & 0xFFU);
        const auto ag = static_cast<float>((a >> 8U) & 0xFFU);
        const auto ab = static_cast<float>(a & 0xFFU);
        const auto br = static_cast<float>((b >> 16U) & 0xFFU);
        const auto bg = static_cast<float>((b >> 8U) & 0xFFU);
        const auto bb = static_cast<float>(b & 0xFFU);
        const auto r = static_cast<std::uint32_t>(std::lround(ar + ((br - ar) * t))) & 0xFFU;
        const auto g = static_cast<std::uint32_t>(std::lround(ag + ((bg - ag) * t))) & 0xFFU;
        const auto bl = static_cast<std::uint32_t>(std::lround(ab + ((bb - ab) * t))) & 0xFFU;
        return (r << 16U) | (g << 8U) | bl;
    };
    const std::uint32_t folder_rgb = blend_rgb(ui.m_text_muted, ui.m_canvas, 0.22F);
    const std::uint32_t leaf_rgb = blend_rgb(ui.m_text_muted, ui.m_text_primary, 0.35F);

    int x = FromDIP(12);
    if (!m_file_path.empty()) {
        const auto bmp =
            load_pl_icon_for_path(m_file_path, ui.m_text_muted, wxSize(12, 12)).GetBitmapFor(this);
        if (bmp.IsOk()) {
            const int bh = static_cast<int>(bmp.GetLogicalHeight());
            const int bw = static_cast<int>(bmp.GetLogicalWidth());
            dc.DrawBitmap(bmp, x, (sz.GetHeight() - bh) / 2, true);
            x += bw + FromDIP(5);
        }
    }

    const wxString sep = wxString::FromUTF8(" › ");
    dc.SetFont(norm_font);
    for (std::size_t i = 0U; i < m_segments.size(); ++i) {
        const bool is_last = (i + 1U == m_segments.size());
        dc.SetTextForeground(to_wx_colour(is_last ? leaf_rgb : folder_rgb));
        const wxString seg = wxString::FromUTF8(m_segments[i]);
        const wxSize ext = dc.GetTextExtent(seg);
        dc.DrawText(seg, x, (sz.GetHeight() - ext.GetHeight()) / 2);
        x += ext.GetWidth();
        if (!is_last) {
            dc.SetTextForeground(to_wx_colour(ui.m_border_strong));
            const wxSize sext = dc.GetTextExtent(sep);
            dc.DrawText(sep, x, (sz.GetHeight() - sext.GetHeight()) / 2);
            x += sext.GetWidth();
        }
    }

    // Right-aligned subtle toast notification pill (or subtle "Copy path" hint on hover).
    m_toast_rect = wxRect();
    if (!m_toast_message.empty()) {
        dc.SetFont(toast_font);
        const wxString tw = wxString::FromUTF8(m_toast_message);
        const wxSize text_ext = dc.GetTextExtent(tw);
        const int pw = text_ext.GetWidth() + FromDIP(16);
        const int ph = std::min(sz.GetHeight() - FromDIP(4), text_ext.GetHeight() + FromDIP(4));
        const int px = sz.GetWidth() - pw - FromDIP(10);
        const int py = (sz.GetHeight() - ph) / 2;
        if (px > x + FromDIP(8)) {
            m_toast_rect = wxRect(px, py, pw, ph);
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(to_wx_colour(ui.m_accent)));
            dc.DrawRoundedRectangle(px, py, pw, ph, static_cast<double>(ph) * 0.5);
            dc.SetTextForeground(to_wx_colour(ui.m_on_accent));
            dc.DrawText(tw, px + FromDIP(8), py + ((ph - text_ext.GetHeight()) / 2));
        }
    } else if (m_hovered && !m_file_path.empty()) {
        dc.SetFont(norm_font);
        const wxString hint = "Copy path";
        const wxSize hext = dc.GetTextExtent(hint);
        const int hx = sz.GetWidth() - hext.GetWidth() - FromDIP(12);
        if (hx > x + FromDIP(12)) {
            dc.SetTextForeground(to_wx_colour(ui.m_accent));
            dc.DrawText(hint, hx, (sz.GetHeight() - hext.GetHeight()) / 2);
        }
    }
}

}  // namespace uyawa::ui
