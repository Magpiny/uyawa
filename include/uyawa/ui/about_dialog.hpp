// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/about_dialog.hpp
// Purpose:     Product-focused About Uyawa, Keyboard Shortcuts & License dialogs
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/window.h>

#include <string_view>

#include "uyawa/theme/theme_registry.hpp"

namespace uyawa::ui {

void show_about_dialog(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                       std::string_view renderer_badge);

void show_license_dialog(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry);

void show_shortcuts_dialog(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry);

}  // namespace uyawa::ui
