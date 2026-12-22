// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/theme/theme_registry.hpp
// Purpose:     Live-swappable MDL v2.0 + Tulivu ThemeRegistry with observer hooks
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "uyawa/theme/tulivu_theme.hpp"

namespace uyawa::theme {

using ThemeChangeCallback = std::function<void(const ThemeVariant &)>;

/// @brief Owns the active MDL/Tulivu theme and broadcasts 1-frame live updates to UI chrome.
class ThemeRegistry {
   public:
    ThemeRegistry();
    ~ThemeRegistry() = default;

    ThemeRegistry(const ThemeRegistry &) = delete;
    ThemeRegistry &operator=(const ThemeRegistry &) = delete;
    ThemeRegistry(ThemeRegistry &&) noexcept = default;
    ThemeRegistry &operator=(ThemeRegistry &&) noexcept = default;

    void SetBuiltin(ThemeId id, Polarity polarity);
    void CycleNextTheme();

    [[nodiscard]] const ThemeVariant &Active() const noexcept { return m_active; }
    [[nodiscard]] ThemeId ActiveFamilyId() const noexcept { return m_active_id; }
    [[nodiscard]] Polarity ActivePolarity() const noexcept { return m_active_polarity; }
    [[nodiscard]] std::string ActiveDisplayName() const;

    void Subscribe(ThemeChangeCallback callback);

   private:
    void Broadcast() const;

    ThemeId m_active_id{ThemeId::MAWE};
    Polarity m_active_polarity{Polarity::DARK};
    ThemeVariant m_active;
    std::vector<ThemeChangeCallback> m_observers;
};

}  // namespace uyawa::theme
