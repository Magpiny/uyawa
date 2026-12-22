// /////////////////////////////////////////////////////////////////////////////
// Name:        src/platform/paths.cpp
// Purpose:     Cross-platform XDG, Win32 KnownFolders, and Portable path resolver
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/platform/paths.hpp"

#include <cstdlib>
#include <functional>
#include <iomanip>
#include <sstream>
#include <system_error>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <shlobj.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace uyawa::platform {

namespace {

[[nodiscard]] std::optional<std::string> read_env(const char *name) {
#ifdef _WIN32
    char *buffer = nullptr;
    std::size_t len = 0;
    if (_dupenv_s(&buffer, &len, name) != 0 || buffer == nullptr) {
        return std::nullopt;
    }
    std::string value(buffer);
    std::free(buffer);
    if (value.empty()) {
        return std::nullopt;
    }
    return value;
#else
    const char *raw = std::getenv(name);
    if (raw == nullptr || raw[0] == '\0') {
        return std::nullopt;
    }
    return std::string(raw);
#endif
}

[[nodiscard]] std::optional<std::filesystem::path> detect_executable_dir() {
    std::error_code ec;
#ifdef _WIN32
    std::wstring buf(32768, L'\0');
    const DWORD written = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if (written == 0 || written >= buf.size()) {
        return std::nullopt;
    }
    buf.resize(written);
    return std::filesystem::path(buf).parent_path();
#else
    const auto exe_path = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (ec || exe_path.empty()) {
        return std::nullopt;
    }
    return exe_path.parent_path();
#endif
}

[[nodiscard]] std::string portable_scope_hash(const std::filesystem::path &exe_dir) {
    const auto hash_val = std::hash<std::string>{}(exe_dir.generic_string());
    std::ostringstream oss;
    oss << std::hex << std::setw(16) << std::setfill('0') << hash_val;
    return oss.str();
}

[[nodiscard]] bool is_portable_layout(const std::filesystem::path &exe_dir) {
    std::error_code ec;
    const bool has_data_dir = std::filesystem::is_directory(exe_dir / "uyawa_data", ec);
    ec.clear();
    const bool has_marker = std::filesystem::is_regular_file(exe_dir / "uyawa.portable", ec);
    return has_data_dir || has_marker;
}

[[nodiscard]] std::filesystem::path resolve_xdg_subdir(const std::optional<std::string> &xdg_var,
                                                       const std::filesystem::path &home_dir,
                                                       std::string_view fallback_rel) {
    if (xdg_var.has_value() && !xdg_var->empty()) {
        std::filesystem::path candidate(*xdg_var);
        if (candidate.is_absolute()) {
            return candidate / "uyawa";
        }
    }
    return home_dir / fallback_rel / "uyawa";
}

#ifdef _WIN32
[[nodiscard]] auto query_known_folder(REFKNOWNFOLDERID folder_id)
    -> std::expected<std::filesystem::path, PathError> {
    PWSTR raw_path = nullptr;
    const HRESULT hr = SHGetKnownFolderPath(folder_id, KF_FLAG_CREATE, nullptr, &raw_path);
    if (FAILED(hr) || raw_path == nullptr) {
        return std::unexpected(PathError::KNOWN_FOLDER_FAILED);
    }
    std::filesystem::path result(raw_path);
    CoTaskMemFree(raw_path);
    return result;
}
#endif

}  // namespace

auto resolve_paths() -> std::expected<RuntimePaths, PathError> {
    PathEnvironment env;
    env.m_exe_dir = detect_executable_dir();
    env.m_home = read_env("HOME");
    env.m_xdg_config_home = read_env("XDG_CONFIG_HOME");
    env.m_xdg_data_home = read_env("XDG_DATA_HOME");
    env.m_xdg_state_home = read_env("XDG_STATE_HOME");
    env.m_xdg_cache_home = read_env("XDG_CACHE_HOME");
    env.m_xdg_runtime_dir = read_env("XDG_RUNTIME_DIR");
    return resolve_paths_from(env);
}

