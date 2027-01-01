// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/plugin/plugin_host.hpp
// Purpose:     Stage 1.3 Capability-enforced PluginHost & Extension Manager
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
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "uyawa/plugin/uyawa_plugin_abi.h"

namespace uyawa::plugin {

enum class PluginError : std::uint8_t {
    LIBRARY_NOT_FOUND,
    SYMBOL_NOT_FOUND,
    ABI_MISMATCH,
    CAPABILITY_DENIED,
    INIT_FAILED,
    ALREADY_LOADED,
    NOT_FOUND,
    INVALID_MANIFEST
};

enum class PluginKind : std::uint8_t { NATIVE_C_ABI, WASM_WASI, DECLARATIVE_PACK };

struct PluginManifest {
    std::string m_id;
    std::string m_display_name;
    std::string m_semver;
    std::string m_description;
    PluginKind m_kind{PluginKind::DECLARATIVE_PACK};
    std::uint32_t m_capabilities{UYAWA_CAP_NONE};
    std::uint32_t m_memory_limit_mb{32U};
    std::filesystem::path m_entry_path;
    bool m_loaded{false};
};

struct PluginCommand {
    std::string m_command_id;
    std::string m_owner_plugin_id;
    void *m_user_data{nullptr};
    void (*m_callback)(void *){nullptr};
};

struct PluginLogEntry {
    std::uint8_t m_level{0};
    std::string m_message;
};

struct FailedPluginLoad {
    std::string m_id;
    std::string m_display_name;
    std::filesystem::path m_entry_path;
    std::string m_reason;
};

/// @brief Capability-enforced plugin host supporting C99 native ABI & declarative extensions.
class PluginHost {
   public:
    PluginHost() = default;
    ~PluginHost();

    PluginHost(const PluginHost &) = delete;
    PluginHost &operator=(const PluginHost &) = delete;
    PluginHost(PluginHost &&) = delete;
    PluginHost &operator=(PluginHost &&) = delete;

    /// @brief Scans `plugins_dir` for `<plugin>/plugin.json` manifests (missing dir is OK).
    [[nodiscard]] std::vector<PluginManifest> DiscoverManifests(
        const std::filesystem::path &plugins_dir) const;

    /// @brief Dynamically loads and initializes a native C-ABI plugin (.so/.dll) with capability
    /// checks.
    [[nodiscard]] auto LoadNativePlugin(
        const std::filesystem::path &lib_path,
        std::uint32_t allowed_capabilities = UYAWA_CAP_READ_BUFFER | UYAWA_CAP_REGISTER_COMMAND |
                                             UYAWA_CAP_DIAGNOSTICS | UYAWA_CAP_STATUS_WIDGET)
        -> std::expected<PluginManifest, PluginError>;

    /// @brief Unloads a previously loaded native plugin and removes its registered commands.
    [[nodiscard]] auto UnloadPlugin(std::string_view plugin_id) -> std::expected<void, PluginError>;

    /// @brief Invokes a command registered by a loaded plugin.
    [[nodiscard]] auto InvokeCommand(std::string_view command_id) const
        -> std::expected<void, PluginError>;

    void UnloadAll();

    [[nodiscard]] const std::vector<PluginManifest> &LoadedPlugins() const noexcept {
        return m_loaded_manifests;
    }
    [[nodiscard]] const std::vector<PluginCommand> &RegisteredCommands() const noexcept {
        return m_commands;
    }
    [[nodiscard]] const std::vector<PluginLogEntry> &Logs() const noexcept { return m_logs; }
    [[nodiscard]] const std::vector<FailedPluginLoad> &FailedLoads() const noexcept {
        return m_failed_loads;
    }
    void ClearFailedLoad(const std::filesystem::path &entry_path);

   private:
    struct LoadedNativeHandle {
        std::string m_plugin_id;
        void *m_lib_handle{nullptr};
        UyawaPluginShutdownFn m_shutdown_fn{nullptr};
    };

    static void HostLogBridge(uint8_t level, const char *utf8_msg, size_t len);
    static int HostRegisterCommandBridge(const char *command_id, void *user_data,
                                         void (*callback)(void *user_data));

    std::vector<PluginManifest> m_loaded_manifests;
    std::vector<LoadedNativeHandle> m_native_handles;
    std::vector<PluginCommand> m_commands;
    std::vector<PluginLogEntry> m_logs;
    std::vector<FailedPluginLoad> m_failed_loads;
    std::string m_loading_plugin_id;

    static thread_local PluginHost *s_active_host;
};

}  // namespace uyawa::plugin
