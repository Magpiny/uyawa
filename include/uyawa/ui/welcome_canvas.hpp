// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/welcome_canvas.hpp
// Purpose:     Clean MDL v2.0 Welcome Screen with Start actions & Recent items
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-22
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/window.h>

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "uyawa/theme/theme_registry.hpp"

namespace uyawa::ui {

struct WelcomeAction {
    std::string m_label;
    std::string m_shortcut;
    std::function<void()> m_on_invoke;
};

struct RecentEntry {
    std::filesystem::path m_path;
    bool m_is_folder{false};
};

/// @brief Centered Welcome screen shown on first run or when all tabs are closed.
class WelcomeCanvas final : public wxWindow {
   public:
    WelcomeCanvas(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                  std::vector<WelcomeAction> actions,
                  std::function<void(const RecentEntry &)> on_open_recent = {});
    ~WelcomeCanvas() override = default;

    void SetRecentItems(std::vector<RecentEntry> recents);
    void ApplyTheme();

   private:
    struct HitItem {
        wxRect m_rect;
        bool m_is_recent{false};
        std::size_t m_index{0};
    };

    void OnPaint(wxPaintEvent &evt);
    void OnMouseMove(wxMouseEvent &evt);
    void OnMouseLeave(wxMouseEvent &evt);
    void OnLeftUp(wxMouseEvent &evt);

    const uyawa::theme::ThemeRegistry *m_registry{nullptr};
    std::vector<WelcomeAction> m_actions;
    std::vector<RecentEntry> m_recents;
    std::function<void(const RecentEntry &)> m_on_open_recent;
    std::vector<HitItem> m_hit_items;
    int m_hover_hit{-1};
};

}  // namespace uyawa::ui
