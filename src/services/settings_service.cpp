// /////////////////////////////////////////////////////////////////////////////
// Name:        src/services/settings_service.cpp
// Purpose:     Layered JSON SettingsService implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/services/settings_service.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

#include "uyawa/lsp/json_rpc_transport.hpp"
#include "uyawa/platform/fs_atomic.hpp"

namespace uyawa::services {

namespace {

[[nodiscard]] std::string_view theme_id_to_str(uyawa::theme::ThemeId id) noexcept {
    switch (id) {
        case uyawa::theme::ThemeId::MAWE:
            return "Mawe";
        case uyawa::theme::ThemeId::ZIWA:
            return "Ziwa";
        case uyawa::theme::ThemeId::UDONGO:
            return "Udongo";
        case uyawa::theme::ThemeId::MSITU:
            return "Msitu";
        case uyawa::theme::ThemeId::JIONI:
            return "Jioni";
    }
    return "Mawe";
}

[[nodiscard]] uyawa::theme::ThemeId str_to_theme_id(std::string_view s) noexcept {
    if (s == "Ziwa")
        return uyawa::theme::ThemeId::ZIWA;
    if (s == "Udongo")
        return uyawa::theme::ThemeId::UDONGO;
    if (s == "Msitu")
        return uyawa::theme::ThemeId::MSITU;
    if (s == "Jioni")
        return uyawa::theme::ThemeId::JIONI;
    return uyawa::theme::ThemeId::MAWE;
}

[[nodiscard]] std::string_view autosave_to_str(uyawa::core::AutosaveMode mode) noexcept {
    switch (mode) {
        case uyawa::core::AutosaveMode::OFF:
            return "off";
        case uyawa::core::AutosaveMode::AFTER_DELAY:
            return "after_delay";
        case uyawa::core::AutosaveMode::ON_FOCUS_LOSS:
            return "on_focus_loss";
    }
    return "after_delay";
}

[[nodiscard]] std::string_view renderer_pref_to_str(uyawa::render::RendererPreference p) noexcept {
    switch (p) {
        case uyawa::render::RendererPreference::AUTO:
            return "auto";
        case uyawa::render::RendererPreference::FORCE_GPU:
            return "gpu";
        case uyawa::render::RendererPreference::FORCE_SOFTWARE:
            return "cpu";
    }
    return "auto";
}

}  // namespace

void SettingsService::ApplyJsonOverlay(std::string_view json_text, EditorSettings &target) {
    const auto parsed = uyawa::lsp::parse_json(json_text);
    if (!parsed || !parsed->IsObject()) {
        return;
    }

    if (const auto *v = parsed->Find("theme"); v != nullptr && v->IsString()) {
        target.m_theme_id = str_to_theme_id(v->AsString());
    }
    if (const auto *v = parsed->Find("polarity"); v != nullptr && v->IsString()) {
        target.m_polarity = (v->AsString() == "light") ? uyawa::theme::Polarity::LIGHT
                                                       : uyawa::theme::Polarity::DARK;
    }
    if (const auto *v = parsed->Find("font_size"); v != nullptr && v->IsInt()) {
        target.m_font_size =
            static_cast<std::uint16_t>(std::clamp<std::int64_t>(v->AsInt(), 8, 72));
    }
    if (const auto *v = parsed->Find("tab_width"); v != nullptr && v->IsInt()) {
        target.m_tab_width = static_cast<std::uint8_t>(std::clamp<std::int64_t>(v->AsInt(), 1, 16));
    }
    if (const auto *v = parsed->Find("insert_spaces"); v != nullptr && v->IsBool()) {
        target.m_insert_spaces = std::get<bool>(v->m_value);
    }
    if (const auto *v = parsed->Find("enable_ligatures"); v != nullptr && v->IsBool()) {
        target.m_enable_ligatures = std::get<bool>(v->m_value);
    }
    if (const auto *v = parsed->Find("show_git_gutter"); v != nullptr && v->IsBool()) {
        target.m_show_git_gutter = std::get<bool>(v->m_value);
    }
    if (const auto *v = parsed->Find("autosave"); v != nullptr && v->IsString()) {
        const auto s = v->AsString();
        if (s == "off") {
            target.m_autosave_mode = uyawa::core::AutosaveMode::OFF;
        } else if (s == "on_focus_loss") {
            target.m_autosave_mode = uyawa::core::AutosaveMode::ON_FOCUS_LOSS;
        } else {
            target.m_autosave_mode = uyawa::core::AutosaveMode::AFTER_DELAY;
        }
    }
    if (const auto *v = parsed->Find("autosave_delay_ms"); v != nullptr && v->IsInt()) {
        target.m_autosave_delay_ms =
            static_cast<std::uint32_t>(std::clamp<std::int64_t>(v->AsInt(), 100, 60000));
    }
    if (const auto *v = parsed->Find("renderer"); v != nullptr && v->IsString()) {
        const auto s = v->AsString();
        if (s == "cpu") {
            target.m_renderer_pref = uyawa::render::RendererPreference::FORCE_SOFTWARE;
        } else if (s == "gpu") {
            target.m_renderer_pref = uyawa::render::RendererPreference::FORCE_GPU;
        } else {
            target.m_renderer_pref = uyawa::render::RendererPreference::AUTO;
        }
    }
    if (const auto *v = parsed->Find("language"); v != nullptr && v->IsString()) {
        if (!v->AsString().empty()) {
            target.m_language = std::string(v->AsString());
        }
    }
    if (const auto *v = parsed->Find("lsp_custom_paths"); v != nullptr && v->IsObject()) {
        if (const auto *obj = v->AsObject(); obj != nullptr) {
            for (const auto &[k, val] : *obj) {
                if (val.IsString() && !val.AsString().empty()) {
                    target.m_lsp_custom_paths[k] = std::string(val.AsString());
                }
            }
        }
    }
    if (const auto *v = parsed->Find("lsp_disabled_servers"); v != nullptr && v->IsArray()) {
        if (const auto *arr = v->AsArray(); arr != nullptr) {
            target.m_lsp_disabled_servers.clear();
            for (const auto &el : *arr) {
                if (el.IsString() && !el.AsString().empty()) {
                    target.m_lsp_disabled_servers.emplace_back(el.AsString());
                }
            }
        }
    }
    if (const auto *v = parsed->Find("disabled_plugins"); v != nullptr && v->IsArray()) {
        if (const auto *arr = v->AsArray(); arr != nullptr) {
            target.m_disabled_plugins.clear();
            for (const auto &el : *arr) {
                if (el.IsString() && !el.AsString().empty()) {
                    target.m_disabled_plugins.emplace_back(el.AsString());
                }
            }
        }
    }
}

auto SettingsService::LoadLayered(const std::filesystem::path &global_settings_file,
                                  const std::filesystem::path &project_settings_file)
    -> std::expected<void, uyawa::core::IoError> {
    EditorSettings merged;
    auto read_layer = [&](const std::filesystem::path &p) {
        if (p.empty()) {
            return;
        }
        std::ifstream in(p);
        if (!in.is_open()) {
            return;
        }
        std::ostringstream oss;
        oss << in.rdbuf();
        ApplyJsonOverlay(oss.str(), merged);
    };

    read_layer(global_settings_file);
    read_layer(project_settings_file);
    Update(merged);
    return {};
}

auto SettingsService::SaveToFile(const std::filesystem::path &target_file) const
    -> std::expected<void, uyawa::core::IoError> {
    uyawa::lsp::JsonObject obj;
    obj.emplace("theme", uyawa::lsp::JsonValue(theme_id_to_str(m_current.m_theme_id)));
    obj.emplace("polarity",
                uyawa::lsp::JsonValue(
                    m_current.m_polarity == uyawa::theme::Polarity::LIGHT ? "light" : "dark"));
    obj.emplace("font_size",
                uyawa::lsp::JsonValue(static_cast<std::int64_t>(m_current.m_font_size)));
    obj.emplace("tab_width",
                uyawa::lsp::JsonValue(static_cast<std::int64_t>(m_current.m_tab_width)));
    obj.emplace("insert_spaces", uyawa::lsp::JsonValue(m_current.m_insert_spaces));
    obj.emplace("enable_ligatures", uyawa::lsp::JsonValue(m_current.m_enable_ligatures));
    obj.emplace("show_git_gutter", uyawa::lsp::JsonValue(m_current.m_show_git_gutter));
    obj.emplace("autosave", uyawa::lsp::JsonValue(autosave_to_str(m_current.m_autosave_mode)));
    obj.emplace("autosave_delay_ms",
                uyawa::lsp::JsonValue(static_cast<std::int64_t>(m_current.m_autosave_delay_ms)));
    obj.emplace("renderer", uyawa::lsp::JsonValue(renderer_pref_to_str(m_current.m_renderer_pref)));
    obj.emplace("language", uyawa::lsp::JsonValue(m_current.m_language));
    if (!m_current.m_lsp_custom_paths.empty()) {
        uyawa::lsp::JsonObject custom_obj;
        for (const auto &[k, v] : m_current.m_lsp_custom_paths) {
            if (!v.empty()) {
                custom_obj.emplace(k, uyawa::lsp::JsonValue(v));
            }
        }
        obj.emplace("lsp_custom_paths", uyawa::lsp::JsonValue(std::move(custom_obj)));
    }
    if (!m_current.m_lsp_disabled_servers.empty()) {
        uyawa::lsp::JsonArray dis_arr;
        for (const auto &k : m_current.m_lsp_disabled_servers) {
            if (!k.empty()) {
                dis_arr.emplace_back(k);
            }
        }
        obj.emplace("lsp_disabled_servers", uyawa::lsp::JsonValue(std::move(dis_arr)));
    }
    if (!m_current.m_disabled_plugins.empty()) {
        uyawa::lsp::JsonArray dis_p;
        for (const auto &k : m_current.m_disabled_plugins) {
            if (!k.empty()) {
                dis_p.emplace_back(k);
            }
        }
        obj.emplace("disabled_plugins", uyawa::lsp::JsonValue(std::move(dis_p)));
    }

    const std::string json =
        uyawa::lsp::serialize_json(uyawa::lsp::JsonValue(std::move(obj))) + "\n";
    return uyawa::platform::write_file_atomic(target_file, json);
}

void SettingsService::Update(EditorSettings next) {
    m_current = next;
    for (const auto &cb : m_observers) {
        cb(m_current);
    }
}

void SettingsService::Subscribe(SettingsChangedCallback callback) {
    m_observers.push_back(std::move(callback));
}

}  // namespace uyawa::services
