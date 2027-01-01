// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_tulivu_theme.cpp
// Purpose:     Tests for MDL v2.0 / Tulivu palettes, WCAG 2.2/APCA, & ThemeRegistry
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <catch2/catch_test_macros.hpp>

#include "uyawa/theme/contrast_audit.hpp"
#include "uyawa/theme/theme_registry.hpp"
#include "uyawa/theme/tulivu_theme.hpp"

TEST_CASE("All 10 built-in MDL/Tulivu themes satisfy WCAG 2.2 AA and APCA Lc >= 75 body contrast",
          "[theme][mdl][contrast]") {
    using uyawa::theme::Polarity;
    using uyawa::theme::ThemeId;

    for (const ThemeId id :
         {ThemeId::MAWE, ThemeId::ZIWA, ThemeId::UDONGO, ThemeId::MSITU, ThemeId::JIONI}) {
        for (const Polarity pol : {Polarity::DARK, Polarity::LIGHT}) {
            const auto &v = uyawa::theme::resolve_builtin_theme(id, pol);
            CHECK(v.m_polarity == pol);
            CHECK(v.m_ui.m_canvas != 0x000000U);
            CHECK(v.m_ui.m_surface_elev != 0xFFFFFFU);

            const double wcag_canvas =
                uyawa::theme::wcag_contrast_ratio(v.m_ui.m_text_primary, v.m_ui.m_canvas);
            const double wcag_surface =
                uyawa::theme::wcag_contrast_ratio(v.m_ui.m_text_primary, v.m_ui.m_surface);
            const double apca_canvas =
                uyawa::theme::apca_contrast_abs_lc(v.m_ui.m_text_primary, v.m_ui.m_canvas);

            const double wcag_comment =
                uyawa::theme::wcag_contrast_ratio(v.m_syntax.m_comment, v.m_ui.m_canvas);
            const double wcag_muted =
                uyawa::theme::wcag_contrast_ratio(v.m_ui.m_text_muted, v.m_ui.m_canvas);

            CHECK(wcag_canvas >= 4.5);
            CHECK(wcag_surface >= 4.5);
            CHECK(apca_canvas >= 75.0);
            CHECK(wcag_comment >= 4.5);
            CHECK(wcag_muted >= 4.5);
        }
    }
}

TEST_CASE("ThemeRegistry cycles all 10 variants and broadcasts 1-frame observer updates",
          "[theme][registry]") {
    uyawa::theme::ThemeRegistry reg;
    CHECK(reg.ActiveDisplayName() == "Mawe Dark");

    int notifications = 0;
    reg.Subscribe([&](const uyawa::theme::ThemeVariant &) { ++notifications; });

    for (int i = 0; i < 10; ++i) {
        reg.CycleNextTheme();
    }
    CHECK(notifications == 10);
    CHECK(reg.ActiveDisplayName() == "Mawe Dark");
}
