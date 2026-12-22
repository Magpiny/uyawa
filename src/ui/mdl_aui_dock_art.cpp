// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/mdl_aui_dock_art.cpp
// Purpose:     Owner-drawn MDL v2.0 wxAuiDockArt implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/mdl_aui_dock_art.hpp"

#include <wx/aui/framemanager.h>
#include <wx/dc.h>
#include <wx/window.h>

#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

MdlAuiDockArt::MdlAuiDockArt(const uyawa::theme::ThemeRegistry &registry) : m_registry(&registry) {
    SetMetric(wxAUI_DOCKART_SASH_SIZE, 4);
    SetMetric(wxAUI_DOCKART_CAPTION_SIZE, 28);
    SetMetric(wxAUI_DOCKART_PANE_BORDER_SIZE, 1);
    SetMetric(wxAUI_DOCKART_GRADIENT_TYPE, wxAUI_GRADIENT_NONE);
    SyncFromTheme();
}

void MdlAuiDockArt::SyncFromTheme() {
    const auto &ui = m_registry->Active().m_ui;
    SetColour(wxAUI_DOCKART_BACKGROUND_COLOUR, to_wx_colour(ui.m_canvas));
    SetColour(wxAUI_DOCKART_SASH_COLOUR, to_wx_colour(ui.m_border));
    SetColour(wxAUI_DOCKART_BORDER_COLOUR, to_wx_colour(ui.m_border));
    SetColour(wxAUI_DOCKART_ACTIVE_CAPTION_COLOUR, to_wx_colour(ui.m_surface_elev));
    SetColour(wxAUI_DOCKART_INACTIVE_CAPTION_COLOUR, to_wx_colour(ui.m_surface));
    SetColour(wxAUI_DOCKART_ACTIVE_CAPTION_TEXT_COLOUR, to_wx_colour(ui.m_text_primary));
    SetColour(wxAUI_DOCKART_INACTIVE_CAPTION_TEXT_COLOUR, to_wx_colour(ui.m_text_muted));
}

void MdlAuiDockArt::DrawBackground(wxDC &dc, wxWindow * /*window*/, int /*orientation*/,
                                   const wxRect &rect) {
    const auto &ui = m_registry->Active().m_ui;
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(to_wx_colour(ui.m_canvas)));
    dc.DrawRectangle(rect);
}

void MdlAuiDockArt::DrawSash(wxDC &dc, wxWindow * /*window*/, int orientation, const wxRect &rect) {
    const auto &ui = m_registry->Active().m_ui;
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(to_wx_colour(ui.m_canvas)));
    dc.DrawRectangle(rect);

    dc.SetPen(wxPen(to_wx_colour(ui.m_border), 1));
    if (orientation == wxHORIZONTAL) {
        const int mid_y = rect.GetTop() + (rect.GetHeight() / 2);
        dc.DrawLine(rect.GetLeft(), mid_y, rect.GetRight(), mid_y);
    } else {
        const int mid_x = rect.GetLeft() + (rect.GetWidth() / 2);
        dc.DrawLine(mid_x, rect.GetTop(), mid_x, rect.GetBottom());
    }
}

void MdlAuiDockArt::DrawBorder(wxDC &dc, wxWindow * /*window*/, const wxRect &rect,
                               wxAuiPaneInfo & /*pane*/) {
    const auto &theme = m_registry->Active();
    dc.SetBrush(*wxTRANSPARENT_BRUSH);
    dc.SetPen(wxPen(to_wx_colour(theme.m_ui.m_border), 1));
    dc.DrawRectangle(rect);

    // MDL §3.4 Dark-Mode Specular Rim: subtle top-edge studio highlight.
    if (theme.m_polarity == uyawa::theme::Polarity::DARK) {
        dc.SetPen(wxPen(
            to_wx_colour(theme.m_ui.m_text_primary, uyawa::theme::alpha::SPECULAR_TOP_RIM), 1));
        dc.DrawLine(rect.GetLeft() + 1, rect.GetTop() + 1, rect.GetRight() - 1, rect.GetTop() + 1);
    }
}

void MdlAuiDockArt::DrawCaption(wxDC &dc, wxWindow *window, const wxString &text,
                                const wxRect &rect, wxAuiPaneInfo &pane) {
    const auto &theme = m_registry->Active();
    const bool active = pane.HasFlag(wxAuiPaneInfo::optionActive);
    const auto bg = active ? theme.m_ui.m_surface_elev : theme.m_ui.m_surface;
    const auto fg = active ? theme.m_ui.m_text_primary : theme.m_ui.m_text_muted;

    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(to_wx_colour(bg)));
    dc.DrawRectangle(rect);

    // Bottom hairline separating caption from pane content.
    dc.SetPen(wxPen(to_wx_colour(theme.m_ui.m_border), 1));
    dc.DrawLine(rect.GetLeft(), rect.GetBottom(), rect.GetRight(), rect.GetBottom());

    if (active) {
        dc.SetPen(wxPen(to_wx_colour(theme.m_ui.m_accent), 2));
        dc.DrawLine(rect.GetLeft(), rect.GetTop() + 1, rect.GetRight(), rect.GetTop() + 1);
    }

    wxFont font = window != nullptr ? window->GetFont() : dc.GetFont();
    font.SetWeight(wxFONTWEIGHT_SEMIBOLD);
    dc.SetFont(font);
    dc.SetTextForeground(to_wx_colour(fg));

    const int pad_x = window != nullptr ? window->FromDIP(uyawa::theme::space::MD) : 12;
    const wxSize ext = dc.GetTextExtent(text);
    const int text_y = rect.GetTop() + ((rect.GetHeight() - ext.GetHeight()) / 2);
    dc.DrawText(text, rect.GetLeft() + pad_x, text_y);
}

}  // namespace uyawa::ui
