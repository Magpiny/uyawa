// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/extensions_dialog.hpp
// Purpose:     Master-detail MDL v2.0 Plugins & Extensions Manager dialog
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
#include <string>
#include <string_view>
#include <vector>

#include "uyawa/plugin/plugin_host.hpp"
#include "uyawa/theme/theme_registry.hpp"

namespace uyawa::ui {

struct ExtensionsDialogCallbacks {
    std::function<void(std::string_view plugin_id, bool disabled)> m_on_toggle_disabled;
    std::function<void(std::string message)> m_on_toast;
};

/// @brief Displays the master-detail MDL Plugins Manager dialog (Ctrl+Shift+X).
void show_extensions_dialog(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                            uyawa::plugin::PluginHost &host,
                            const std::filesystem::path &user_plugins_dir,
                            const std::filesystem::path &bundled_plugins_dir,
                            const std::vector<std::string> &disabled_plugins, bool safe_mode,
                            ExtensionsDialogCallbacks callbacks = {});

}  // namespace uyawa::ui
