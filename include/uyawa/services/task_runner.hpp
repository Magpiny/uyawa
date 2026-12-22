// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/services/task_runner.hpp
// Purpose:     Workspace Task & Build Runner discovery (CMake, Cargo, npm, Make)
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace uyawa::services {

enum class TaskSource : std::uint8_t {
    UYAWA_TASKS_JSON,
    CMAKE_PRESETS,
    CMAKE_LISTS,
    CARGO,
    NPM_PACKAGE_JSON,
    MAKEFILE
};

struct WorkspaceTask {
    std::string m_label;
    std::string m_command;
    std::filesystem::path m_cwd;
    TaskSource m_source{TaskSource::CMAKE_LISTS};
};

/// @brief Auto-discovers runnable build/test tasks from `.uyawa/tasks.json`,
///        `CMakePresets.json`, `CMakeLists.txt`, `Cargo.toml`, `package.json`, and `Makefile`.
[[nodiscard]] std::vector<WorkspaceTask> discover_workspace_tasks(
    const std::filesystem::path &workspace_root);

}  // namespace uyawa::services
