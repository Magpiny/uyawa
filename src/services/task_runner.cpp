// /////////////////////////////////////////////////////////////////////////////
// Name:        src/services/task_runner.cpp
// Purpose:     Workspace Task & Build Runner discovery implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/services/task_runner.hpp"

#include <fstream>
#include <sstream>
#include <string_view>

#include "uyawa/lsp/json_rpc_transport.hpp"

namespace uyawa::services {

namespace {

namespace fs = std::filesystem;

[[nodiscard]] std::string read_small_text_file(const fs::path &p) {
    std::ifstream ifs(p);
    if (!ifs) {
        return {};
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

void collect_uyawa_tasks(const fs::path &root, std::vector<WorkspaceTask> &out) {
    const fs::path tasks_file = root / ".uyawa" / "tasks.json";
    std::error_code ec;
    if (!fs::is_regular_file(tasks_file, ec) || ec) {
        return;
    }
    auto parsed = uyawa::lsp::parse_json(read_small_text_file(tasks_file));
    if (!parsed) {
        return;
    }
    const auto *tasks_val = parsed->Find("tasks");
    if (tasks_val == nullptr) {
        return;
    }
    const auto *arr = tasks_val->AsArray();
    if (arr == nullptr) {
        return;
    }
    for (const auto &item : *arr) {
        const auto label = item.GetString("label");
        const auto cmd = item.GetString("command");
        if (!label.empty() && !cmd.empty()) {
            out.push_back(WorkspaceTask{
                .m_label = std::string(label),
                .m_command = std::string(cmd),
                .m_cwd = root,
                .m_source = TaskSource::UYAWA_TASKS_JSON,
            });
        }
    }
}

void collect_cmake_presets(const fs::path &root, std::vector<WorkspaceTask> &out) {
    const fs::path presets_file = root / "CMakePresets.json";
    std::error_code ec;
    if (!fs::is_regular_file(presets_file, ec) || ec) {
        return;
    }
    auto parsed = uyawa::lsp::parse_json(read_small_text_file(presets_file));
    if (!parsed) {
        return;
    }
    if (const auto *bp = parsed->Find("buildPresets"); bp != nullptr) {
        if (const auto *arr = bp->AsArray(); arr != nullptr) {
            for (const auto &item : *arr) {
                if (const auto name = item.GetString("name"); !name.empty()) {
                    out.push_back(WorkspaceTask{
                        .m_label = "CMake Build: " + std::string(name),
                        .m_command = "cmake --build --preset " + std::string(name),
                        .m_cwd = root,
                        .m_source = TaskSource::CMAKE_PRESETS,
                    });
                }
            }
        }
    }
    if (const auto *tp = parsed->Find("testPresets"); tp != nullptr) {
        if (const auto *arr = tp->AsArray(); arr != nullptr) {
            for (const auto &item : *arr) {
                if (const auto name = item.GetString("name"); !name.empty()) {
                    out.push_back(WorkspaceTask{
                        .m_label = "CTest: " + std::string(name),
                        .m_command = "ctest --preset " + std::string(name) + " --output-on-failure",
                        .m_cwd = root,
                        .m_source = TaskSource::CMAKE_PRESETS,
                    });
                }
            }
        }
    }
}

void collect_npm_scripts(const fs::path &root, std::vector<WorkspaceTask> &out) {
    const fs::path pkg_file = root / "package.json";
    std::error_code ec;
    if (!fs::is_regular_file(pkg_file, ec) || ec) {
        return;
    }
    auto parsed = uyawa::lsp::parse_json(read_small_text_file(pkg_file));
    if (!parsed) {
        return;
    }
    if (const auto *scripts = parsed->Find("scripts"); scripts != nullptr) {
        if (const auto *obj = scripts->AsObject(); obj != nullptr) {
            for (const auto &[k, _] : *obj) {
                if (!k.empty()) {
                    out.push_back(WorkspaceTask{
                        .m_label = "npm run " + k,
                        .m_command = "npm run " + k,
                        .m_cwd = root,
                        .m_source = TaskSource::NPM_PACKAGE_JSON,
                    });
                }
            }
        }
    }
}

void collect_makefile_targets(const fs::path &root, std::vector<WorkspaceTask> &out) {
    const fs::path mk = root / "Makefile";
    std::error_code ec;
    if (!fs::is_regular_file(mk, ec) || ec) {
        return;
    }
    std::ifstream ifs(mk);
    std::string line;
    std::size_t added = 0U;
    while (std::getline(ifs, line) && added < 12U) {
        if (line.empty() || line[0] == '\t' || line[0] == '#' || line[0] == '.' || line[0] == ' ') {
            continue;
        }
        const auto colon = line.find(':');
        if (colon == std::string::npos || colon == 0U) {
            continue;
        }
        if (colon + 1U < line.size() && line[colon + 1U] == '=') {
            continue;
        }
        const std::string target = line.substr(0U, colon);
        if (target.find(' ') != std::string::npos || target.find('$') != std::string::npos) {
            continue;
        }
        out.push_back(WorkspaceTask{
            .m_label = "make " + target,
            .m_command = "make " + target,
            .m_cwd = root,
            .m_source = TaskSource::MAKEFILE,
        });
        ++added;
    }
}

}  // namespace

std::vector<WorkspaceTask> discover_workspace_tasks(const std::filesystem::path &workspace_root) {
    std::vector<WorkspaceTask> out;
    if (workspace_root.empty()) {
        return out;
    }

    std::error_code ec;
    collect_uyawa_tasks(workspace_root, out);
    collect_cmake_presets(workspace_root, out);

    if (fs::is_regular_file(workspace_root / "CMakeLists.txt", ec) && !ec) {
        if (out.empty()) {
            out.push_back(WorkspaceTask{
                .m_label = "CMake Configure & Build",
                .m_command = "cmake -B build && cmake --build build",
                .m_cwd = workspace_root,
                .m_source = TaskSource::CMAKE_LISTS,
            });
        }
    }
    ec.clear();

    if (fs::is_regular_file(workspace_root / "Cargo.toml", ec) && !ec) {
        out.push_back(
            WorkspaceTask{"Cargo Build", "cargo build", workspace_root, TaskSource::CARGO});
        out.push_back(WorkspaceTask{"Cargo Test", "cargo test", workspace_root, TaskSource::CARGO});
        out.push_back(WorkspaceTask{"Cargo Run", "cargo run", workspace_root, TaskSource::CARGO});
    }
    ec.clear();

    collect_npm_scripts(workspace_root, out);
    collect_makefile_targets(workspace_root, out);
    return out;
}

}  // namespace uyawa::services