auto resolve_paths_from(const PathEnvironment &env) -> std::expected<RuntimePaths, PathError> {
    // Portable Mode takes precedence whenever `uyawa_data/` or `uyawa.portable` sits beside exe.
    if (env.m_exe_dir.has_value() && !env.m_exe_dir->empty() &&
        is_portable_layout(*env.m_exe_dir)) {
        const auto root = (*env.m_exe_dir) / "uyawa_data";
        RuntimePaths paths;
        paths.m_mode = StorageMode::PORTABLE;
        paths.m_config_dir = root / "config";
        paths.m_data_dir = root / "data";
        paths.m_state_dir = root / "state";
        paths.m_cache_dir = root / "cache";
#ifdef _WIN32
        paths.m_ipc_endpoint = std::filesystem::path(R"(\\.\pipe\uyawa_portable_)" +
                                                     portable_scope_hash(*env.m_exe_dir));
#else
        paths.m_ipc_endpoint =
            root / "state" / ("uyawa_" + portable_scope_hash(*env.m_exe_dir) + ".sock");
#endif
        return paths;
    }

#ifdef _WIN32
    auto roaming = query_known_folder(FOLDERID_RoamingAppData);
    if (!roaming) {
        return std::unexpected(roaming.error());
    }
    auto local = query_known_folder(FOLDERID_LocalAppData);
    if (!local) {
        return std::unexpected(local.error());
    }
    RuntimePaths paths;
    paths.m_mode = StorageMode::STANDARD;
    paths.m_config_dir = *roaming / "Uyawa";
    paths.m_data_dir = *local / "Uyawa" / "Data";
    paths.m_state_dir = *local / "Uyawa" / "State";
    paths.m_cache_dir = *local / "Uyawa" / "Cache";
    paths.m_ipc_endpoint = std::filesystem::path(R"(\\.\pipe\uyawa_default)");
    return paths;
#else
    if (!env.m_home.has_value() || env.m_home->empty()) {
        return std::unexpected(PathError::HOME_NOT_FOUND);
    }
    const std::filesystem::path home_dir(*env.m_home);
    RuntimePaths paths;
    paths.m_mode = StorageMode::STANDARD;
    paths.m_config_dir = resolve_xdg_subdir(env.m_xdg_config_home, home_dir, ".config");
    paths.m_data_dir = resolve_xdg_subdir(env.m_xdg_data_home, home_dir, ".local/share");
    paths.m_state_dir = resolve_xdg_subdir(env.m_xdg_state_home, home_dir, ".local/state");
    paths.m_cache_dir = resolve_xdg_subdir(env.m_xdg_cache_home, home_dir, ".cache");

    if (env.m_xdg_runtime_dir.has_value() && !env.m_xdg_runtime_dir->empty()) {
        paths.m_ipc_endpoint = std::filesystem::path(*env.m_xdg_runtime_dir) / "uyawa.sock";
    } else {
        paths.m_ipc_endpoint = paths.m_state_dir / "uyawa.sock";
    }
    return paths;
#endif
}

std::filesystem::path workspace_config_dir(const std::filesystem::path &workspace_root) {
    return workspace_root / ".uyawa";
}

auto ensure_runtime_directories(const RuntimePaths &paths) -> std::expected<void, PathError> {
    const std::filesystem::path required_dirs[] = {
        paths.m_config_dir, paths.ThemesDir(), paths.m_data_dir,    paths.GrammarsDir(),
        paths.PluginsDir(), paths.m_state_dir, paths.SessionsDir(), paths.WalDir(),
        paths.m_cache_dir,  paths.LogsDir()};

    std::error_code ec;
    for (const auto &dir : required_dirs) {
        std::filesystem::create_directories(dir, ec);
        if (ec) {
            return std::unexpected(PathError::DIRECTORY_CREATE_FAILED);
        }
    }
    return {};
}

}  // namespace uyawa::platform
