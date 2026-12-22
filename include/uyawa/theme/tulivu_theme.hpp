// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/theme/tulivu_theme.hpp
// Purpose:     Unified MDL v2.0 & Tulivu perceptual design tokens for Uyawa
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <array>
#include <cstdint>
#include <string_view>

namespace uyawa::theme {

enum class ThemeId : std::uint8_t { MAWE, ZIWA, UDONGO, MSITU, JIONI };

enum class Polarity : std::uint8_t { DARK, LIGHT };

/// @brief 24-bit sRGB hex colour (0xRRGGBB) paired with alpha compositing helpers.
/// Invariant: Never 0x000000 or 0xFFFFFF on any surface or body text token (MDL §2.1).
struct UiPalette {
    std::uint32_t m_canvas;          // 60% foundational viewport/editor canvas
    std::uint32_t m_surface;         // 30% dock panels, sidebars, inputs
    std::uint32_t m_surface_elev;    // Floating popovers, command palette, menus
    std::uint32_t m_sunken;          // Wells, inactive tab troughs, code blocks
    std::uint32_t m_border;          // 1 DIP structural hairlines
    std::uint32_t m_border_strong;   // High-visibility input/control borders (WCAG >= 3:1)
    std::uint32_t m_text_primary;    // Primary UI & code copy (APCA Lc >= 75)
    std::uint32_t m_text_muted;      // Secondary labels, line numbers, hints
    std::uint32_t m_accent;          // 10% primary interactive focal point & caret
    std::uint32_t m_accent_hover;    // Hovered primary button fill
    std::uint32_t m_accent_pressed;  // Active/pressed primary button fill
    std::uint32_t m_on_accent;       // Hue-tinted foreground text atop m_accent
    std::uint32_t m_selection_bg;    // Subtle selection & active tree row highlight
};

struct EditorPalette {
    std::uint32_t m_active_line_bg;
    std::uint32_t m_gutter_bg;
    std::uint32_t m_gutter_text;
    std::uint32_t m_gutter_active_text;
    std::uint32_t m_indent_guide;
    std::uint32_t m_matching_bracket;
    std::uint32_t m_search_match_bg;
    std::uint32_t m_diff_added;
    std::uint32_t m_diff_modified;
    std::uint32_t m_diff_deleted;
};

struct SyntaxPalette {
    std::uint32_t m_keyword;
    std::uint32_t m_type;
    std::uint32_t m_function;
    std::uint32_t m_variable;
    std::uint32_t m_parameter;
    std::uint32_t m_property;
    std::uint32_t m_string;
    std::uint32_t m_number;
    std::uint32_t m_constant;
    std::uint32_t m_operator_tok;
    std::uint32_t m_comment;
    std::uint32_t m_macro;
};

struct StatusPalette {
    std::uint32_t m_info;
    std::uint32_t m_info_bg;
    std::uint32_t m_success;
    std::uint32_t m_success_bg;
    std::uint32_t m_warning;
    std::uint32_t m_warning_bg;
    std::uint32_t m_error;
    std::uint32_t m_error_bg;
};

/// @brief 16-colour ANSI palette shared by v1.1 Integrated PTY Terminal & task output.
struct AnsiPalette {
    std::array<std::uint32_t, 16> m_colors;
};

struct ThemeVariant {
    Polarity m_polarity;
    UiPalette m_ui;
    EditorPalette m_editor;
    SyntaxPalette m_syntax;
    StatusPalette m_status;
    AnsiPalette m_ansi;
};

struct ThemeFamily {
    ThemeId m_id;
    std::string_view m_name;
    ThemeVariant m_dark;
    ThemeVariant m_light;
};

// MDL v2.0 Base-4 Spatial Grid (pass every value through wxWindow::FromDIP)
namespace space {
inline constexpr int XS = 4;
inline constexpr int SM = 8;
inline constexpr int MD = 12;
inline constexpr int LG = 16;
inline constexpr int XL = 24;
inline constexpr int XXL = 32;
}  // namespace space

// MDL v2.0 Concentric Curvature Tokens: R_outer = R_inner + P
namespace radius {
inline constexpr int XS = 4;
inline constexpr int SM = 7;
inline constexpr int MD = 12;
inline constexpr int LG = 16;
inline constexpr int PILL = 9999;
}  // namespace radius

// MDL v2.0 Fitts's Law Desktop Interactive Target Heights
namespace target_height {
inline constexpr int COMPACT = 28;  // Dense editor tab strips & tree rows only
inline constexpr int REGULAR = 32;  // Standard desktop buttons, inputs, menu items
inline constexpr int LARGE = 40;    // Command palette search bar & hero actions
}  // namespace target_height

// MDL v2.0 Overlay Alphas (8-bit 0..255 equivalents of 6%, 12%, 42%, and 7% specular rim)
namespace alpha {
inline constexpr std::uint8_t HOVER_OVERLAY = 15;      // 6% of 255
inline constexpr std::uint8_t ACTIVE_OVERLAY = 31;     // 12% of 255
inline constexpr std::uint8_t DISABLED_OPACITY = 107;  // 42% of 255
inline constexpr std::uint8_t SPECULAR_TOP_RIM = 18;   // 7% of 255 (dark mode elevated top 1px)
}  // namespace alpha

inline constexpr StatusPalette STATUS_DARK{0x71BFFF, 0x142E43, 0x6FD087, 0x17321E,
                                           0xEBA941, 0x3A270B, 0xFF968A, 0x41211E};
inline constexpr StatusPalette STATUS_LIGHT{0x0471B2, 0xE1F1FF, 0x0A7E3A, 0xDFF6E2,
                                            0x926203, 0xFDECD5, 0xB34941, 0xFEE9E6};

inline constexpr AnsiPalette ANSI_STUDIO_DARK{
    {0x1C1E24, 0xF07178, 0x7BC495, 0xE5A00D, 0x6FB6FE, 0xD398E0, 0x5CCFE6, 0xD4DAE4, 0x5C6773,
     0xFF8F96, 0x89D3A3, 0xFFBE3D, 0x8CC5FF, 0xE2A6EF, 0x7CE0F4, 0xEEF2F8}};

inline constexpr AnsiPalette ANSI_STUDIO_LIGHT{
    {0x22272C, 0xB34941, 0x236E44, 0x926203, 0x0465AF, 0x7E478A, 0x0E7490, 0x5B687E, 0x626A72,
     0xDC2626, 0x15803D, 0xB45309, 0x2563EB, 0x9333EA, 0x0891B2, 0x141C2B}};

inline constexpr std::array<ThemeFamily, 5> BUILTIN_THEMES{
    {// 1. MAWE (Obsidian & Amber Studio — Default Dark)
     {ThemeId::MAWE,
      "Mawe",
      {Polarity::DARK,
       {0x131316, 0x1C1C21, 0x25252C, 0x0E0E11, 0x2F2F38, 0x6E707A, 0xF2F2F6, 0x8E8E9A, 0xE5A00D,
        0xF2B024, 0xCC8D08, 0x181306, 0x2E2818},
       {0x1A1A20, 0x131316, 0x686874, 0xE5A00D, 0x26262E, 0xE5A00D, 0x3D3114, 0x50B88A, 0xE5A00D,
        0xEF4444},
       {0xE5A00D, 0x73C0FC, 0x8CE0B1, 0xF2F2F6, 0xE6B88A, 0xB8C4D6, 0xA5D6A7, 0xF48FB1, 0xFFCC80,
        0x9EA7B8, 0x6E707E, 0xCE93D8},
       STATUS_DARK,
       ANSI_STUDIO_DARK},
      {Polarity::LIGHT,
       {0xF3F4F7, 0xFAFBFD, 0xFCFCFE, 0xE9EBF0, 0xD8DBE2, 0x82858E, 0x232428, 0x656870, 0xB87804,
        0x9E6602, 0x855500, 0xFDFBF7, 0xF4E8CC},
       {0xECEEF3, 0xF3F4F7, 0x82858E, 0x232428, 0xE1E4EB, 0xB87804, 0xF7E3B5, 0x236E44, 0xB87804,
        0xDC2626},
       {0x9E5F00, 0x0465AF, 0x1E6B43, 0x232428, 0x7A4918, 0x3B495E, 0x236E44, 0x9D174D, 0x8A4B08,
        0x525866, 0x767A85, 0x7E478A},
       STATUS_LIGHT,
       ANSI_STUDIO_LIGHT}},

     // 2. ZIWA (Nordic Slate — Cool Analytical, Default Light)
     {ThemeId::ZIWA,
      "Ziwa",
      {Polarity::DARK,
       {0x11151E, 0x19202D, 0x222B3B, 0x0C1017, 0x2B3548, 0x69758A, 0xEEF2F8, 0x8D9BB2, 0x528BFF,
        0x6FB6FE, 0x3B76F0, 0x081326, 0x1C345C},
       {0x161D29, 0x11151E, 0x627086, 0xEEF2F8, 0x232D3F, 0x6FB6FE, 0x1E3A63, 0x50B88A, 0xEBA941,
        0xFF7A70},
       {0x78A9FF, 0x67D4E8, 0x88D4AB, 0xEEF2F8, 0xF2B885, 0xA8C5EE, 0x9AD9B0, 0xE699C8, 0xF5C276,
        0x96A8C4, 0x687791, 0xC99DF0},
       STATUS_DARK,
       ANSI_STUDIO_DARK},
      {Polarity::LIGHT,
       {0xEDF5FB, 0xF7FAFD, 0xFBFDFF, 0xE3ECF4, 0xD2DCE6, 0x7B8794, 0x141C2B, 0x5B687E, 0x0465AF,
        0x02589A, 0x004C86, 0xF7FBFF, 0xD1E7FF},
       {0xE4EFF8, 0xEDF5FB, 0x7A889B, 0x141C2B, 0xD8E3EE, 0x0465AF, 0xC4E0FF, 0x236E44, 0xB45309,
        0xDC2626},
       {0x04569E, 0x0E7490, 0x1B6B46, 0x141C2B, 0x8C4619, 0x2D4A73, 0x1F6E43, 0x9D174D, 0x9A4E04,
        0x4B5B73, 0x6F7E94, 0x733B85},
       STATUS_LIGHT,
       ANSI_STUDIO_LIGHT}},

     // 3. UDONGO (Warm Atelier — Earth Umber)
     {ThemeId::UDONGO,
      "Udongo",
      {Polarity::DARK,
       {0x191411, 0x231C18, 0x2E2520, 0x120E0B, 0x3D322B, 0x7D6E63, 0xF3EDE7, 0xA4968C, 0xD8845B,
        0xEB9A75, 0xC4724B, 0x1C0E07, 0x4A2D1F},
       {0x201915, 0x191411, 0x75665C, 0xF3EDE7, 0x302722, 0xEB9A75, 0x4F2F1E, 0x7BC495, 0xEBA941,
        0xFF8A7A},
       {0xEB9A75, 0x82C4C3, 0xA8D496, 0xF3EDE7, 0xE8C088, 0xD4B59E, 0x9FD19B, 0xE39BB8, 0xF2B974,
        0xB5A397, 0x7D6E63, 0xCFA0D9},
       STATUS_DARK,
       ANSI_STUDIO_DARK},
      {Polarity::LIGHT,
       {0xF7F2EC, 0xFCF9F5, 0xFFFCFA, 0xEFE7DF, 0xE3D9CF, 0x918275, 0x241C17, 0x74665C, 0x954C28,
        0x873F1A, 0x79320A, 0xFFFBF8, 0xF7DDD2},
       {0xF0E8E0, 0xF7F2EC, 0x8F8075, 0x241C17, 0xE6DDD3, 0x954C28, 0xF5D2C1, 0x236E44, 0xB45309,
        0xC93B32},
       {0x954C28, 0x0F6E75, 0x27693E, 0x241C17, 0x7A4B14, 0x5C4332, 0x236E44, 0x962452, 0x8F4F06,
        0x6B5B50, 0x87776B, 0x7A3E78},
       STATUS_LIGHT,
       ANSI_STUDIO_LIGHT}},

     // 4. MSITU (Botanical Sage — Low-Fatigue Green)
     {ThemeId::MSITU,
      "Msitu",
      {Polarity::DARK,
       {0x111714, 0x1A231E, 0x232F28, 0x0B100D, 0x2C3A32, 0x6A7A70, 0xEAF1EC, 0x8CA194, 0x50B88A,
        0x68CC9F, 0x3FA377, 0x07170F, 0x1F3D2D},
       {0x161E19, 0x111714, 0x617368, 0xEAF1EC, 0x232E28, 0x68CC9F, 0x1D402E, 0x6FD087, 0xEBA941,
        0xFF887A},
       {0x68CC9F, 0x76C7D9, 0xA8DB8F, 0xEAF1EC, 0xE8BE88, 0xA6C9B5, 0x97D9A0, 0xE39CC2, 0xF0C278,
        0x96ADA0, 0x687D70, 0xC7A0E0},
       STATUS_DARK,
       ANSI_STUDIO_DARK},
      {Polarity::LIGHT,
       {0xEEF6F0, 0xF8FCF9, 0xFBFEFC, 0xE5EEE7, 0xD4DFD7, 0x7D8A80, 0x16231C, 0x586D61, 0x236E44,
        0x176138, 0x0B532C, 0xF7FDF9, 0xD4EBDC},
       {0xE5F0E8, 0xEEF6F0, 0x798C80, 0x16231C, 0xD8E4DC, 0x236E44, 0xC5E8D1, 0x1E7544, 0xA85D05,
        0xC93832},
       {0x1D6B42, 0x0D6E82, 0x2F6B28, 0x16231C, 0x854B16, 0x2E5441, 0x236E44, 0x992054, 0x8F5206,
        0x4E6357, 0x718579, 0x733F82},
       STATUS_LIGHT,
       ANSI_STUDIO_LIGHT}},

     // 5. JIONI (Twilight Plum — Deep Violet)
     {ThemeId::JIONI,
      "Jioni",
      {Polarity::DARK,
       {0x151219, 0x1F1B24, 0x2A2530, 0x0E0C12, 0x3A3442, 0x766E80, 0xEBE5F0, 0xA59DAD, 0xD398E0,
        0xE2A6EF, 0xC286D1, 0x170D1C, 0x422B4A},
       {0x1B1721, 0x151219, 0x70677A, 0xEBE5F0, 0x2C2633, 0xE2A6EF, 0x452A4F, 0x7BC495, 0xEBA941,
        0xFF8A80},
       {0xD398E0, 0x7AC6E8, 0x96D6B0, 0xEBE5F0, 0xEDBE8A, 0xC5B3D9, 0xA2D9AC, 0xF09AC2, 0xF2C27E,
        0xA99FB5, 0x756C82, 0xB39DDB},
       STATUS_DARK,
       ANSI_STUDIO_DARK},
      {Polarity::LIGHT,
       {0xF6F1FB, 0xFBF9FE, 0xFEFCFF, 0xEEE8F4, 0xDDD6E6, 0x8A8294, 0x26212E, 0x6B6375, 0x7E478A,
        0x703A7C, 0x622D6E, 0xFDFAFF, 0xEEDBF5},
       {0xEDE6F5, 0xF6F1FB, 0x877E94, 0x26212E, 0xE1DAEB, 0x7E478A, 0xE6CCF0, 0x236E44, 0xA85D05,
        0xC93832},
       {0x7E478A, 0x0B6B8A, 0x216B43, 0x26212E, 0x874A18, 0x523D66, 0x236E44, 0xA11D59, 0x8F5106,
        0x5E556B, 0x7F768C, 0x5A4294},
       STATUS_LIGHT,
       ANSI_STUDIO_LIGHT}}}};

/// @brief Compile-time MDL v2.0 Conformance Criterion #1 check (Zero #000000 / #FFFFFF).
[[nodiscard]] consteval bool verify_mdl_no_untinted_extremes() noexcept {
    auto valid = [](std::uint32_t c) { return c != 0x000000U && c != 0xFFFFFFU; };
    for (const auto &family : BUILTIN_THEMES) {
        for (const ThemeVariant *v : {&family.m_dark, &family.m_light}) {
            if (!valid(v->m_ui.m_canvas) || !valid(v->m_ui.m_surface) ||
                !valid(v->m_ui.m_surface_elev) || !valid(v->m_ui.m_on_accent) ||
                !valid(v->m_ui.m_text_primary)) {
                return false;
            }
        }
    }
    return true;
}
static_assert(verify_mdl_no_untinted_extremes(),
              "MDL-SPEC-2.0 Violation: Untinted #000000 or #FFFFFF surface/text detected.");

[[nodiscard]] constexpr const ThemeVariant &resolve_builtin_theme(ThemeId id,
                                                                  Polarity polarity) noexcept {
    const ThemeFamily *found = &BUILTIN_THEMES[0];
    for (const auto &family : BUILTIN_THEMES) {
        if (family.m_id == id) {
            found = &family;
            break;
        }
    }
    switch (polarity) {
        case Polarity::DARK:
            return found->m_dark;
        case Polarity::LIGHT:
            return found->m_light;
    }
    return found->m_dark;
}

}  // namespace uyawa::theme
