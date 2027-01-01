// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/settings_dialog.hpp
// Purpose:     Master-detail MDL v2.0 Settings dialog with instant apply
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/window.h>

#include <filesystem>
#include <functional>

#include "uyawa/services/settings_service.hpp"
#include "uyawa/theme/theme_registry.hpp"

namespace uyawa::ui {

struct UiEditorPreferences {
    bool m_show_line_numbers{true};
    bool m_highlight_active_line{true};
};

using SettingsApplyCallback =
    std::function<void(const uyawa::services::EditorSettings &, const UiEditorPreferences &)>;

struct SettingsDialogCallbacks {
    SettingsApplyCallback m_on_apply;
    std::function<void()> m_on_select_font;
    std::function<void()> m_on_open_config_file;
    std::function<void(std::string message)> m_on_toast;
};

/// @brief Displays the master-detail MDL Settings dialog (changes apply & save immediately).
void show_settings_dialog(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                          const uyawa::services::EditorSettings &current_settings,
                          const UiEditorPreferences &current_ui_prefs,
                          const std::filesystem::path &settings_file,
                          SettingsDialogCallbacks callbacks);

}  // namespace uyawa::ui
