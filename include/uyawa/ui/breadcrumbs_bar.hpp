// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/breadcrumbs_bar.hpp
// Purpose:     Compact MDL v2.0 Breadcrumbs bar & Wayland-safe Toast pill
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-22
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/timer.h>
#include <wx/window.h>

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "uyawa/theme/theme_registry.hpp"

namespace uyawa::ui {

/// @brief Compact breadcrumbs strip (`src › ui › main.cpp`) + right-aligned toast notification
/// pill.
class BreadcrumbsBar final : public wxWindow {
   public:
    BreadcrumbsBar(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                   std::function<void(const std::string &)> on_copy_path = {});
    ~BreadcrumbsBar() override = default;

    void SetActivePath(const std::filesystem::path &workspace_root,
                       const std::filesystem::path &file_path, std::string fallback_label = {});
    void ShowToast(std::string message, int duration_ms = 2400,
                   std::function<void()> on_click = {});
    void ApplyTheme();
    void SetUiScale(float scale);
    [[nodiscard]] int ScaledHeightPx() const;

   private:
    void OnPaint(wxPaintEvent &evt);
    void OnLeftUp(wxMouseEvent &evt);

    const uyawa::theme::ThemeRegistry *m_registry{nullptr};
    std::function<void(const std::string &)> m_on_copy_path;
    std::filesystem::path m_file_path;
    std::vector<std::string> m_segments;
    std::string m_display_rel_path;
    std::string m_toast_message;
    std::function<void()> m_on_toast_click;
    wxRect m_toast_rect{};
    wxTimer m_toast_timer;
    float m_ui_scale{1.0F};
    bool m_hovered{false};
};

}  // namespace uyawa::ui
