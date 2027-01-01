// /////////////////////////////////////////////////////////////////////////////
// Name:        src/platform/cli_args.cpp
// Purpose:     Cross-platform CLI parser implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/platform/cli_args.hpp"

#include <cctype>
#include <charconv>

namespace uyawa::platform {

namespace {

[[nodiscard]] std::optional<std::uint32_t> parse_positive_u32(std::string_view sv) noexcept {
    if (sv.empty()) {
        return std::nullopt;
    }
    std::uint32_t val = 0U;
    const auto res = std::from_chars(sv.data(), sv.data() + sv.size(), val);
    if (res.ec != std::errc{} || res.ptr != sv.data() + sv.size() || val == 0U) {
        return std::nullopt;
    }
    return val;
}

}  // namespace

OpenTarget parse_open_target(std::string_view token) {
    OpenTarget out;
    // Skip Windows drive-letter colon (e.g. "C:\..." or "D:/...").
    const std::size_t min_colon =
        (token.size() >= 2U && std::isalpha(static_cast<unsigned char>(token[0])) != 0 &&
         token[1] == ':')
            ? 2U
            : 0U;

    const std::size_t last_colon = token.rfind(':');
    if (last_colon == std::string_view::npos || last_colon < min_colon) {
        out.m_path = std::filesystem::path(token);
        return out;
    }

    const auto tail_num = parse_positive_u32(token.substr(last_colon + 1U));
    if (!tail_num) {
        out.m_path = std::filesystem::path(token);
        return out;
    }

    const std::string_view prefix = token.substr(0U, last_colon);
    const std::size_t prev_colon = prefix.rfind(':');
    if (prev_colon != std::string_view::npos && prev_colon >= min_colon) {
        if (const auto line_num = parse_positive_u32(prefix.substr(prev_colon + 1U)); line_num) {
            out.m_path = std::filesystem::path(prefix.substr(0U, prev_colon));
            out.m_line = *line_num;
            out.m_col = *tail_num;
            return out;
        }
    }

    out.m_path = std::filesystem::path(prefix);
    out.m_line = *tail_num;
    return out;
}

CliOptions parse_cli_args(std::span<const std::string_view> args) {
    CliOptions opts;
    for (std::size_t i = 0U; i < args.size(); ++i) {
        const std::string_view a = args[i];
        if (a == "--software") {
            opts.m_force_software = true;
        } else if (a == "--safe-mode" || a == "--no-plugins") {
            opts.m_safe_mode = true;
        } else if (a == "--new-window" || a == "-n") {
            opts.m_new_window = true;
        } else if (a == "--wait" || a == "-w") {
            opts.m_wait = true;
        } else if (a == "--version" || a == "-v") {
            opts.m_show_version = true;
        } else if (a == "--help" || a == "-h") {
            opts.m_show_help = true;
        } else if (a == "--diff" && i + 2U < args.size()) {
            opts.m_diff_pair = std::make_pair(std::string(args[i + 1U]), std::string(args[i + 2U]));
            i += 2U;
        } else if (!a.empty() && a.front() != '-') {
            opts.m_targets.push_back(parse_open_target(a));
        }
    }
    return opts;
}

}  // namespace uyawa::platform
