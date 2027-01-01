// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/mdl_aui_tab_art.cpp
// Purpose:     Owner-drawn MDL v2.0 wxAuiTabArt with language icons & flush tabs
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/mdl_aui_tab_art.hpp"

#include <wx/aui/auibook.h>
#include <wx/dc.h>
#include <wx/window.h>

#include <algorithm>

#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

MdlAuiTabArt::MdlAuiTabArt(const uyawa::theme::ThemeRegistry &registry) : m_registry(&registry) {}

wxAuiTabArt *MdlAuiTabArt::Clone() {
    return new MdlAuiTabArt(*m_registry);
}

void MdlAuiTabArt::DrawBackground(wxDC &dc, wxWindow * /*wnd*/, const wxRect &rect) {
    const auto &ui = m_registry->Active().m_ui;
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface)));
    dc.DrawRectangle(rect);

    dc.SetPen(wxPen(to_wx_colour(ui.m_border), 1));
    dc.DrawLine(rect.GetLeft(), rect.GetBottom(), rect.GetRight(), rect.GetBottom());
}

void MdlAuiTabArt::DrawTab(wxDC &dc, wxWindow *wnd, const wxAuiNotebookPage &page,
                           const wxRect &in_rect, int close_button_state, wxRect *out_tab_rect,
                           wxRect *out_button_rect, int *x_extent) {
    const auto &theme = m_registry->Active();
    const auto &ui = theme.m_ui;

    wxFont font = wnd->GetFont();
    font.SetWeight(page.active ? wxFONTWEIGHT_SEMIBOLD : wxFONTWEIGHT_NORMAL);
    dc.SetFont(font);

    const int pad_x = wnd->FromDIP(uyawa::theme::space::MD);
    const wxBitmap icon_bmp = page.bitmap.IsOk() ? page.bitmap.GetBitmapFor(wnd) : wxNullBitmap;
    const int icon_w = icon_bmp.IsOk() ? static_cast<int>(icon_bmp.GetLogicalWidth()) : 0;
    const int icon_gap = icon_w > 0 ? wnd->FromDIP(6) : 0;
    const int close_size = (close_button_state != wxAUI_BUTTON_STATE_HIDDEN) ? wnd->FromDIP(14) : 0;
    const int close_gap = close_size > 0 ? wnd->FromDIP(uyawa::theme::space::SM) : 0;
    const wxSize text_ext = dc.GetTextExtent(page.caption);
    const int tab_w =
        pad_x + icon_w + icon_gap + text_ext.GetWidth() + close_gap + close_size + pad_x;
    const int tab_h = in_rect.GetHeight();

    const wxRect tab_rect(in_rect.GetX(), in_rect.GetY(), tab_w, tab_h);
    const wxPoint mouse_pos = wnd->ScreenToClient(wxGetMousePosition());
    const bool tab_hovered = tab_rect.Contains(mouse_pos);

    const auto bg = page.active ? ui.m_canvas : (tab_hovered ? ui.m_surface_elev : ui.m_surface);
    const auto fg = (page.active || tab_hovered) ? ui.m_text_primary : ui.m_text_muted;

    // Flush Zed/VS Code tab geometry: active tab merges seamlessly into canvas below.
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(to_wx_colour(bg)));
    dc.DrawRectangle(tab_rect.GetLeft(), tab_rect.GetTop(), tab_rect.GetWidth(),
                     page.active ? (tab_rect.GetHeight() + 1) : (tab_rect.GetHeight() - 1));

    // Right 1px divider between tabs.
    dc.SetPen(wxPen(to_wx_colour(ui.m_border), 1));
    dc.DrawLine(tab_rect.GetRight(), tab_rect.GetTop() + wnd->FromDIP(4), tab_rect.GetRight(),
                tab_rect.GetBottom() - wnd->FromDIP(4));

    if (page.active) {
        // Crisp 2px Tulivu accent top bar + left hairline; bottom stays open into canvas.
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(to_wx_colour(ui.m_accent)));
        dc.DrawRectangle(tab_rect.GetLeft(), tab_rect.GetTop(), tab_rect.GetWidth(),
                         wnd->FromDIP(2));
        dc.SetPen(wxPen(to_wx_colour(ui.m_border), 1));
        dc.DrawLine(tab_rect.GetLeft(), tab_rect.GetTop(), tab_rect.GetLeft(),
                    tab_rect.GetBottom());
        dc.DrawLine(tab_rect.GetRight(), tab_rect.GetTop(), tab_rect.GetRight(),
                    tab_rect.GetBottom());
    }

    int cur_x = tab_rect.GetLeft() + pad_x;
    if (icon_bmp.IsOk()) {
        const int ih = static_cast<int>(icon_bmp.GetLogicalHeight());
        const int iy = tab_rect.GetTop() + ((tab_rect.GetHeight() - ih) / 2);
        dc.DrawBitmap(icon_bmp, cur_x, iy, true);
        cur_x += icon_w + icon_gap;
    }

    dc.SetTextForeground(to_wx_colour(fg));
    const int text_y = tab_rect.GetTop() + ((tab_rect.GetHeight() - text_ext.GetHeight()) / 2);
    dc.DrawText(page.caption, cur_x, text_y);

    if (close_size > 0) {
        const int bx = tab_rect.GetRight() - pad_x - close_size;
        const int by = tab_rect.GetTop() + ((tab_rect.GetHeight() - close_size) / 2);
        const wxRect btn_rect(bx, by, close_size, close_size);
        const bool show_close = page.active || tab_hovered ||
                                close_button_state == wxAUI_BUTTON_STATE_HOVER ||
                                close_button_state == wxAUI_BUTTON_STATE_PRESSED;
        if (show_close) {
            if (close_button_state == wxAUI_BUTTON_STATE_HOVER ||
                close_button_state == wxAUI_BUTTON_STATE_PRESSED) {
                dc.SetPen(*wxTRANSPARENT_PEN);
                dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface_elev)));
                dc.DrawRoundedRectangle(
                    btn_rect, static_cast<double>(wnd->FromDIP(uyawa::theme::radius::XS)));
            }
            dc.SetPen(wxPen(
                to_wx_colour(close_button_state == wxAUI_BUTTON_STATE_HOVER ? ui.m_accent
                                                                            : ui.m_text_muted),
                1));
            const int inset = wnd->FromDIP(3);
            dc.DrawLine(btn_rect.GetLeft() + inset, btn_rect.GetTop() + inset,
                        btn_rect.GetRight() - inset, btn_rect.GetBottom() - inset);
            dc.DrawLine(btn_rect.GetRight() - inset, btn_rect.GetTop() + inset,
                        btn_rect.GetLeft() + inset, btn_rect.GetBottom() - inset);
        }
        if (out_button_rect != nullptr) {
            *out_button_rect = btn_rect;
        }
    }

    if (out_tab_rect != nullptr) {
        *out_tab_rect = tab_rect;
    }
    if (x_extent != nullptr) {
        *x_extent = tab_w;
    }
}

