// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/settings_dialog.hpp
// Purpose:     MDL-styled Editor Settings modal dialog with live preview & save
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/window.h>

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

/// @brief Displays the MDL-styled Editor Settings dialog; invokes `on_apply` on Apply/Save.
void show_settings_dialog(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                          const uyawa::services::EditorSettings &current_settings,
                          const UiEditorPreferences &current_ui_prefs,
                          SettingsApplyCallback on_apply);

}  // namespace uyawa::ui
