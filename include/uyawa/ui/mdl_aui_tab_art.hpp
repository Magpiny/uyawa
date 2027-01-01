// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/mdl_aui_tab_art.hpp
// Purpose:     Owner-drawn MDL v2.0 wxAuiTabArt with concentric pills & 1-frame swap
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/aui/tabart.h>

#include "uyawa/theme/theme_registry.hpp"

namespace uyawa::ui {

/// @brief Custom wxAuiTabArt rendering MDL v2.0 28-DIP tab strips and accent indicators.
class MdlAuiTabArt final : public wxAuiSimpleTabArt {
   public:
    explicit MdlAuiTabArt(const uyawa::theme::ThemeRegistry &registry);
    ~MdlAuiTabArt() override = default;

    wxAuiTabArt *Clone() override;

    void DrawBackground(wxDC &dc, wxWindow *wnd, const wxRect &rect) override;
    void DrawTab(wxDC &dc, wxWindow *wnd, const wxAuiNotebookPage &page, const wxRect &in_rect,
                 int close_button_state, wxRect *out_tab_rect, wxRect *out_button_rect,
                 int *x_extent) override;
    void DrawButton(wxDC &dc, wxWindow *wnd, const wxRect &in_rect, int bitmap_id, int button_state,
                    int orientation, wxRect *out_rect) override;

   private:
    const uyawa::theme::ThemeRegistry *m_registry{nullptr};
};

}  // namespace uyawa::ui
