// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/debug_panel.cpp
// Purpose:     Interactive C++ & Rust GDB/LLDB Debug panel implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-22
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/debug_panel.hpp"

#include <wx/sizer.h>

#include <array>

#include "uyawa/lsp/lsp_session_manager.hpp"
#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

namespace {

[[nodiscard]] std::string detect_debugger_binary(bool prefer_rust) {
    if (prefer_rust) {
        if (const auto p = uyawa::lsp::find_executable_on_path("rust-gdb"); p) {
            return p->string();
        }
        if (const auto p = uyawa::lsp::find_executable_on_path("rust-lldb"); p) {
            return p->string();
        }
    }
    if (const auto p = uyawa::lsp::find_executable_on_path("gdb"); p) {
        return p->string();
    }
    if (const auto p = uyawa::lsp::find_executable_on_path("lldb"); p) {
        return p->string();
    }
    return {};
}

}  // namespace

DebugPanel::DebugPanel(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                       std::function<void()> on_close)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
      m_registry(&registry),
      m_on_close(std::move(on_close)) {
    auto *root = new wxBoxSizer(wxVERTICAL);

    // Top control bar: Target binary + Start / Continue / Next / Step / Backtrace / Stop / Close.
    auto *top = new wxBoxSizer(wxHORIZONTAL);
    m_title = new wxStaticText(this, wxID_ANY, "DEBUG (C++ / Rust)");
    wxFont tf = m_title->GetFont();
    tf.SetWeight(wxFONTWEIGHT_BOLD);
    m_title->SetFont(tf);
    top->Add(m_title, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(10));

    m_target_input =
        new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(FromDIP(260), -1));
    m_target_input->SetHint(
        "Path to C++ or Rust executable (e.g. build/.../app or target/debug/app)");
    top->Add(m_target_input, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(6));

    auto add_btn = [&](const char *lbl, auto fn) {
        auto *b =
            new wxButton(this, wxID_ANY, lbl, wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        b->SetCursor(wxCursor(wxCURSOR_HAND));
        b->Bind(wxEVT_BUTTON, [fn](wxCommandEvent &) { fn(); });
        top->Add(b, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(4));
    };

    add_btn("Start", [this]() { StartSession(); });
    add_btn("Run", [this]() { SendCommand("run"); });
    add_btn("Cont", [this]() { SendCommand("continue"); });
    add_btn("Next", [this]() { SendCommand("next"); });
    add_btn("Step", [this]() { SendCommand("step"); });
    add_btn("BT", [this]() { SendCommand("bt"); });
    add_btn("Stop", [this]() { StopSession(); });
    add_btn("Close", [this]() {
        if (m_on_close) {
            m_on_close();
        }
    });
    root->Add(top, 0, wxEXPAND | wxALL, FromDIP(6));

    m_output = new wxTextCtrl(this, wxID_ANY,
                              "Uyawa C++ / Rust Debugger (GDB / LLDB)\n"
                              "Enter your binary path above and click Start. Examples: `b main`, "
                              "`run`, `next`, `bt`, `p var`.\n",
                              wxDefaultPosition, wxDefaultSize,
                              wxTE_MULTILINE | wxTE_READONLY | wxBORDER_NONE);
    m_output->SetFont(wxFont(wxFontInfo(9.5).Family(wxFONTFAMILY_TELETYPE)));
    root->Add(m_output, 1, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(6));

    m_cmd_input =
        new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER);
    m_cmd_input->SetHint("Enter GDB / LLDB command (e.g. b main.cpp:42, run, p x, info locals)...");
    m_cmd_input->SetFont(wxFont(wxFontInfo(9.5).Family(wxFONTFAMILY_TELETYPE)));
    m_cmd_input->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent &) {
        const std::string cmd = m_cmd_input->GetValue().utf8_string();
        m_cmd_input->Clear();
        if (!cmd.empty()) {
            SendCommand(cmd);
        }
    });
    root->Add(m_cmd_input, 0, wxEXPAND | wxALL, FromDIP(6));

    SetSizer(root);
    ApplyTheme();
}

DebugPanel::~DebugPanel() {
    StopSession();
}

void DebugPanel::SetWorkspaceRoot(const std::filesystem::path &root) {
    m_workspace_root = root;
    if (m_target_input->GetValue().empty() && !root.empty()) {
        std::error_code ec;
        const std::array<std::filesystem::path, 3> candidates{{
            root / "build" / "linux-x64-asan" / "uyawa",
            root / "build" / "linux-x64-release" / "uyawa",
            root / "target" / "debug",
        }};
        for (const auto &c : candidates) {
            if (std::filesystem::is_regular_file(c, ec) && !ec) {
                m_target_input->SetValue(wxString::FromUTF8(c.string()));
                break;
            }
        }
    }
}

void DebugPanel::StartSession() {
    StopSession();
    const std::string target = m_target_input->GetValue().utf8_string();
    const bool is_rust = (target.find("target/") != std::string::npos);
    const std::string dbg = detect_debugger_binary(is_rust);
    if (dbg.empty()) {
        AppendOutput("[error] Neither gdb nor lldb found on PATH. Install gdb or lldb to debug.\n");
        return;
    }

    std::vector<std::string> args;
    if (dbg.find("gdb") != std::string::npos) {
        args.push_back("-q");
    }
    if (!target.empty()) {
        args.push_back(target);
    }

    auto spawned = uyawa::platform::ChildProcess::Spawn(uyawa::platform::ProcessConfig{
        .m_executable = dbg,
        .m_args = std::move(args),
        .m_working_dir =
            m_workspace_root.empty() ? std::filesystem::current_path() : m_workspace_root,
    });
    if (!spawned) {
        AppendOutput("[error] Failed to spawn debugger: " + dbg + "\n");
        return;
    }
    m_proc = std::move(*spawned);
    AppendOutput("[debug] Started " + dbg + (target.empty() ? "" : (" " + target)) + "\n");

    m_reader = std::jthread([this](std::stop_token stop) {
        std::array<char, 2048> buf{};
        while (!stop.stop_requested()) {
            const auto got = m_proc.ReadStdout(buf);
            if (!got || *got == 0U) {
                break;
            }
            std::string chunk(buf.data(), *got);
            CallAfter([this, chunk = std::move(chunk)]() { AppendOutput(chunk); });
        }
    });
}

void DebugPanel::SendCommand(const std::string &cmd) {
    if (!m_proc.IsRunning()) {
        AppendOutput("[debug] No active session — click Start first.\n");
        return;
    }
    AppendOutput("> " + cmd + "\n");
    (void)m_proc.WriteStdin(cmd + "\n");
}

void DebugPanel::StopSession() {
    if (m_proc.IsRunning()) {
        (void)m_proc.WriteStdin("quit\n");
        m_proc.CloseStdin();
        m_proc.Terminate();
    }
    if (m_reader.joinable()) {
        m_reader.request_stop();
        m_reader.join();
    }
}

void DebugPanel::AppendOutput(const std::string &text) {
    if (m_output != nullptr) {
        m_output->AppendText(wxString::FromUTF8(text));
    }
}

void DebugPanel::ApplyTheme() {
    const auto &ui = m_registry->Active().m_ui;
    SetBackgroundColour(to_wx_colour(ui.m_surface));
    SetForegroundColour(to_wx_colour(ui.m_text_primary));
    m_title->SetForegroundColour(to_wx_colour(ui.m_accent));
    m_target_input->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    m_target_input->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    m_output->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    m_output->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    m_cmd_input->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    m_cmd_input->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    Refresh(false);
}

}  // namespace uyawa::ui
