// /////////////////////////////////////////////////////////////////////////////
// Name:        src/main.cpp
// Purpose:     Uyawa v1.0.5 application entry point & CLI file launcher
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <wx/image.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include "uyawa/core/text_buffer.hpp"
#include "uyawa/platform/cli_args.hpp"
#include "uyawa/ui/app.hpp"
#include "uyawa/ui/main_frame.hpp"

namespace uyawa::ui {

namespace {

#ifndef _WIN32
/// @brief Cleans up any legacy NoDisplay=true user desktop override so system
///        packages (/usr/share/applications/dev.magpiny.uyawa.desktop) stay visible
///        in application launchers and software centers.
void ensure_linux_desktop_icon_installed() {
    const char *home = std::getenv("HOME");
    if (home == nullptr || home[0] == '\0') {
        return;
    }
    std::error_code ec;
    const std::filesystem::path user_desktop = std::filesystem::path(home) / ".local" / "share" /
                                               "applications" / "dev.magpiny.uyawa.desktop";
    if (std::filesystem::is_regular_file(user_desktop, ec) && !ec) {
        std::ifstream ifs(user_desktop);
        std::string line;
        bool has_no_display = false;
        while (std::getline(ifs, line)) {
            if (line.find("NoDisplay=true") != std::string::npos) {
                has_no_display = true;
                break;
            }
        }
        ifs.close();
        if (has_no_display) {
            std::filesystem::remove(user_desktop, ec);
        }
    }
}
#endif

}  // namespace

bool UyawaApp::OnInit() {
    SetAppName("dev.magpiny.uyawa");
    SetClassName("dev.magpiny.uyawa");
    SetAppDisplayName("Uyawa");
#ifndef _WIN32
    ensure_linux_desktop_icon_installed();
#endif
    std::vector<std::string> owned_args;
    std::vector<std::string_view> arg_views;
    for (int i = 1; i < argc; ++i) {
        owned_args.push_back(argv[i].utf8_string());
    }
    arg_views.reserve(owned_args.size());
    for (const auto &s : owned_args) {
        arg_views.emplace_back(s);
    }

    const auto cli = uyawa::platform::parse_cli_args(arg_views);
    if (cli.m_show_version) {
        std::puts("uyawa 1.0.5 (ISO C++23 · MDL v2.0 · wxWidgets 3.4)");
        m_exit_immediately = true;
        return true;
    }

    if (cli.m_show_help) {
        std::puts(
            "Usage: uyawa [options] [file[:line[:col]] ...]\n"
            "  --software       Force SIMD CPU compositor\n"
            "  --safe-mode      Start without loading native plugins\n"
            "  --new-window     Open a new workspace window\n"
            "  --diff A B       Compare two files\n"
            "  --wait           Wait for window close before returning\n"
            "  --version        Print Uyawa version and exit");
        m_exit_immediately = true;
        return true;
    }

#ifdef __WXMSW__
    MSWEnableDarkMode(wxApp::DarkMode_Always);
#endif
    wxInitAllImageHandlers();

    auto *frame = new MainFrame("Uyawa 1.0.5", cli.m_force_software, cli.m_safe_mode);
    if (cli.m_diff_pair.has_value()) {
        frame->OpenDiffFiles(cli.m_diff_pair->first, cli.m_diff_pair->second);
    } else if (!cli.m_targets.empty()) {
        std::error_code ec;
        for (const auto &target : cli.m_targets) {
            if (std::filesystem::is_directory(target.m_path, ec) && !ec) {
                frame->OpenWorkspaceFolder(target.m_path);
            } else if (target.m_line.has_value()) {
                frame->OpenFileAtLocation(target.m_path, *target.m_line, target.m_col.value_or(1U));
            } else {
                frame->OpenFileFromDisk(target.m_path);
            }
        }
    }
    frame->Show(true);
    return true;
}

int UyawaApp::OnRun() {
    if (m_exit_immediately) {
        return 0;
    }
    return wxApp::OnRun();
}

}  // namespace uyawa::ui

wxIMPLEMENT_APP(uyawa::ui::UyawaApp);
