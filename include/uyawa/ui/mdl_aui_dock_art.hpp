// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/mdl_aui_dock_art.hpp
// Purpose:     Owner-drawn MDL v2.0 wxAuiDockArt replacing stock wxAUI chrome
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/aui/dockart.h>

#include "uyawa/theme/theme_registry.hpp"

namespace uyawa::ui {

/// @brief Custom wxAuiDockArt rendering MDL v2.0 flat surfaces, 1px borders & specular rims.
class MdlAuiDockArt final : public wxAuiDefaultDockArt {
   public:
    explicit MdlAuiDockArt(const uyawa::theme::ThemeRegistry &registry);
    ~MdlAuiDockArt() override = default;

    void SyncFromTheme();

    void DrawBackground(wxDC &dc, wxWindow *window, int orientation, const wxRect &rect) override;
    void DrawSash(wxDC &dc, wxWindow *window, int orientation, const wxRect &rect) override;
    void DrawBorder(wxDC &dc, wxWindow *window, const wxRect &rect, wxAuiPaneInfo &pane) override;
    void DrawCaption(wxDC &dc, wxWindow *window, const wxString &text, const wxRect &rect,
                     wxAuiPaneInfo &pane) override;

   private:
    const uyawa::theme::ThemeRegistry *m_registry{nullptr};
};

}  // namespace uyawa::ui
