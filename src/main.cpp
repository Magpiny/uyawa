// /////////////////////////////////////////////////////////////////////////////
// Name:        src/main.cpp
// Purpose:     Uyawa v1.0.0 application entry point & CLI file launcher
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <wx/image.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <print>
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
/// @brief Ensures Wayland/XDG compositors resolve `dev.magpiny.uyawa` titlebar & dock icon.
void ensure_linux_desktop_icon_installed() {
    const char *home = std::getenv("HOME");
    if (home == nullptr || home[0] == '\0') {
        return;
    }
    std::error_code ec;
    const std::filesystem::path data_home = std::filesystem::path(home) / ".local" / "share";
    const std::filesystem::path icon_dir = data_home / "icons" / "hicolor" / "scalable" / "apps";
    const std::filesystem::path apps_dir = data_home / "applications";
    const std::filesystem::path icon_dest = icon_dir / "dev.magpiny.uyawa.svg";
    const std::filesystem::path desktop_dest = apps_dir / "dev.magpiny.uyawa.desktop";

    const std::filesystem::path local_svg =
        std::filesystem::current_path(ec) / "assets" / "icons" / "uyawa.svg";
    if (!ec && std::filesystem::is_regular_file(local_svg, ec) &&
        !std::filesystem::exists(icon_dest, ec)) {
        std::filesystem::create_directories(icon_dir, ec);
        std::filesystem::copy_file(local_svg, icon_dest,
                                   std::filesystem::copy_options::overwrite_existing, ec);
    }
    if (!std::filesystem::exists(desktop_dest, ec)) {
        std::filesystem::create_directories(apps_dir, ec);
        std::ofstream ofs(desktop_dest);
        if (ofs) {
            ofs << "[Desktop Entry]\n"
                   "Type=Application\n"
                   "Name=Uyawa\n"
                   "Comment=High-speed GPU/CPU code editor\n"
                   "Icon=dev.magpiny.uyawa\n"
                   "StartupWMClass=dev.magpiny.uyawa\n"
                   "Categories=Development;TextEditor;\n"
                   "NoDisplay=true\n";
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
        std::println("uyawa 1.0.0 (ISO C++23 · MDL v2.0 · wxWidgets 3.4)");
        m_exit_immediately = true;
        return true;
    }

    if (cli.m_show_help) {
        std::println(
            "Usage: uyawa [options] [file[:line[:col]] ...]\n"
            "  --software       Force SIMD CPU compositor\n"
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

    auto *frame = new MainFrame("Uyawa 1.0.0", cli.m_force_software);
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
