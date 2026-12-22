// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/welcome_canvas.cpp
// Purpose:     Clean MDL v2.0 Welcome Screen with Start actions & Recent items
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-22
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/welcome_canvas.hpp"

#include <wx/dcbuffer.h>

#include <algorithm>

#include "uyawa/ui/icon_library.hpp"
#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

namespace {

[[nodiscard]] wxString ellipsize_mid(wxDC &dc, const wxString &text, int max_w) {
    if (max_w <= 16 || dc.GetTextExtent(text).GetWidth() <= max_w) {
        return text;
    }
    const wxString ell = wxString::FromUTF8("…");
    const int ell_w = dc.GetTextExtent(ell).GetWidth();
    std::size_t lo = 0U;
    std::size_t hi = text.length();
    while (lo < hi) {
        const std::size_t mid = lo + ((hi - lo + 1U) / 2U);
        if (dc.GetTextExtent(text.Left(mid)).GetWidth() + ell_w <= max_w) {
            lo = mid;
        } else {
            hi = mid - 1U;
        }
    }
    return text.Left(lo) + ell;
}

}  // namespace

WelcomeCanvas::WelcomeCanvas(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                             std::vector<WelcomeAction> actions,
                             std::function<void(const RecentEntry &)> on_open_recent)
    : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
      m_registry(&registry),
      m_actions(std::move(actions)),
      m_on_open_recent(std::move(on_open_recent)) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);

    Bind(wxEVT_PAINT, &WelcomeCanvas::OnPaint, this);
    Bind(wxEVT_MOTION, &WelcomeCanvas::OnMouseMove, this);
    Bind(wxEVT_LEAVE_WINDOW, &WelcomeCanvas::OnMouseLeave, this);
    Bind(wxEVT_LEFT_UP, &WelcomeCanvas::OnLeftUp, this);
}

void WelcomeCanvas::SetRecentItems(std::vector<RecentEntry> recents) {
    m_recents = std::move(recents);
    m_hover_hit = -1;
    Refresh(false);
}

void WelcomeCanvas::ApplyTheme() {
    Refresh(false);
}

void WelcomeCanvas::OnMouseMove(wxMouseEvent &evt) {
    const wxPoint pt = evt.GetPosition();
    int next = -1;
    for (std::size_t i = 0U; i < m_hit_items.size(); ++i) {
        if (m_hit_items[i].m_rect.Contains(pt)) {
            next = static_cast<int>(i);
            break;
        }
    }
    SetCursor(wxCursor(next >= 0 ? wxCURSOR_HAND : wxCURSOR_ARROW));
    if (next != m_hover_hit) {
        m_hover_hit = next;
        Refresh(false);
    }
}

void WelcomeCanvas::OnMouseLeave(wxMouseEvent & /*evt*/) {
    if (m_hover_hit != -1) {
        m_hover_hit = -1;
        SetCursor(wxCursor(wxCURSOR_ARROW));
        Refresh(false);
    }
}

void WelcomeCanvas::OnLeftUp(wxMouseEvent &evt) {
    const wxPoint pt = evt.GetPosition();
    for (const auto &h : m_hit_items) {
        if (h.m_rect.Contains(pt)) {
            if (!h.m_is_recent && h.m_index < m_actions.size() &&
                m_actions[h.m_index].m_on_invoke) {
                m_actions[h.m_index].m_on_invoke();
            } else if (h.m_is_recent && h.m_index < m_recents.size() && m_on_open_recent) {
                m_on_open_recent(m_recents[h.m_index]);
            }
            return;
        }
    }
}

