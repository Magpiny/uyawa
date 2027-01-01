// /////////////////////////////////////////////////////////////////////////////
// Name:        src/plugin/plugin_host.cpp
// Purpose:     Stage 1.3 Capability-enforced PluginHost & Extension Manager
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/plugin/plugin_host.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <sstream>

#include "uyawa/lsp/json_rpc_transport.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace uyawa::plugin {

namespace {

namespace fs = std::filesystem;

void close_plugin_lib(void *handle) noexcept {
    if (handle == nullptr) {
        return;
    }
#ifdef _WIN32
    FreeLibrary(static_cast<HMODULE>(handle));
#else
    dlclose(handle);
#endif
}

[[nodiscard]] std::string read_file_text(const fs::path &p) {
    std::ifstream ifs(p);
    if (!ifs) {
        return {};
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

[[nodiscard]] fs::path resolve_native_entry_path(const fs::path &plugin_dir,
                                                 std::string_view entry_rel) {
    const fs::path direct = plugin_dir / fs::path(entry_rel);
    std::error_code ec;
    if (fs::is_regular_file(direct, ec) && !ec) {
        return direct;
    }

    // Cross-platform shared library name fallback so a single plugin.json works
    // on Linux (.so), Windows (.dll without lib prefix), and macOS (.dylib).
    std::string fname = direct.filename().string();
    for (const std::string_view ext : {".so", ".dll", ".dylib"}) {
        if (fname.size() > ext.size() && fname.ends_with(ext)) {
            fname.erase(fname.size() - ext.size());
            break;
        }
    }
    if (fname.size() > 3U && fname.starts_with("lib")) {
        fname.erase(0, 3U);
    }

    const fs::path base_dir = direct.parent_path();
#ifdef _WIN32
    const std::string candidates[] = {fname + ".dll", "lib" + fname + ".dll"};
#elif defined(__APPLE__)
    const std::string candidates[] = {"lib" + fname + ".dylib", fname + ".dylib"};
#else
    const std::string candidates[] = {"lib" + fname + ".so", fname + ".so"};
#endif
    for (const auto &cand : candidates) {
        const fs::path p = base_dir / cand;
        ec.clear();
        if (fs::is_regular_file(p, ec) && !ec) {
            return p;
        }
    }
    return direct;
}

}  // namespace

thread_local PluginHost *PluginHost::s_active_host = nullptr;

PluginHost::~PluginHost() {
    UnloadAll();
}

void PluginHost::HostLogBridge(uint8_t level, const char *utf8_msg, size_t len) {
    if (s_active_host == nullptr || utf8_msg == nullptr) {
        return;
    }
    if (s_active_host->m_logs.size() >= 256U) {
        s_active_host->m_logs.erase(s_active_host->m_logs.begin());
    }
    s_active_host->m_logs.push_back(PluginLogEntry{
        .m_level = level,
        .m_message = std::string(utf8_msg, len),
    });
}

int PluginHost::HostRegisterCommandBridge(const char *command_id, void *user_data,
                                          void (*callback)(void *user_data)) {
    if (s_active_host == nullptr || command_id == nullptr || callback == nullptr) {
        return -1;
    }
    s_active_host->m_commands.push_back(PluginCommand{
        .m_command_id = std::string(command_id),
        .m_owner_plugin_id = s_active_host->m_loading_plugin_id,
        .m_user_data = user_data,
        .m_callback = callback,
    });
    return 0;
}

std::vector<PluginManifest> PluginHost::DiscoverManifests(const fs::path &plugins_dir) const {
    std::vector<PluginManifest> out;
    std::error_code ec;
    if (plugins_dir.empty() || !fs::is_directory(plugins_dir, ec) || ec) {
        return out;
    }

    for (const auto &entry : fs::directory_iterator(plugins_dir, ec)) {
        if (ec) {
            break;
        }
        std::error_code sub_ec;
        if (!entry.is_directory(sub_ec) || sub_ec) {
            continue;
        }
        const fs::path manifest_path = entry.path() / "plugin.json";
        if (!fs::is_regular_file(manifest_path, sub_ec) || sub_ec) {
            continue;
        }

        auto parsed = uyawa::lsp::parse_json(read_file_text(manifest_path));
        if (!parsed) {
            continue;
        }
        const auto id = parsed->GetString("id");
        auto name = parsed->GetString("name");
        if (name.empty()) {
            name = parsed->GetString("display_name");
        }
        auto ver = parsed->GetString("version");
        if (ver.empty()) {
            ver = parsed->GetString("semver");
        }
        if (id.empty() || name.empty()) {
            continue;
        }

        PluginManifest m;
        m.m_id = std::string(id);
        m.m_display_name = std::string(name);
        m.m_semver = ver.empty() ? "0.1.0" : std::string(ver);
        m.m_description = std::string(parsed->GetString("description"));

        const auto kind_str = parsed->GetString("kind");
        if (kind_str == "native" || kind_str == "native_c_abi") {
            m.m_kind = PluginKind::NATIVE_C_ABI;
        } else if (kind_str == "wasm" || kind_str == "wasm_wasi") {
            m.m_kind = PluginKind::WASM_WASI;
        } else {
            m.m_kind = PluginKind::DECLARATIVE_PACK;
        }

        if (const auto entry_rel = parsed->GetString("entry"); !entry_rel.empty()) {
            m.m_entry_path = resolve_native_entry_path(entry.path(), entry_rel);
        }
        if (const auto mem = parsed->GetInt("memory_limit_mb"); mem > 0 && mem <= 256) {
            m.m_memory_limit_mb = static_cast<std::uint32_t>(mem);
        }

        m.m_loaded = std::ranges::any_of(
            m_loaded_manifests, [&](const PluginManifest &lm) { return lm.m_id == m.m_id; });
        out.push_back(std::move(m));
    }
    return out;
}

auto PluginHost::LoadNativePlugin(const fs::path &lib_path, std::uint32_t allowed_capabilities)
    -> std::expected<PluginManifest, PluginError> {
    auto record_failure = [&](const std::string &reason) {
        std::erase_if(m_failed_loads,
                      [&](const FailedPluginLoad &f) { return f.m_entry_path == lib_path; });
        const std::string stem = lib_path.stem().string();
        m_failed_loads.push_back(FailedPluginLoad{
            .m_id = stem,
            .m_display_name = stem,
            .m_entry_path = lib_path,
            .m_reason = reason,
        });
        if (m_logs.size() >= 256U) {
            m_logs.erase(m_logs.begin());
        }
        m_logs.push_back(PluginLogEntry{2U, "[failed] " + stem + ": " + reason});
    };

    void *handle = nullptr;
    void *raw_init = nullptr;
    void *raw_shutdown = nullptr;

#ifdef _WIN32
    HMODULE mod = LoadLibraryW(lib_path.c_str());
    if (mod == nullptr) {
        record_failure("Could not load DLL (Win32 error " + std::to_string(GetLastError()) + ")");
        return std::unexpected(PluginError::LIBRARY_NOT_FOUND);
    }
    handle = static_cast<void *>(mod);
    raw_init = reinterpret_cast<void *>(GetProcAddress(mod, "uyawa_plugin_init"));
    raw_shutdown = reinterpret_cast<void *>(GetProcAddress(mod, "uyawa_plugin_shutdown"));
#else
    handle = dlopen(lib_path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (handle == nullptr) {
        const char *err = dlerror();
        record_failure(err != nullptr ? std::string(err) : "Could not open shared library");
        return std::unexpected(PluginError::LIBRARY_NOT_FOUND);
    }
    raw_init = dlsym(handle, "uyawa_plugin_init");
    raw_shutdown = dlsym(handle, "uyawa_plugin_shutdown");
#endif

    if (raw_init == nullptr) {
        close_plugin_lib(handle);
        record_failure("Missing required entry symbol 'uyawa_plugin_init'");
        return std::unexpected(PluginError::SYMBOL_NOT_FOUND);
    }

    UyawaPluginInitFn init_fn = nullptr;
    UyawaPluginShutdownFn shutdown_fn = nullptr;
    std::memcpy(&init_fn, &raw_init, sizeof(UyawaPluginInitFn));
    if (raw_shutdown != nullptr) {
        std::memcpy(&shutdown_fn, &raw_shutdown, sizeof(UyawaPluginShutdownFn));
    }

    static constexpr UyawaHostApi kHostApi{
        .abi_version = UYAWA_PLUGIN_ABI_VERSION,
        .log_message = &PluginHost::HostLogBridge,
        .register_command = &PluginHost::HostRegisterCommandBridge,
    };

    UyawaPluginDescriptor desc{};
    const std::size_t cmd_mark = m_commands.size();
    m_loading_plugin_id = lib_path.stem().string();
    s_active_host = this;
    const int rc = init_fn(&kHostApi, &desc);
    s_active_host = nullptr;

    if (rc != 0) {
        m_commands.resize(cmd_mark);
        close_plugin_lib(handle);
        record_failure("Plugin init returned error code " + std::to_string(rc));
        return std::unexpected(PluginError::INIT_FAILED);
    }

    if (desc.abi_version != UYAWA_PLUGIN_ABI_VERSION || desc.plugin_id == nullptr ||
        desc.display_name == nullptr) {
        m_commands.resize(cmd_mark);
        if (shutdown_fn != nullptr) {
            shutdown_fn();
        }
        close_plugin_lib(handle);
        record_failure("Incompatible plugin ABI version (" + std::to_string(desc.abi_version) +
                       ", expected " + std::to_string(UYAWA_PLUGIN_ABI_VERSION) + ")");
        return std::unexpected(PluginError::ABI_MISMATCH);
    }

    if ((desc.capabilities & ~allowed_capabilities) != 0U) {
        m_commands.resize(cmd_mark);
        if (shutdown_fn != nullptr) {
            shutdown_fn();
        }
        close_plugin_lib(handle);
        record_failure("Plugin requested capabilities not permitted by host policy");
        return std::unexpected(PluginError::CAPABILITY_DENIED);
    }

    const std::string pid(desc.plugin_id);
    if (std::ranges::any_of(m_loaded_manifests,
                            [&](const PluginManifest &m) { return m.m_id == pid; })) {
        m_commands.resize(cmd_mark);
        if (shutdown_fn != nullptr) {
            shutdown_fn();
        }
        close_plugin_lib(handle);
        return std::unexpected(PluginError::ALREADY_LOADED);
    }

    for (std::size_t i = cmd_mark; i < m_commands.size(); ++i) {
        m_commands[i].m_owner_plugin_id = pid;
    }

    PluginManifest manifest;
    manifest.m_id = pid;
    manifest.m_display_name = std::string(desc.display_name);
    manifest.m_semver = desc.semver != nullptr ? std::string(desc.semver) : "0.1.0";
    manifest.m_kind = PluginKind::NATIVE_C_ABI;
    manifest.m_capabilities = desc.capabilities;
    manifest.m_entry_path = lib_path;
    manifest.m_loaded = true;

    // Enrich description from sibling plugin.json when present.
    std::error_code jec;
    const fs::path sibling_manifest = lib_path.parent_path() / "plugin.json";
    if (fs::is_regular_file(sibling_manifest, jec) && !jec) {
        if (auto parsed = uyawa::lsp::parse_json(read_file_text(sibling_manifest)); parsed) {
            manifest.m_description = std::string(parsed->GetString("description"));
        }
    }

    ClearFailedLoad(lib_path);
    m_native_handles.push_back(LoadedNativeHandle{pid, handle, shutdown_fn});
    m_loaded_manifests.push_back(manifest);
    return manifest;
}

void PluginHost::ClearFailedLoad(const fs::path &entry_path) {
    std::erase_if(m_failed_loads,
                  [&](const FailedPluginLoad &f) { return f.m_entry_path == entry_path; });
}

auto PluginHost::UnloadPlugin(std::string_view plugin_id) -> std::expected<void, PluginError> {
    const auto it = std::ranges::find_if(
        m_native_handles, [&](const LoadedNativeHandle &h) { return h.m_plugin_id == plugin_id; });
    if (it == m_native_handles.end()) {
        return std::unexpected(PluginError::NOT_FOUND);
    }

    if (it->m_shutdown_fn != nullptr) {
        PluginHost *prev = s_active_host;
        s_active_host = this;
        it->m_shutdown_fn();
        s_active_host = prev;
    }
    close_plugin_lib(it->m_lib_handle);
    m_native_handles.erase(it);

    std::erase_if(m_loaded_manifests, [&](const PluginManifest &m) { return m.m_id == plugin_id; });
    std::erase_if(m_commands,
                  [&](const PluginCommand &c) { return c.m_owner_plugin_id == plugin_id; });
    return {};
}

auto PluginHost::InvokeCommand(std::string_view command_id) const
    -> std::expected<void, PluginError> {
    const auto it = std::ranges::find_if(
        m_commands, [&](const PluginCommand &c) { return c.m_command_id == command_id; });
    if (it == m_commands.end() || it->m_callback == nullptr) {
        return std::unexpected(PluginError::NOT_FOUND);
    }
    PluginHost *prev = s_active_host;
    s_active_host = const_cast<PluginHost *>(this);
    it->m_callback(it->m_user_data);
    s_active_host = prev;
    return {};
}

void PluginHost::UnloadAll() {
    while (!m_native_handles.empty()) {
        auto h = m_native_handles.back();
        m_native_handles.pop_back();
        if (h.m_shutdown_fn != nullptr) {
            PluginHost *prev = s_active_host;
            s_active_host = this;
            h.m_shutdown_fn();
            s_active_host = prev;
        }
        close_plugin_lib(h.m_lib_handle);
    }
    m_loaded_manifests.clear();
    m_commands.clear();
}

}  // namespace uyawa::plugin
