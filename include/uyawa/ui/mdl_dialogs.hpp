// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/mdl_dialogs.hpp
// Purpose:     Custom owner-drawn MDL v2.0 + Tulivu Confirm, Prompt & Alert dialogs
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-22
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/window.h>

#include <optional>
#include <string>
#include <string_view>

#include "uyawa/theme/theme_registry.hpp"

namespace uyawa::ui {

enum class MdlConfirmResult : int { CANCEL = 0, CONFIRM = 1, SECONDARY = 2 };

/// @brief Sleek MDL v2.0 confirmation dialog (Cancel / Confirm, optional destructive red CTA).
[[nodiscard]] bool show_mdl_confirm_dialog(wxWindow *parent,
                                           const uyawa::theme::ThemeRegistry &registry,
                                           std::string_view title, std::string_view message,
                                           std::string_view detail = {},
                                           std::string_view confirm_label = "Confirm",
                                           std::string_view cancel_label = "Cancel",
                                           bool destructive = false);

/// @brief 3-choice MDL v2.0 dialog (e.g., Save / Don't Save / Cancel).
[[nodiscard]] MdlConfirmResult show_mdl_tri_confirm_dialog(
    wxWindow *parent, const uyawa::theme::ThemeRegistry &registry, std::string_view title,
    std::string_view message, std::string_view primary_label, std::string_view secondary_label,
    std::string_view cancel_label = "Cancel");

/// @brief Sleek MDL v2.0 single-line text prompt dialog (New File, Rename, Go to Line, etc.).
[[nodiscard]] std::optional<std::string> show_mdl_prompt_dialog(
    wxWindow *parent, const uyawa::theme::ThemeRegistry &registry, std::string_view title,
    std::string_view prompt, std::string_view initial_value = {}, std::string_view ok_label = "OK");

/// @brief Sleek MDL v2.0 notification / error alert dialog.
void show_mdl_message_dialog(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                             std::string_view title, std::string_view message,
                             std::string_view detail = {}, bool is_error = false);

}  // namespace uyawa::ui
