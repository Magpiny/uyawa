// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/platform/paths.hpp
// Purpose:     Cross-platform XDG, Win32 KnownFolders, and Portable path resolver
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
#include <optional>
#include <string>
#include <string_view>

namespace uyawa::platform {

enum class PathError : std::uint8_t {
    HOME_NOT_FOUND,
    KNOWN_FOLDER_FAILED,
    EXECUTABLE_DIR_UNAVAILABLE,
    DIRECTORY_CREATE_FAILED
};

enum class StorageMode : std::uint8_t { STANDARD, PORTABLE };

/// @brief Abstract environment snapshot enabling deterministic unit testing of path resolution.
struct PathEnvironment {
    std::optional<std::filesystem::path> m_exe_dir;
    std::optional<std::string> m_home;
    std::optional<std::string> m_xdg_config_home;
    std::optional<std::string> m_xdg_data_home;
    std::optional<std::string> m_xdg_state_home;
    std::optional<std::string> m_xdg_cache_home;
    std::optional<std::string> m_xdg_runtime_dir;
};

/// @brief Complete set of resolved OS runtime directories for Uyawa.
/// Invariant: All paths are normalized absolute or portable-rooted paths.
struct RuntimePaths {
    StorageMode m_mode{StorageMode::STANDARD};
    std::filesystem::path m_config_dir;    // settings.json, keymap.json, lsp.json, themes/
    std::filesystem::path m_data_dir;      // grammars/, plugins/, snippets/
    std::filesystem::path m_state_dir;     // sessions/, perspectives.aui, wal/
    std::filesystem::path m_cache_dir;     // logs/, index_cache/, downloads/
    std::filesystem::path m_ipc_endpoint;  // Unix socket path or Win32 named pipe path

    [[nodiscard]] std::filesystem::path SettingsFile() const {
        return m_config_dir / "settings.json";
    }
    [[nodiscard]] std::filesystem::path KeymapFile() const { return m_config_dir / "keymap.json"; }
    [[nodiscard]] std::filesystem::path LspConfigFile() const { return m_config_dir / "lsp.json"; }
    [[nodiscard]] std::filesystem::path ThemesDir() const { return m_config_dir / "themes"; }
    [[nodiscard]] std::filesystem::path GrammarsDir() const { return m_data_dir / "grammars"; }
    [[nodiscard]] std::filesystem::path PluginsDir() const { return m_data_dir / "plugins"; }
    [[nodiscard]] std::filesystem::path SessionsDir() const { return m_state_dir / "sessions"; }
    [[nodiscard]] std::filesystem::path WalDir() const { return m_state_dir / "wal"; }
    [[nodiscard]] std::filesystem::path PerspectivesFile() const {
        return m_state_dir / "perspectives.aui";
    }
    [[nodiscard]] std::filesystem::path LogsDir() const { return m_cache_dir / "logs"; }
};

/// @brief Resolves runtime directories using live host OS environment variables and APIs.
[[nodiscard]] auto resolve_paths() -> std::expected<RuntimePaths, PathError>;

/// @brief Resolves runtime directories from an explicit environment snapshot (testable offline).
[[nodiscard]] auto resolve_paths_from(const PathEnvironment &env)
    -> std::expected<RuntimePaths, PathError>;

/// @brief Returns the workspace-local `.uyawa` override directory for a given project root.
[[nodiscard]] std::filesystem::path workspace_config_dir(
    const std::filesystem::path &workspace_root);

/// @brief Creates all required runtime directories (`config`, `data`, `state`, `cache`, subdirs).
[[nodiscard]] auto ensure_runtime_directories(const RuntimePaths &paths)
    -> std::expected<void, PathError>;

/// @brief Human-readable error label for diagnostics and logs.
[[nodiscard]] constexpr std::string_view path_error_name(PathError err) noexcept {
    switch (err) {
        case PathError::HOME_NOT_FOUND:
            return "HOME_NOT_FOUND";
        case PathError::KNOWN_FOLDER_FAILED:
            return "KNOWN_FOLDER_FAILED";
        case PathError::EXECUTABLE_DIR_UNAVAILABLE:
            return "EXECUTABLE_DIR_UNAVAILABLE";
        case PathError::DIRECTORY_CREATE_FAILED:
            return "DIRECTORY_CREATE_FAILED";
    }
    return "UNKNOWN_PATH_ERROR";
}

}  // namespace uyawa::platform
