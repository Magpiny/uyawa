// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/services/settings_service.hpp
// Purpose:     Layered JSON SettingsService (Default -> Global -> .uyawa/ project)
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
#include <unordered_map>
#include <vector>

#include "uyawa/core/autosave.hpp"
#include "uyawa/core/types.hpp"
#include "uyawa/render/gpu_probe.hpp"
#include "uyawa/theme/tulivu_theme.hpp"

namespace uyawa::services {

struct EditorSettings {
    uyawa::theme::ThemeId m_theme_id{uyawa::theme::ThemeId::MAWE};
    uyawa::theme::Polarity m_polarity{uyawa::theme::Polarity::DARK};
    std::uint16_t m_font_size{15};
    std::uint8_t m_tab_width{4};
    bool m_insert_spaces{true};
    bool m_enable_ligatures{true};
    bool m_show_git_gutter{true};
    uyawa::core::AutosaveMode m_autosave_mode{uyawa::core::AutosaveMode::AFTER_DELAY};
    std::uint32_t m_autosave_delay_ms{1000};
    uyawa::render::RendererPreference m_renderer_pref{uyawa::render::RendererPreference::AUTO};
    std::string m_language{"en"};
    std::unordered_map<std::string, std::string> m_lsp_custom_paths;
    std::vector<std::string> m_lsp_disabled_servers;
    std::vector<std::string> m_disabled_plugins;
};

using SettingsChangedCallback = std::function<void(const EditorSettings &)>;

/// @brief Manages Default -> Global -> Workspace (.uyawa/settings.json) configuration layers.
class SettingsService {
   public:
    SettingsService() = default;
    ~SettingsService() = default;

    SettingsService(const SettingsService &) = delete;
    SettingsService &operator=(const SettingsService &) = delete;
    SettingsService(SettingsService &&) noexcept = default;
    SettingsService &operator=(SettingsService &&) noexcept = default;

    /// @brief Loads and merges Global and optional Project settings files (missing files are OK).
    [[nodiscard]] auto LoadLayered(const std::filesystem::path &global_settings_file,
                                   const std::filesystem::path &project_settings_file = {})
        -> std::expected<void, uyawa::core::IoError>;

    /// @brief Persists the current settings atomically to `target_file` as clean JSON.
    [[nodiscard]] auto SaveToFile(const std::filesystem::path &target_file) const
        -> std::expected<void, uyawa::core::IoError>;

    [[nodiscard]] const EditorSettings &Current() const noexcept { return m_current; }
    void Update(EditorSettings next);
    void Subscribe(SettingsChangedCallback callback);

   private:
    static void ApplyJsonOverlay(std::string_view json_text, EditorSettings &target);

    EditorSettings m_current;
    std::vector<SettingsChangedCallback> m_observers;
};

}  // namespace uyawa::services
