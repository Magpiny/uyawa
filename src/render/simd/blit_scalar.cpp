// /////////////////////////////////////////////////////////////////////////////
// Name:        src/render/simd/blit_scalar.cpp
// Purpose:     Portable scalar reference span fill & gamma-corrected R8 blitter
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <cstdint>

#include "uyawa/render/simd_cpu_backend.hpp"

namespace uyawa::render::simd {

void fill_span_scalar(std::uint32_t *dst, std::size_t count, std::uint32_t bgra) noexcept {
    std::fill_n(dst, count, bgra);
}

void blend_r8_span_scalar(std::uint32_t *dst, const std::uint8_t *alpha, std::size_t count,
                          ColorRgba fg, const GammaLut &lut) noexcept {
    const std::uint32_t fg_r_lin = lut.m_srgb_to_linear[fg.m_r];
    const std::uint32_t fg_g_lin = lut.m_srgb_to_linear[fg.m_g];
    const std::uint32_t fg_b_lin = lut.m_srgb_to_linear[fg.m_b];
    const std::uint32_t fg_a = fg.m_a;

    for (std::size_t i = 0U; i < count; ++i) {
        const std::uint32_t cov = alpha[i];
        if (cov == 0U) {
            continue;
        }
        const std::uint32_t a = (cov * fg_a + 127U) / 255U;
        if (a == 0U) {
            continue;
        }
        if (a == 255U) {
            dst[i] = 0xFF000000U | (static_cast<std::uint32_t>(fg.m_r) << 16U) |
                     (static_cast<std::uint32_t>(fg.m_g) << 8U) |
                     static_cast<std::uint32_t>(fg.m_b);
            continue;
        }

        const std::uint32_t inv_a = 255U - a;
        const std::uint32_t bg = dst[i];
        const std::uint32_t bg_r = lut.m_srgb_to_linear[(bg >> 16U) & 0xFFU];
        const std::uint32_t bg_g = lut.m_srgb_to_linear[(bg >> 8U) & 0xFFU];
        const std::uint32_t bg_b = lut.m_srgb_to_linear[bg & 0xFFU];

        const std::uint32_t out_r =
            lut.m_linear_to_srgb[(fg_r_lin * a + bg_r * inv_a + 127U) / 255U];
        const std::uint32_t out_g =
            lut.m_linear_to_srgb[(fg_g_lin * a + bg_g * inv_a + 127U) / 255U];
        const std::uint32_t out_b =
            lut.m_linear_to_srgb[(fg_b_lin * a + bg_b * inv_a + 127U) / 255U];

        dst[i] = 0xFF000000U | (out_r << 16U) | (out_g << 8U) | out_b;
    }
}

}  // namespace uyawa::render::simd
