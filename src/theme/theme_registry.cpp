// /////////////////////////////////////////////////////////////////////////////
// Name:        src/theme/theme_registry.cpp
// Purpose:     Live-swappable MDL v2.0 + Tulivu ThemeRegistry implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/theme/theme_registry.hpp"

namespace uyawa::theme {

ThemeRegistry::ThemeRegistry() : m_active(resolve_builtin_theme(ThemeId::MAWE, Polarity::DARK)) {}

void ThemeRegistry::SetBuiltin(ThemeId id, Polarity polarity) {
    m_active_id = id;
    m_active_polarity = polarity;
    m_active = resolve_builtin_theme(id, polarity);
    Broadcast();
}

void ThemeRegistry::CycleNextTheme() {
    if (m_active_polarity == Polarity::DARK) {
        SetBuiltin(m_active_id, Polarity::LIGHT);
        return;
    }
    const auto next_idx = (static_cast<std::size_t>(m_active_id) + 1U) % BUILTIN_THEMES.size();
    SetBuiltin(BUILTIN_THEMES[next_idx].m_id, Polarity::DARK);
}

std::string ThemeRegistry::ActiveDisplayName() const {
    std::string_view family_name = "Mawe";
    for (const auto &family : BUILTIN_THEMES) {
        if (family.m_id == m_active_id) {
            family_name = family.m_name;
            break;
        }
    }
    const std::string_view pol = (m_active_polarity == Polarity::DARK) ? "Dark" : "Light";
    return std::string(family_name) + " " + std::string(pol);
}

void ThemeRegistry::Subscribe(ThemeChangeCallback callback) {
    m_observers.push_back(std::move(callback));
}

void ThemeRegistry::Broadcast() const {
    for (const auto &cb : m_observers) {
        cb(m_active);
    }
}

}  // namespace uyawa::theme
