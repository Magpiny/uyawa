// /////////////////////////////////////////////////////////////////////////////
// Name:        src/services/session_service.cpp
// Purpose:     Atomic workspace session JSON serializer & loader
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/services/session_service.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

#include "uyawa/lsp/json_rpc_transport.hpp"
#include "uyawa/platform/fs_atomic.hpp"

namespace uyawa::services {

auto save_workspace_session(const std::filesystem::path &session_file,
                            const WorkspaceSession &session)
    -> std::expected<void, uyawa::core::IoError> {
    using uyawa::lsp::JsonArray;
    using uyawa::lsp::JsonObject;
    using uyawa::lsp::JsonValue;

    JsonObject root;
    root.emplace("workspaceRoot", JsonValue(session.m_workspace_root.generic_string()));
    root.emplace("windowWidth", JsonValue(static_cast<std::int64_t>(session.m_window_width)));
    root.emplace("windowHeight", JsonValue(static_cast<std::int64_t>(session.m_window_height)));
    root.emplace("maximized", JsonValue(session.m_maximized));
    root.emplace("activeTabIndex",
                 JsonValue(static_cast<std::int64_t>(session.m_active_tab_index)));

    JsonArray tabs;
    tabs.reserve(session.m_open_tabs.size());
    for (const auto &t : session.m_open_tabs) {
        if (t.m_file_path.empty()) {
            continue;
        }
        JsonObject tobj;
        tobj.emplace("path", JsonValue(t.m_file_path.generic_string()));
        tobj.emplace("line", JsonValue(static_cast<std::int64_t>(std::max(1U, t.m_line))));
        tobj.emplace("column", JsonValue(static_cast<std::int64_t>(std::max(1U, t.m_column))));
        tabs.emplace_back(std::move(tobj));
    }
    root.emplace("openTabs", JsonValue(std::move(tabs)));

    JsonArray rec_folders;
    for (const auto &f : session.m_recent_folders) {
        if (!f.empty()) {
            rec_folders.emplace_back(f.generic_string());
        }
    }
    root.emplace("recentFolders", JsonValue(std::move(rec_folders)));

    JsonArray rec_files;
    for (const auto &f : session.m_recent_files) {
        if (!f.empty()) {
            rec_files.emplace_back(f.generic_string());
        }
    }
    root.emplace("recentFiles", JsonValue(std::move(rec_files)));

    const std::string json = uyawa::lsp::serialize_json(JsonValue(std::move(root)));
    return uyawa::platform::write_file_atomic(session_file, json);
}

auto load_workspace_session(const std::filesystem::path &session_file)
    -> std::expected<WorkspaceSession, uyawa::core::IoError> {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(session_file, ec) || ec) {
        return std::unexpected(uyawa::core::IoError::FILE_NOT_FOUND);
    }

    std::ifstream ifs(session_file, std::ios::binary);
    if (!ifs) {
        return std::unexpected(uyawa::core::IoError::READ_FAILED);
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    const auto parsed = uyawa::lsp::parse_json(oss.str());
    if (!parsed || !parsed->IsObject()) {
        return std::unexpected(uyawa::core::IoError::READ_FAILED);
    }

    WorkspaceSession out;
    if (const auto ws = parsed->GetString("workspaceRoot"); !ws.empty()) {
        out.m_workspace_root = std::filesystem::path(ws);
    }
    out.m_window_width =
        static_cast<int>(std::clamp<std::int64_t>(parsed->GetInt("windowWidth", 1280), 640, 7680));
    out.m_window_height =
        static_cast<int>(std::clamp<std::int64_t>(parsed->GetInt("windowHeight", 800), 480, 4320));
    if (const auto *max_val = parsed->Find("maximized");
        max_val != nullptr && std::holds_alternative<bool>(max_val->m_value)) {
        out.m_maximized = std::get<bool>(max_val->m_value);
    }
    out.m_active_tab_index =
        static_cast<std::uint32_t>(std::max<std::int64_t>(0, parsed->GetInt("activeTabIndex", 0)));

    if (const auto *tabs_val = parsed->Find("openTabs");
        tabs_val != nullptr && tabs_val->AsArray() != nullptr) {
        for (const auto &el : *tabs_val->AsArray()) {
            const auto p = el.GetString("path");
            if (p.empty()) {
                continue;
            }
            SessionTabState tab;
            tab.m_file_path = std::filesystem::path(p);
            tab.m_line =
                static_cast<std::uint32_t>(std::max<std::int64_t>(1, el.GetInt("line", 1)));
            tab.m_column =
                static_cast<std::uint32_t>(std::max<std::int64_t>(1, el.GetInt("column", 1)));
            out.m_open_tabs.push_back(std::move(tab));
        }
    }
    if (const auto *rf_val = parsed->Find("recentFolders");
        rf_val != nullptr && rf_val->AsArray() != nullptr) {
        for (const auto &el : *rf_val->AsArray()) {
            if (el.IsString() && !el.AsString().empty()) {
                out.m_recent_folders.emplace_back(el.AsString());
            }
        }
    }
    if (const auto *rfile_val = parsed->Find("recentFiles");
        rfile_val != nullptr && rfile_val->AsArray() != nullptr) {
        for (const auto &el : *rfile_val->AsArray()) {
            if (el.IsString() && !el.AsString().empty()) {
                out.m_recent_files.emplace_back(el.AsString());
            }
        }
    }
    return out;
}

}  // namespace uyawa::services
