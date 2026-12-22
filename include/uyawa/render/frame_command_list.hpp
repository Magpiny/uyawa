// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/render/frame_command_list.hpp
// Purpose:     Backend-agnostic POD draw command lists for GPU and SIMD CPU paths
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <vector>

namespace uyawa::render {

/// @brief 32-bit packed RGBA colour (0xRRGGBBAA).
struct ColorRgba {
    std::uint8_t m_r{0};
    std::uint8_t m_g{0};
    std::uint8_t m_b{0};
    std::uint8_t m_a{255};

    [[nodiscard]] static constexpr ColorRgba FromRgb24(std::uint32_t rgb24,
                                                       std::uint8_t alpha = 255U) noexcept {
        return ColorRgba{static_cast<std::uint8_t>((rgb24 >> 16U) & 0xFFU),
                         static_cast<std::uint8_t>((rgb24 >> 8U) & 0xFFU),
                         static_cast<std::uint8_t>(rgb24 & 0xFFU), alpha};
    }

    [[nodiscard]] constexpr bool operator==(const ColorRgba &) const noexcept = default;
};

struct ViewportSize {
    std::uint32_t m_width{0};
    std::uint32_t m_height{0};
};

/// @brief Pass 1: Solid or rounded rectangle (canvas, gutter, selection, cursor, borders).
struct RectCmd {
    float m_x{0.0F};
    float m_y{0.0F};
    float m_width{0.0F};
    float m_height{0.0F};
    float m_corner_radius{0.0F};
    ColorRgba m_color;
};

/// @brief Pass 2: Diagnostic wavy squiggle or straight underline decoration.
struct SquiggleCmd {
    float m_x{0.0F};
    float m_y{0.0F};
    float m_width{0.0F};
    float m_amplitude{1.5F};
    float m_wavelength{6.0F};
    ColorRgba m_color;
};

/// @brief Pass 3/4: Instanced glyph quad sampling either the R8 or RGBA8 master atlas.
struct GlyphCmd {
    float m_dst_x{0.0F};
    float m_dst_y{0.0F};
    std::uint16_t m_src_x{0};
    std::uint16_t m_src_y{0};
    std::uint16_t m_width{0};
    std::uint16_t m_height{0};
    ColorRgba m_color;
};

/// @brief Flat, cache-friendly per-frame command list shared identically across GPU & CPU.
struct FrameCommandList {
    ColorRgba m_clear_color;
    std::vector<RectCmd> m_rects;
    std::vector<SquiggleCmd> m_squiggles;
    std::vector<GlyphCmd> m_mono_glyphs;
    std::vector<GlyphCmd> m_color_glyphs;

    void Clear() noexcept {
        m_rects.clear();
        m_squiggles.clear();
        m_mono_glyphs.clear();
        m_color_glyphs.clear();
    }
};

}  // namespace uyawa::render
