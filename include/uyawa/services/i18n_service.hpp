// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/services/i18n_service.hpp
// Purpose:     GNU Gettext .po Internationalization service (EN/AR/HI/SW/FR/PT/RU)
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-22
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <array>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>

namespace uyawa::services {

struct LanguageDescriptor {
    std::string_view m_code;
    std::string_view m_native_name;
    std::string_view m_english_name;
    bool m_rtl{false};
};

constexpr std::array<LanguageDescriptor, 7> kSupportedLanguages{{
    {"en", "English", "English", false},
    {"ar", "العربية", "Arabic", true},
    {"hi", "हिन्दी", "Hindi", false},
    {"sw", "Kiswahili", "Swahili", false},
    {"fr", "Français", "French", false},
    {"pt", "Português", "Portuguese", false},
    {"ru", "Русский", "Russian", false},
}};

/// @brief Zero-dependency GNU Gettext (.po) catalog loader and translator.
class I18nService {
   public:
    I18nService() = default;

    /// @brief Global active UI localization service.
    [[nodiscard]] static I18nService &Global();

    /// @brief Loads a single GNU Gettext `.po` file into this catalog.
    [[nodiscard]] bool LoadPoFile(const std::filesystem::path &po_path);

    /// @brief Loads `po/<lang_code>.po` from `po_dir` (or auto-discovered runtime paths).
    [[nodiscard]] bool SetLanguage(std::string_view lang_code,
                                   const std::filesystem::path &po_dir_override = {});

    [[nodiscard]] std::string_view CurrentLanguage() const noexcept { return m_lang_code; }
    [[nodiscard]] bool IsRtl() const noexcept { return m_lang_code == "ar"; }
    [[nodiscard]] std::size_t EntryCount() const noexcept { return m_catalog.size(); }

    /// @brief Translates `msgid` to the active language, falling back to `msgid` when absent.
    [[nodiscard]] std::string Translate(std::string_view msgid) const;

   private:
    std::string m_lang_code{"en"};
    std::unordered_map<std::string, std::string> m_catalog;
};

/// @brief Convenience helper for translating UI strings via `I18nService::Global()`.
[[nodiscard]] inline std::string tr(std::string_view msgid) {
    return I18nService::Global().Translate(msgid);
}

}  // namespace uyawa::services
