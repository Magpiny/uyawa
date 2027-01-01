// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/language_servers_dialog.hpp
// Purpose:     Master-detail MDL v2.0 Language Servers manager & log inspector
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2027-01-01
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/window.h>

#include <functional>
#include <string>
#include <string_view>

#include "uyawa/lsp/lsp_session_manager.hpp"
#include "uyawa/theme/theme_registry.hpp"

namespace uyawa::ui {

struct LanguageServerDialogCallbacks {
    std::function<void(std::string_view server_key)> m_on_reopen_docs_for_server;
    std::function<void(std::string_view command)> m_on_run_in_terminal;
    std::function<void(std::string_view server_key, std::string custom_path)> m_on_custom_path;
    std::function<void(std::string_view server_key, bool disabled)> m_on_toggle_disabled;
    std::function<void(std::string message)> m_on_toast;
};

/// @brief Opens the master-detail Language Servers dialog, optionally pre-selecting `initial_key`.
void show_language_servers_dialog(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                                  uyawa::lsp::LspSessionManager &lsp_manager,
                                  std::string_view initial_server_key,
                                  LanguageServerDialogCallbacks callbacks);

}  // namespace uyawa::ui