void WelcomeCanvas::OnPaint(wxPaintEvent & /*evt*/) {
    wxAutoBufferedPaintDC dc(this);
    const wxSize sz = GetClientSize();
    if (sz.GetWidth() <= 0 || sz.GetHeight() <= 0) {
        return;
    }

    const auto &ui = m_registry->Active().m_ui;
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(to_wx_colour(ui.m_canvas)));
    dc.DrawRectangle(wxRect(sz));

    const int row_h = FromDIP(36);
    const int row_gap = FromDIP(8);
    const bool two_col = sz.GetWidth() >= FromDIP(760);
    const int col_w = two_col ? FromDIP(320) : std::min(FromDIP(380), sz.GetWidth() - FromDIP(48));
    const int col_gap = FromDIP(32);
    const int total_w = two_col ? (col_w * 2 + col_gap) : col_w;
    const int left_x = std::max(FromDIP(24), (sz.GetWidth() - total_w) / 2);

    const std::size_t recent_show = std::min<std::size_t>(m_recents.size(), 6U);
    const int cols_h =
        FromDIP(28) +
        static_cast<int>(std::max(m_actions.size(), std::max<std::size_t>(1U, recent_show))) *
            (row_h + row_gap);
    const int hero_h = FromDIP(164);
    int y = std::max(FromDIP(28), (sz.GetHeight() - (hero_h + cols_h)) / 2);

    // Centered Hero Banner (Emblem + Title + Tagline).
    const int cx = sz.GetWidth() / 2;
    const auto logo =
        render_tinted_svg(UiIconId::APP_LOGO, ui.m_accent, wxSize(96, 96)).GetBitmapFor(this);
    if (logo.IsOk()) {
        const int lw = static_cast<int>(logo.GetLogicalWidth());
        const int lh = static_cast<int>(logo.GetLogicalHeight());
        dc.DrawBitmap(logo, cx - (lw / 2), y, true);
        y += lh + FromDIP(14);
    }

    wxFont title_font(wxFontInfo(18.0).Family(wxFONTFAMILY_SWISS).Bold());
    dc.SetFont(title_font);
    dc.SetTextForeground(to_wx_colour(ui.m_text_primary));
    const wxString title = "Uyawa";
    const wxSize text_ext = dc.GetTextExtent(title);
    dc.DrawText(title, cx - (text_ext.GetWidth() / 2), y);
    y += text_ext.GetHeight() + FromDIP(4);

    wxFont sub_font(wxFontInfo(9.5).Family(wxFONTFAMILY_SWISS));
    dc.SetFont(sub_font);
    dc.SetTextForeground(to_wx_colour(ui.m_text_muted));
    const wxString sub =
        "Feather weight and blazing fast Text and Code Editor for both legacy and shiny hardware";
    const wxSize sub_ext = dc.GetTextExtent(sub);
    dc.DrawText(sub, cx - (sub_ext.GetWidth() / 2), y);
    y += sub_ext.GetHeight() + FromDIP(28);

    m_hit_items.clear();
    wxFont sec_font(wxFontInfo(9.0).Family(wxFONTFAMILY_SWISS).Bold());
    wxFont lbl_font(wxFontInfo(9.5).Family(wxFONTFAMILY_SWISS));
    wxFont key_font(wxFontInfo(8.5).Family(wxFONTFAMILY_TELETYPE));

    // Left Column: Start actions.
    // Bla an koro aolga manoma cha!
    int start_y = y;
    dc.SetFont(sec_font);
    dc.SetTextForeground(to_wx_colour(ui.m_text_muted));
    dc.DrawText("START", left_x + FromDIP(4), start_y);
    start_y += FromDIP(24);

    for (std::size_t i = 0U; i < m_actions.size(); ++i) {
        const wxRect r(left_x, start_y, col_w, row_h);
        const std::size_t hit_id = m_hit_items.size();
        m_hit_items.push_back(HitItem{r, false, i});
        const bool hov = (static_cast<int>(hit_id) == m_hover_hit);

        dc.SetPen(wxPen(to_wx_colour(hov ? ui.m_accent : ui.m_border), 1));
        dc.SetBrush(wxBrush(to_wx_colour(hov ? ui.m_surface_elev : ui.m_surface)));
        dc.DrawRoundedRectangle(r, static_cast<double>(FromDIP(uyawa::theme::radius::SM)));

        dc.SetFont(lbl_font);
        dc.SetTextForeground(to_wx_colour(ui.m_text_primary));
        const wxString lw = wxString::FromUTF8(m_actions[i].m_label);
        const wxSize lext = dc.GetTextExtent(lw);
        dc.DrawText(lw, r.GetLeft() + FromDIP(14), r.GetTop() + ((row_h - lext.GetHeight()) / 2));

        dc.SetFont(key_font);
        dc.SetTextForeground(to_wx_colour(hov ? ui.m_accent : ui.m_text_muted));
        const wxString kw = wxString::FromUTF8(m_actions[i].m_shortcut);
        const wxSize kext = dc.GetTextExtent(kw);
        dc.DrawText(kw, r.GetRight() - kext.GetWidth() - FromDIP(14),
                    r.GetTop() + ((row_h - kext.GetHeight()) / 2));

        start_y += row_h + row_gap;
    }

    // Right Column (or stacked below): Recent folders & files.
    const int rec_x = two_col ? (left_x + col_w + col_gap) : left_x;
    int rec_y = two_col ? y : (start_y + FromDIP(16));
    dc.SetFont(sec_font);
    dc.SetTextForeground(to_wx_colour(ui.m_text_muted));
    dc.DrawText("RECENT", rec_x + FromDIP(4), rec_y);
    rec_y += FromDIP(24);

    if (recent_show == 0U) {
        dc.SetFont(lbl_font);
        dc.SetTextForeground(to_wx_colour(ui.m_text_muted));
        dc.DrawText("No recent folders or files yet.", rec_x + FromDIP(4), rec_y + FromDIP(6));
    } else {
        for (std::size_t i = 0U; i < recent_show; ++i) {
            const auto &item = m_recents[i];
            const wxRect r(rec_x, rec_y, col_w, row_h);
            const std::size_t hit_id = m_hit_items.size();
            m_hit_items.push_back(HitItem{r, true, i});
            const bool hov = (static_cast<int>(hit_id) == m_hover_hit);

            dc.SetPen(wxPen(to_wx_colour(hov ? ui.m_accent : ui.m_border), 1));
            dc.SetBrush(wxBrush(to_wx_colour(hov ? ui.m_surface_elev : ui.m_surface)));
            dc.DrawRoundedRectangle(r, static_cast<double>(FromDIP(uyawa::theme::radius::SM)));

            const auto icon_bundle =
                item.m_is_folder
                    ? render_tinted_svg(UiIconId::FOLDER, ui.m_accent, wxSize(16, 16))
                    : load_pl_icon_for_path(item.m_path, ui.m_text_muted, wxSize(16, 16));
            const auto bmp = icon_bundle.GetBitmapFor(this);
            int tx = r.GetLeft() + FromDIP(12);
            if (bmp.IsOk()) {
                const int bw = static_cast<int>(bmp.GetLogicalWidth());
                const int bh = static_cast<int>(bmp.GetLogicalHeight());
                dc.DrawBitmap(bmp, tx, r.GetTop() + ((row_h - bh) / 2), true);
                tx += bw + FromDIP(8);
            }

            const std::string name = item.m_path.filename().string().empty()
                                         ? item.m_path.string()
                                         : item.m_path.filename().string();
            dc.SetFont(lbl_font);
            dc.SetTextForeground(to_wx_colour(ui.m_text_primary));
            const int avail = std::max(FromDIP(40), r.GetRight() - tx - FromDIP(12));
            const wxString label = ellipsize_mid(dc, wxString::FromUTF8(name), avail);
            const wxSize lext = dc.GetTextExtent(label);
            dc.DrawText(label, tx, r.GetTop() + ((row_h - lext.GetHeight()) / 2));

            rec_y += row_h + row_gap;
        }
    }
}

}  // namespace uyawa::ui