void MdlAuiTabArt::DrawButton(wxDC &dc, wxWindow *wnd, const wxRect &in_rect, int bitmap_id,
                              int button_state, int orientation, wxRect *out_rect) {
    if (button_state == wxAUI_BUTTON_STATE_HIDDEN) {
        if (out_rect != nullptr) {
            *out_rect = wxRect();
        }
        return;
    }

    const auto &ui = m_registry->Active().m_ui;
    const int btn_w = wnd->FromDIP(28);
    const int btn_h = in_rect.GetHeight();
    const int bx =
        (orientation == wxRIGHT) ? (in_rect.GetX() + in_rect.GetWidth() - btn_w) : in_rect.GetX();
    const wxRect rect(bx, in_rect.GetY(), btn_w, btn_h);

    const bool disabled = (button_state == wxAUI_BUTTON_STATE_DISABLED);
    const bool hovered =
        (button_state == wxAUI_BUTTON_STATE_HOVER || button_state == wxAUI_BUTTON_STATE_PRESSED);

    // Fill behind button so overflowing tabs never bleed through.
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface)));
    dc.DrawRectangle(rect);

    dc.SetPen(wxPen(to_wx_colour(ui.m_border), 1));
    dc.DrawLine(rect.GetLeft(), rect.GetBottom(), rect.GetRight(), rect.GetBottom());

    const int pad = wnd->FromDIP(3);
    const wxRect pill(rect.GetLeft() + pad, rect.GetTop() + pad, rect.GetWidth() - (pad * 2),
                      std::max(1, rect.GetHeight() - (pad * 2) - 1));

    if (hovered && !disabled) {
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface_elev)));
        dc.DrawRoundedRectangle(pill, static_cast<double>(wnd->FromDIP(uyawa::theme::radius::XS)));
    }

    const std::uint32_t fg_rgb =
        disabled ? ui.m_border_strong : (hovered ? ui.m_accent : ui.m_text_primary);
    const int cx = rect.GetLeft() + (rect.GetWidth() / 2);
    const int cy = rect.GetTop() + (rect.GetHeight() / 2);
    const int arm = wnd->FromDIP(4);

    wxPen pen(to_wx_colour(fg_rgb), 2);
    pen.SetCap(wxCAP_ROUND);
    pen.SetJoin(wxJOIN_ROUND);
    dc.SetPen(pen);
    if (bitmap_id == wxAUI_BUTTON_LEFT) {
        dc.DrawLine(cx + (arm / 2), cy - arm, cx - (arm / 2) - 1, cy);
        dc.DrawLine(cx - (arm / 2) - 1, cy, cx + (arm / 2), cy + arm);
    } else if (bitmap_id == wxAUI_BUTTON_RIGHT) {
        dc.DrawLine(cx - (arm / 2), cy - arm, cx + (arm / 2) + 1, cy);
        dc.DrawLine(cx + (arm / 2) + 1, cy, cx - (arm / 2), cy + arm);
    } else if (bitmap_id == wxAUI_BUTTON_WINDOWLIST) {
        dc.DrawLine(cx - arm, cy - (arm / 2), cx, cy + (arm / 2) + 1);
        dc.DrawLine(cx, cy + (arm / 2) + 1, cx + arm, cy - (arm / 2));
    } else if (bitmap_id == wxAUI_BUTTON_CLOSE) {
        const int half = std::max(2, arm - 1);
        dc.DrawLine(cx - half, cy - half, cx + half, cy + half);
        dc.DrawLine(cx + half, cy - half, cx - half, cy + half);
    }

    if (out_rect != nullptr) {
        *out_rect = rect;
    }
}

}  // namespace uyawa::ui
