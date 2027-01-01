// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/platform/cli_args.hpp
// Purpose:     Cross-platform CLI parser (file:line:col, --software, --diff)
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace uyawa::platform {

struct OpenTarget {
    std::filesystem::path m_path;
    std::optional<std::uint32_t> m_line;  // 1-based
    std::optional<std::uint32_t> m_col;   // 1-based
};

struct CliOptions {
    bool m_force_software{false};
    bool m_safe_mode{false};
    bool m_new_window{false};
    bool m_wait{false};
    bool m_show_version{false};
    bool m_show_help{false};
    std::optional<std::pair<std::string, std::string>> m_diff_pair;
    std::vector<OpenTarget> m_targets;
};

/// @brief Parses a single target token (`path`, `path:line`, or `path:line:col`),
/// preserving Windows drive letters like `C:\src\main.cpp:42:10`.
[[nodiscard]] OpenTarget parse_open_target(std::string_view token);

/// @brief Parses CLI arguments (excluding argv[0]).
[[nodiscard]] CliOptions parse_cli_args(std::span<const std::string_view> args);

}  // namespace uyawa::platform
