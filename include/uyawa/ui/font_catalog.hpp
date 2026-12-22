// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/font_catalog.hpp
// Purpose:     System font discovery, Nerd/Symbol/Emoji fallback & picker dialog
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
#include <vector>

#include "uyawa/theme/theme_registry.hpp"

namespace uyawa::ui {

struct SystemFontEntry {
    std::string m_family;
    std::filesystem::path m_file_path;
    bool m_is_monospace{false};
};

using FontSelectedCallback = std::function<void(const SystemFontEntry &)>;

/// @brief Enumerates installed system TrueType/OpenType fonts (monospace sorted first).
[[nodiscard]] std::vector<SystemFontEntry> enumerate_system_fonts();

/// @brief Picks the best default monospace/Nerd coding font installed on this host.
[[nodiscard]] SystemFontEntry find_default_coding_font();

/// @brief Discovers installed Nerd Font, Unicode symbol, and color emoji fallback font files.
[[nodiscard]] std::vector<std::filesystem::path> discover_symbol_fallback_fonts();

/// @brief Displays an MDL-styled System Font Chooser dialog with live preview.
void show_font_picker_dialog(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                             const std::string &current_family, FontSelectedCallback on_selected);

}  // namespace uyawa::ui
