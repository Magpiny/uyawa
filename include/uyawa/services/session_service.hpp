// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/services/session_service.hpp
// Purpose:     Atomic workspace session persistence & restore (tabs, cursors, geometry)
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

#include "uyawa/core/types.hpp"

namespace uyawa::services {

struct SessionTabState {
    std::filesystem::path m_file_path;
    std::uint32_t m_line{1U};
    std::uint32_t m_column{1U};
};

struct WorkspaceSession {
    std::filesystem::path m_workspace_root;
    int m_window_width{1280};
    int m_window_height{800};
    bool m_maximized{false};
    std::uint32_t m_active_tab_index{0U};
    std::vector<SessionTabState> m_open_tabs;
    std::vector<std::filesystem::path> m_recent_folders;
    std::vector<std::filesystem::path> m_recent_files;
};

/// @brief Atomically saves a WorkspaceSession to disk as JSON.
[[nodiscard]] auto save_workspace_session(const std::filesystem::path &session_file,
                                          const WorkspaceSession &session)
    -> std::expected<void, uyawa::core::IoError>;

/// @brief Loads a previously saved WorkspaceSession from disk (returns error if missing/corrupt).
[[nodiscard]] auto load_workspace_session(const std::filesystem::path &session_file)
    -> std::expected<WorkspaceSession, uyawa::core::IoError>;

}  // namespace uyawa::services
