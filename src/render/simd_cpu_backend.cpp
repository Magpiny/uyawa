// /////////////////////////////////////////////////////////////////////////////
// Name:        src/render/simd_cpu_backend.cpp
// Purpose:     Universal SIMD software compositor with dirty-row & scroll shift
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/render/simd_cpu_backend.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace uyawa::render {

namespace {

[[nodiscard]] constexpr std::uint32_t pack_bgra(ColorRgba c) noexcept {
    return (static_cast<std::uint32_t>(c.m_a) << 24U) | (static_cast<std::uint32_t>(c.m_r) << 16U) |
           (static_cast<std::uint32_t>(c.m_g) << 8U) | static_cast<std::uint32_t>(c.m_b);
}

[[nodiscard]] std::uint32_t alpha_blend_bgra(std::uint32_t bg, ColorRgba fg) noexcept {
    if (fg.m_a == 255U) {
        return pack_bgra(fg);
    }
    if (fg.m_a == 0U) {
        return bg;
    }
    const std::uint32_t a = fg.m_a;
    const std::uint32_t inv_a = 255U - a;
    const std::uint32_t r = (fg.m_r * a + ((bg >> 16U) & 0xFFU) * inv_a + 127U) / 255U;
    const std::uint32_t g = (fg.m_g * a + ((bg >> 8U) & 0xFFU) * inv_a + 127U) / 255U;
    const std::uint32_t b = (fg.m_b * a + (bg & 0xFFU) * inv_a + 127U) / 255U;
    return 0xFF000000U | (r << 16U) | (g << 8U) | b;
}

}  // namespace

GammaLut GammaLut::Build(float gamma) noexcept {
    GammaLut lut;
    for (std::size_t i = 0U; i < 256U; ++i) {
        const float norm = static_cast<float>(i) / 255.0F;
        const float lin = std::pow(norm, gamma);
        lut.m_srgb_to_linear[i] = static_cast<std::uint16_t>(std::lround(lin * 4095.0F));
    }
    const float inv_gamma = 1.0F / gamma;
    for (std::size_t i = 0U; i < 4096U; ++i) {
        const float norm = static_cast<float>(i) / 4095.0F;
        const float srgb = std::pow(norm, inv_gamma);
        lut.m_linear_to_srgb[i] = static_cast<std::uint8_t>(
            std::clamp(static_cast<int>(std::lround(srgb * 255.0F)), 0, 255));
    }
    return lut;
}

SimdCpuBackend::SimdCpuBackend(uyawa::platform::SimdTier tier)
    : m_tier(tier),
      m_backend_name("CPU: " + std::string(uyawa::platform::simd_tier_name(tier))),
      m_gamma_lut(GammaLut::Build(1.8F)) {
    switch (tier) {
        case uyawa::platform::SimdTier::SCALAR:
            m_fill_span = &simd::fill_span_scalar;
            m_blend_r8_span = &simd::blend_r8_span_scalar;
            break;
        case uyawa::platform::SimdTier::SSE2:
#if defined(__x86_64__) || defined(_M_X64)
            m_fill_span = &simd::fill_span_sse2;
            m_blend_r8_span = &simd::blend_r8_span_sse2;
#else
            m_fill_span = &simd::fill_span_scalar;
            m_blend_r8_span = &simd::blend_r8_span_scalar;
#endif
            break;
        case uyawa::platform::SimdTier::AVX2:
#if defined(__x86_64__) || defined(_M_X64)
            m_fill_span = &simd::fill_span_avx2;
            m_blend_r8_span = &simd::blend_r8_span_avx2;
#else
            m_fill_span = &simd::fill_span_scalar;
            m_blend_r8_span = &simd::blend_r8_span_scalar;
#endif
            break;
        case uyawa::platform::SimdTier::NEON:
#if defined(__aarch64__) || defined(_M_ARM64)
            m_fill_span = &simd::fill_span_neon;
            m_blend_r8_span = &simd::blend_r8_span_neon;
#else
            m_fill_span = &simd::fill_span_scalar;
            m_blend_r8_span = &simd::blend_r8_span_scalar;
#endif
            break;
    }
}

void SimdCpuBackend::BeginFrame(ViewportSize viewport) {
    if (viewport.m_width != m_viewport.m_width || viewport.m_height != m_viewport.m_height) {
        m_viewport = viewport;
        m_framebuffer.resize(static_cast<std::size_t>(viewport.m_width) * viewport.m_height, 0U);
        MarkAllDirty();
    }
    if (m_full_dirty) {
        m_dirty_y_min = 0U;
        m_dirty_y_max = m_viewport.m_height;
    } else {
        m_dirty_y_min = std::min(m_dirty_y_min, m_viewport.m_height);
        m_dirty_y_max = std::min(m_dirty_y_max, m_viewport.m_height);
    }
}

void SimdCpuBackend::SyncAtlas(GlyphAtlas &atlas) {
    // CPU backend reads GlyphAtlas directly in RAM with zero upload copy.
    atlas.ClearDirtyR8();
    atlas.ClearDirtyRgba();
}

void SimdCpuBackend::SetDirtyBand(std::uint32_t y_min, std::uint32_t y_max) noexcept {
    m_full_dirty = false;
    m_dirty_y_min = std::min(y_min, y_max);
    m_dirty_y_max = std::max(y_min, y_max);
}

void SimdCpuBackend::MarkAllDirty() noexcept {
    m_full_dirty = true;
    m_dirty_y_min = 0U;
    m_dirty_y_max = m_viewport.m_height;
}

void SimdCpuBackend::ScrollPixelsVertical(std::int32_t delta_y) noexcept {
    if (delta_y == 0 || m_viewport.m_width == 0U || m_viewport.m_height == 0U) {
        return;
    }
    const auto abs_dy = static_cast<std::uint32_t>(std::abs(delta_y));
    if (abs_dy >= m_viewport.m_height) {
        MarkAllDirty();
        return;
    }

    const std::size_t row_bytes =
        static_cast<std::size_t>(m_viewport.m_width) * sizeof(std::uint32_t);
    const std::uint32_t move_rows = m_viewport.m_height - abs_dy;

    if (delta_y > 0) {
        // Content moves upward; expose bottom band [height - abs_dy, height).
        std::memmove(m_framebuffer.data(),
                     m_framebuffer.data() + (static_cast<std::size_t>(abs_dy) * m_viewport.m_width),
                     static_cast<std::size_t>(move_rows) * row_bytes);
        SetDirtyBand(m_viewport.m_height - abs_dy, m_viewport.m_height);
    } else {
        // Content moves downward; expose top band [0, abs_dy).
        std::memmove(m_framebuffer.data() + (static_cast<std::size_t>(abs_dy) * m_viewport.m_width),
                     m_framebuffer.data(), static_cast<std::size_t>(move_rows) * row_bytes);
        SetDirtyBand(0U, abs_dy);
    }
}

void SimdCpuBackend::DrawRect(const RectCmd &cmd) noexcept {
    const int x0 = std::max(0, static_cast<int>(std::floor(cmd.m_x)));
    const int y0 = std::max(static_cast<int>(m_dirty_y_min), static_cast<int>(std::floor(cmd.m_y)));
    const int x1 = std::min(static_cast<int>(m_viewport.m_width),
                            static_cast<int>(std::ceil(cmd.m_x + cmd.m_width)));
    const int y1 = std::min(static_cast<int>(m_dirty_y_max),
                            static_cast<int>(std::ceil(cmd.m_y + cmd.m_height)));
    if (x0 >= x1 || y0 >= y1) {
        return;
    }

    const auto span_len = static_cast<std::size_t>(x1 - x0);
    if (cmd.m_color.m_a == 255U) {
        const std::uint32_t bgra = pack_bgra(cmd.m_color);
        for (int y = y0; y < y1; ++y) {
            auto *row = m_framebuffer.data() + (static_cast<std::size_t>(y) * m_viewport.m_width) +
                        static_cast<std::size_t>(x0);
            m_fill_span(row, span_len, bgra);
        }
    } else {
        for (int y = y0; y < y1; ++y) {
            auto *row = m_framebuffer.data() + (static_cast<std::size_t>(y) * m_viewport.m_width) +
                        static_cast<std::size_t>(x0);
            for (std::size_t x = 0U; x < span_len; ++x) {
                row[x] = alpha_blend_bgra(row[x], cmd.m_color);
            }
        }
    }
}

void SimdCpuBackend::DrawSquiggle(const SquiggleCmd &cmd) noexcept {
    const int x0 = std::max(0, static_cast<int>(std::floor(cmd.m_x)));
    const int x1 = std::min(static_cast<int>(m_viewport.m_width),
                            static_cast<int>(std::ceil(cmd.m_x + cmd.m_width)));
    if (x0 >= x1 || cmd.m_wavelength <= 0.1F) {
        return;
    }
    constexpr float TWO_PI = 6.2831853F;
    for (int x = x0; x < x1; ++x) {
        const float phase = (static_cast<float>(x) - cmd.m_x) * (TWO_PI / cmd.m_wavelength);
        const int y = static_cast<int>(std::lround(cmd.m_y + std::sin(phase) * cmd.m_amplitude));
        if (y >= static_cast<int>(m_dirty_y_min) && y < static_cast<int>(m_dirty_y_max)) {
            auto &px = m_framebuffer[(static_cast<std::size_t>(y) * m_viewport.m_width) +
                                     static_cast<std::size_t>(x)];
            px = alpha_blend_bgra(px, cmd.m_color);
        }
    }
}

void SimdCpuBackend::DrawMonoGlyph(const GlyphCmd &cmd, const GlyphAtlas &atlas) noexcept {
    if (cmd.m_width == 0U || cmd.m_height == 0U) {
        return;
    }
    const int gx0 = static_cast<int>(std::lround(cmd.m_dst_x));
    const int gy0 = static_cast<int>(std::lround(cmd.m_dst_y));
    const int x0 = std::max(0, gx0);
    const int y0 = std::max(static_cast<int>(m_dirty_y_min), gy0);
    const int x1 =
        std::min(static_cast<int>(m_viewport.m_width), gx0 + static_cast<int>(cmd.m_width));
    const int y1 = std::min(static_cast<int>(m_dirty_y_max), gy0 + static_cast<int>(cmd.m_height));
    if (x0 >= x1 || y0 >= y1) {
        return;
    }

    const auto atlas_pixels = atlas.PixelsR8();
    const std::size_t stride = atlas.WidthR8();
    const auto span_len = static_cast<std::size_t>(x1 - x0);
    const int src_x_off = x0 - gx0;

    for (int y = y0; y < y1; ++y) {
        const std::size_t sy = static_cast<std::size_t>(cmd.m_src_y + (y - gy0));
        const std::size_t sx = static_cast<std::size_t>(cmd.m_src_x + src_x_off);
        const auto *alpha = atlas_pixels.data() + (sy * stride) + sx;
        auto *dst = m_framebuffer.data() + (static_cast<std::size_t>(y) * m_viewport.m_width) +
                    static_cast<std::size_t>(x0);
        m_blend_r8_span(dst, alpha, span_len, cmd.m_color, m_gamma_lut);
    }
}

void SimdCpuBackend::DrawColorGlyph(const GlyphCmd &cmd, const GlyphAtlas &atlas) noexcept {
    if (!atlas.HasColorAtlas() || cmd.m_width == 0U || cmd.m_height == 0U) {
        return;
    }
    const int gx0 = static_cast<int>(std::lround(cmd.m_dst_x));
    const int gy0 = static_cast<int>(std::lround(cmd.m_dst_y));
    const int x0 = std::max(0, gx0);
    const int y0 = std::max(static_cast<int>(m_dirty_y_min), gy0);
    const int x1 =
        std::min(static_cast<int>(m_viewport.m_width), gx0 + static_cast<int>(cmd.m_width));
    const int y1 = std::min(static_cast<int>(m_dirty_y_max), gy0 + static_cast<int>(cmd.m_height));
    if (x0 >= x1 || y0 >= y1) {
        return;
    }

    const auto rgba = atlas.PixelsRgba();
    const std::size_t stride = atlas.WidthRgba();
    for (int y = y0; y < y1; ++y) {
        const std::size_t sy = static_cast<std::size_t>(cmd.m_src_y + (y - gy0));
        for (int x = x0; x < x1; ++x) {
            const std::size_t sx = static_cast<std::size_t>(cmd.m_src_x + (x - gx0));
            const auto *src = rgba.data() + ((sy * stride + sx) * 4U);
            const ColorRgba px{src[0], src[1], src[2], src[3]};
            auto &dst = m_framebuffer[(static_cast<std::size_t>(y) * m_viewport.m_width) +
                                      static_cast<std::size_t>(x)];
            dst = alpha_blend_bgra(dst, px);
        }
    }
}

void SimdCpuBackend::SubmitCommands(const FrameCommandList &commands, const GlyphAtlas &atlas) {
    if (m_viewport.m_width == 0U || m_viewport.m_height == 0U || m_dirty_y_min >= m_dirty_y_max) {
        return;
    }

    // Clear only the dirty vertical band.
    const std::uint32_t clear_bgra = pack_bgra(commands.m_clear_color);
    for (std::uint32_t y = m_dirty_y_min; y < m_dirty_y_max; ++y) {
        m_fill_span(m_framebuffer.data() + (static_cast<std::size_t>(y) * m_viewport.m_width),
                    m_viewport.m_width, clear_bgra);
    }

    for (const auto &r : commands.m_rects) {
        DrawRect(r);
    }
    for (const auto &s : commands.m_squiggles) {
        DrawSquiggle(s);
    }
    for (const auto &g : commands.m_mono_glyphs) {
        DrawMonoGlyph(g, atlas);
    }
    for (const auto &cg : commands.m_color_glyphs) {
        DrawColorGlyph(cg, atlas);
    }
}

void SimdCpuBackend::EndFrame() {
    m_full_dirty = false;
}

}  // namespace uyawa::render
