// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/debug_panel.hpp
// Purpose:     Interactive C++ & Rust GDB/LLDB Debug panel (Status Bar Debug icon)
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-22
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/button.h>
#include <wx/panel.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <filesystem>
#include <functional>
#include <string>
#include <thread>

#include "uyawa/platform/process_spawner.hpp"
#include "uyawa/theme/theme_registry.hpp"

namespace uyawa::ui {

/// @brief Dockable C++ / Rust debugger console backed by GDB or LLDB (`rust-gdb` / `gdb` / `lldb`).
class DebugPanel final : public wxPanel {
   public:
    DebugPanel(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
               std::function<void()> on_close = {});
    ~DebugPanel() override;

    void SetWorkspaceRoot(const std::filesystem::path &root);
    void ApplyTheme();
    void StopSession();

   private:
    void StartSession();
    void SendCommand(const std::string &cmd);
    void AppendOutput(const std::string &text);

    const uyawa::theme::ThemeRegistry *m_registry{nullptr};
    std::function<void()> m_on_close;
    std::filesystem::path m_workspace_root;
    wxStaticText *m_title{nullptr};
    wxTextCtrl *m_target_input{nullptr};
    wxTextCtrl *m_output{nullptr};
    wxTextCtrl *m_cmd_input{nullptr};
    uyawa::platform::ChildProcess m_proc;
    std::jthread m_reader;
};

}  // namespace uyawa::ui
