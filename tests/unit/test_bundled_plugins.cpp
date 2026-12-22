// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_bundled_plugins.cpp
// Purpose:     End-to-end verification of all 5 bundled native C-ABI plugins
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-22
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <string>

#include "uyawa/plugin/plugin_host.hpp"

TEST_CASE("All 5 bundled native plugins discover, load, invoke, and unload cleanly",
          "[plugins][bundled]") {
    namespace fs = std::filesystem;
    const fs::path plugins_dir(UYAWA_BUNDLED_PLUGINS_DIR);
    REQUIRE(fs::is_directory(plugins_dir));

    uyawa::plugin::PluginHost host;
    const auto manifests = host.DiscoverManifests(plugins_dir);
    REQUIRE(manifests.size() == 5U);

    for (const auto &m : manifests) {
        REQUIRE(!m.m_entry_path.empty());
        const auto loaded = host.LoadNativePlugin(m.m_entry_path);
        REQUIRE(loaded.has_value());
    }
    REQUIRE(host.LoadedPlugins().size() == 5U);

    // Invoke every non-external command across all 5 plugins and verify real output logs.
    const auto invoke_and_check = [&](std::string_view cmd, std::string_view expected_substr) {
        const std::size_t before = host.Logs().size();
        const auto res = host.InvokeCommand(cmd);
        REQUIRE(res.has_value());
        REQUIRE(host.Logs().size() > before);
        bool matched = false;
        for (std::size_t i = before; i < host.Logs().size(); ++i) {
            if (host.Logs()[i].m_message.find(expected_substr) != std::string::npos) {
                matched = true;
                break;
            }
        }
        CHECK(matched);
    };

    invoke_and_check("word_stats.report", "[word_stats]");
    invoke_and_check("todo_scanner.scan", "[todo_scanner]");
    invoke_and_check("util.generate_uuid_v4", "[uuid]");
    invoke_and_check("util.iso8601_timestamp", "[timestamp]");
    invoke_and_check("git_summary.status", "[git_summary]");
    invoke_and_check("wakatime.status", "[wakatime]");

    host.UnloadAll();
    CHECK(host.LoadedPlugins().empty());
    CHECK(host.RegisteredCommands().empty());
}
