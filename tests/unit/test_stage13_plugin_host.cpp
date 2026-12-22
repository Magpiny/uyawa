// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_stage13_plugin_host.cpp
// Purpose:     Stage 1.3 unit tests for PluginHost C-ABI loading & capabilities
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>

#include "uyawa/plugin/plugin_host.hpp"

using namespace uyawa::plugin;

TEST_CASE("PluginHost discovers declarative plugin.json manifests", "[stage13][plugin]") {
    namespace fs = std::filesystem;
    const fs::path tmp = fs::temp_directory_path() / "uyawa_stage13_plugins_test";
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp / "demo_wasm", ec);

    {
        std::ofstream(tmp / "demo_wasm" / "plugin.json")
            << R"({"id":"dev.demo.wasm","name":"Demo WASI Linter","version":"0.2.0","kind":"wasm","memory_limit_mb":48})";
    }

    PluginHost host;
    const auto manifests = host.DiscoverManifests(tmp);
    REQUIRE(manifests.size() == 1U);
    CHECK(manifests[0].m_id == "dev.demo.wasm");
    CHECK(manifests[0].m_display_name == "Demo WASI Linter");
    CHECK(manifests[0].m_kind == PluginKind::WASM_WASI);
    CHECK(manifests[0].m_memory_limit_mb == 48U);

    fs::remove_all(tmp, ec);
}

TEST_CASE("PluginHost enforces capabilities, loads native C-ABI plugin, invokes command & unloads",
          "[stage13][plugin]") {
    const std::filesystem::path lib_path(UYAWA_SAMPLE_PLUGIN_PATH);
    REQUIRE(std::filesystem::is_regular_file(lib_path));

    PluginHost host;

    // 1. Capability denial check: sample plugin requests UYAWA_CAP_REGISTER_COMMAND.
    const auto denied = host.LoadNativePlugin(lib_path, UYAWA_CAP_NONE);
    REQUIRE_FALSE(denied.has_value());
    CHECK(denied.error() == PluginError::CAPABILITY_DENIED);
    CHECK(host.LoadedPlugins().empty());

    // 2. Allowed load succeeds and registers its command.
    const auto loaded = host.LoadNativePlugin(lib_path, UYAWA_CAP_REGISTER_COMMAND);
    REQUIRE(loaded.has_value());
    CHECK(loaded->m_id == "dev.magpiny.sample_plugin");
    CHECK(loaded->m_semver == "1.0.0");
    REQUIRE(host.RegisteredCommands().size() == 1U);
    CHECK(host.RegisteredCommands()[0].m_command_id == "sample.hello");

    // 3. Invoke registered command & verify host log capture.
    const auto invoked = host.InvokeCommand("sample.hello");
    REQUIRE(invoked.has_value());
    CHECK(host.Logs().size() >= 1U);

    // 4. Clean unload removes plugin and commands.
    REQUIRE(host.UnloadPlugin("dev.magpiny.sample_plugin").has_value());
    CHECK(host.LoadedPlugins().empty());
    CHECK(host.RegisteredCommands().empty());
}
