// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/extensions_dialog.hpp
// Purpose:     Stage 1.3 MDL Extensions & Plugin Host Manager dialog
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/window.h>

#include <filesystem>

#include "uyawa/plugin/plugin_host.hpp"
#include "uyawa/theme/theme_registry.hpp"

namespace uyawa::ui {

/// @brief Displays the MDL-styled Extensions & Plugins Manager dialog (Ctrl+Shift+X).
void show_extensions_dialog(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                            uyawa::plugin::PluginHost &host,
                            const std::filesystem::path &plugins_dir);

}  // namespace uyawa::ui
