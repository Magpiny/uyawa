// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_platform_paths.cpp
// Purpose:     Unit tests for XDG, Portable Mode, and workspace path resolution
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>

#include "uyawa/platform/paths.hpp"

namespace {

namespace fs = std::filesystem;

struct ScopedTempDir {
    fs::path m_path;

    explicit ScopedTempDir(std::string_view suffix)
        : m_path(fs::temp_directory_path() / ("uyawa_test_" + std::string(suffix))) {
        std::error_code ec;
        fs::remove_all(m_path, ec);
        fs::create_directories(m_path);
    }

    ~ScopedTempDir() {
        std::error_code ec;
        fs::remove_all(m_path, ec);
    }

    ScopedTempDir(const ScopedTempDir &) = delete;
    ScopedTempDir &operator=(const ScopedTempDir &) = delete;
    ScopedTempDir(ScopedTempDir &&) = delete;
    ScopedTempDir &operator=(ScopedTempDir &&) = delete;
};

}  // namespace

TEST_CASE("Portable mode activates when uyawa.portable sentinel exists", "[platform][paths]") {
    ScopedTempDir tmp("portable_marker");
    {
        std::ofstream marker(tmp.m_path / "uyawa.portable");
        marker << "portable";
    }

    uyawa::platform::PathEnvironment env;
    env.m_exe_dir = tmp.m_path;
    env.m_home = "/home/ignored";

    const auto resolved = uyawa::platform::resolve_paths_from(env);
    REQUIRE(resolved.has_value());
    CHECK(resolved->m_mode == uyawa::platform::StorageMode::PORTABLE);
    CHECK(resolved->m_config_dir == tmp.m_path / "uyawa_data" / "config");
    CHECK(resolved->m_data_dir == tmp.m_path / "uyawa_data" / "data");
    CHECK(resolved->m_state_dir == tmp.m_path / "uyawa_data" / "state");
    CHECK(resolved->m_cache_dir == tmp.m_path / "uyawa_data" / "cache");
    CHECK(resolved->SettingsFile() == tmp.m_path / "uyawa_data" / "config" / "settings.json");

    const auto created = uyawa::platform::ensure_runtime_directories(*resolved);
    REQUIRE(created.has_value());
    CHECK(fs::is_directory(resolved->ThemesDir()));
    CHECK(fs::is_directory(resolved->GrammarsDir()));
    CHECK(fs::is_directory(resolved->PluginsDir()));
    CHECK(fs::is_directory(resolved->WalDir()));
    CHECK(fs::is_directory(resolved->LogsDir()));
}

#ifndef _WIN32
TEST_CASE("Linux XDG paths respect explicit XDG_* variables and HOME fallbacks",
          "[platform][paths]") {
    uyawa::platform::PathEnvironment env;
    env.m_home = "/home/dev";
    env.m_xdg_config_home = "/custom/cfg";
    env.m_xdg_runtime_dir = "/run/user/1000";

    const auto resolved = uyawa::platform::resolve_paths_from(env);
    REQUIRE(resolved.has_value());
    CHECK(resolved->m_mode == uyawa::platform::StorageMode::STANDARD);
    CHECK(resolved->m_config_dir == fs::path("/custom/cfg/uyawa"));
    CHECK(resolved->m_data_dir == fs::path("/home/dev/.local/share/uyawa"));
    CHECK(resolved->m_state_dir == fs::path("/home/dev/.local/state/uyawa"));
    CHECK(resolved->m_cache_dir == fs::path("/home/dev/.cache/uyawa"));
    CHECK(resolved->m_ipc_endpoint == fs::path("/run/user/1000/uyawa.sock"));
}

TEST_CASE("Linux path resolution returns HOME_NOT_FOUND when HOME is unset", "[platform][paths]") {
    uyawa::platform::PathEnvironment env;
    const auto resolved = uyawa::platform::resolve_paths_from(env);
    REQUIRE_FALSE(resolved.has_value());
    CHECK(resolved.error() == uyawa::platform::PathError::HOME_NOT_FOUND);
}
#endif

TEST_CASE("Workspace config directory appends .uyawa cleanly", "[platform][paths]") {
    const auto ws_dir = uyawa::platform::workspace_config_dir(fs::path("/work/project"));
    CHECK(ws_dir == fs::path("/work/project/.uyawa"));
}
