// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_stage09_git_settings_plugin.cpp
// Purpose:     Tests for Git gutter diff, .git/HEAD, SettingsService, & C-ABI
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "uyawa/plugin/uyawa_plugin_abi.h"
#include "uyawa/services/git_gutter_service.hpp"
#include "uyawa/services/settings_service.hpp"

namespace {

namespace fs = std::filesystem;

struct ScopedTempDir {
    fs::path m_path;

    explicit ScopedTempDir(std::string_view suffix)
        : m_path(fs::temp_directory_path() / ("uyawa_s09_" + std::string(suffix))) {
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

TEST_CASE("Git gutter diff engine computes added, modified, and deleted hunks accurately",
          "[services][git]") {
    using uyawa::services::GutterDiffKind;

    const std::vector<std::string> base{"line1", "line2", "line3", "line4"};
    const std::vector<std::string> curr{"line1", "line2_edited", "line3", "line4", "line5_added"};

    const auto hunks = uyawa::services::compute_line_diff(base, curr);
    REQUIRE(hunks.size() == 2U);
    CHECK(hunks[0].m_kind == GutterDiffKind::MODIFIED);
    CHECK(hunks[1].m_kind == GutterDiffKind::ADDED);

    const auto markers = uyawa::services::project_gutter_markers(hunks, 5U);
    REQUIRE(markers.size() == 5U);
    CHECK(markers[0] == GutterDiffKind::UNCHANGED);
    CHECK(markers[1] == GutterDiffKind::MODIFIED);
    CHECK(markers[2] == GutterDiffKind::UNCHANGED);
    CHECK(markers[3] == GutterDiffKind::UNCHANGED);
    CHECK(markers[4] == GutterDiffKind::ADDED);
}

TEST_CASE("Zero-subprocess .git/HEAD reader resolves branch names and detached commits",
          "[services][git]") {
    ScopedTempDir repo("githead");
    fs::create_directories(repo.m_path / ".git");
    fs::create_directories(repo.m_path / "src" / "nested");

    {
        std::ofstream out(repo.m_path / ".git" / "HEAD");
        out << "ref: refs/heads/feat/uyawa-v1\n";
    }
    const auto branch = uyawa::services::read_git_branch_name(repo.m_path / "src" / "nested");
    REQUIRE(branch.has_value());
    CHECK(*branch == "feat/uyawa-v1");

    {
        std::ofstream out(repo.m_path / ".git" / "HEAD");
        out << "a1b2c3d4e5f60718293a4b5c6d7e8f9012345678\n";
    }
    const auto detached = uyawa::services::read_git_branch_name(repo.m_path);
    REQUIRE(detached.has_value());
    CHECK(*detached == "a1b2c3d");
}

TEST_CASE("SettingsService merges Default -> Global -> Project layers and saves atomically",
          "[services][settings]") {
    ScopedTempDir dir("settings");
    const fs::path global_file = dir.m_path / "global_settings.json";
    const fs::path project_file = dir.m_path / "project_settings.json";
    const fs::path saved_file = dir.m_path / "saved_settings.json";

    {
        std::ofstream out(global_file);
        out << R"({"theme":"Ziwa","polarity":"light","font_size":16,"tab_width":2})";
    }
    {
        std::ofstream out(project_file);
        out << R"({"tab_width":4,"autosave":"on_focus_loss","renderer":"cpu"})";
    }

    uyawa::services::SettingsService svc;
    int notifications = 0;
    svc.Subscribe([&](const uyawa::services::EditorSettings &) { ++notifications; });

    REQUIRE(svc.LoadLayered(global_file, project_file).has_value());
    CHECK(notifications == 1);
    CHECK(svc.Current().m_theme_id == uyawa::theme::ThemeId::ZIWA);
    CHECK(svc.Current().m_polarity == uyawa::theme::Polarity::LIGHT);
    CHECK(svc.Current().m_font_size == 16U);
    CHECK(svc.Current().m_tab_width == 4U);  // Project overrides Global!
    CHECK(svc.Current().m_autosave_mode == uyawa::core::AutosaveMode::ON_FOCUS_LOSS);
    CHECK(svc.Current().m_renderer_pref == uyawa::render::RendererPreference::FORCE_SOFTWARE);

    REQUIRE(svc.SaveToFile(saved_file).has_value());

    uyawa::services::SettingsService reloaded;
    REQUIRE(reloaded.LoadLayered(saved_file).has_value());
    CHECK(reloaded.Current().m_theme_id == uyawa::theme::ThemeId::ZIWA);
    CHECK(reloaded.Current().m_font_size == 16U);
    CHECK(reloaded.Current().m_tab_width == 4U);
}

TEST_CASE("Frozen C-ABI plugin header exposes stable v1 contract", "[plugin][abi]") {
    UyawaPluginDescriptor desc{};
    desc.abi_version = UYAWA_PLUGIN_ABI_VERSION;
    desc.capabilities = UYAWA_CAP_READ_BUFFER | UYAWA_CAP_REGISTER_COMMAND;
    desc.plugin_id = "dev.magpiny.sample";
    desc.display_name = "Sample Plugin";
    desc.semver = "1.0.0";

    CHECK(desc.abi_version == 1U);
    CHECK((desc.capabilities & UYAWA_CAP_READ_BUFFER) != 0U);
}

TEST_CASE("Git porcelain parser summarizes branch, dirty counts, and ahead/behind",
          "[git][status]") {
    const auto clean = uyawa::services::parse_git_status_porcelain("## main...origin/main\n");
    CHECK(clean.m_is_repo);
    CHECK(clean.m_branch == "main");
    CHECK(clean.IsClean());
    CHECK(clean.m_ahead == 0U);
    CHECK(clean.m_behind == 0U);

    const auto dirty = uyawa::services::parse_git_status_porcelain(
        "## feature/ui...origin/feature/ui [ahead 3, behind 1]\n"
        " M src/ui/status_bar.cpp\n"
        "MM include/uyawa/ui/status_bar.hpp\n"
        "A  src/new_file.cpp\n"
        "?? scratch.txt\n"
        " D old_file.cpp\n"
        "!! ignored.log\n");
    CHECK(dirty.m_is_repo);
    CHECK(dirty.m_branch == "feature/ui");
    CHECK_FALSE(dirty.IsClean());
    CHECK(dirty.m_modified == 2U);
    CHECK(dirty.m_added == 2U);
    CHECK(dirty.m_deleted == 1U);
    CHECK(dirty.m_ahead == 3U);
    CHECK(dirty.m_behind == 1U);
}
