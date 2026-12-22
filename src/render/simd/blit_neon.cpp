// /////////////////////////////////////////////////////////////////////////////
// Name:        src/render/simd/blit_neon.cpp
// Purpose:     ARM64 NEON 4-pixel-wide span fill & R8 glyph blitter
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>

#include "uyawa/render/simd_cpu_backend.hpp"

#if defined(__aarch64__) || defined(_M_ARM64)
#include <arm_neon.h>

namespace uyawa::render::simd {

void fill_span_neon(std::uint32_t *dst, std::size_t count, std::uint32_t bgra) noexcept {
    const uint32x4_t val = vdupq_n_u32(bgra);
    std::size_t i = 0U;
    for (; i + 4U <= count; i += 4U) {
        vst1q_u32(dst + i, val);
    }
    for (; i < count; ++i) {
        dst[i] = bgra;
    }
}

void blend_r8_span_neon(std::uint32_t *dst, const std::uint8_t *alpha, std::size_t count,
                        ColorRgba fg, const GammaLut &lut) noexcept {
    std::size_t i = 0U;
    while (i + 16U <= count) {
        const uint8x16_t cov = vld1q_u8(alpha + i);
        if (vmaxvq_u8(cov) == 0U) {
            i += 16U;
            continue;
        }
        blend_r8_span_scalar(dst + i, alpha + i, 16U, fg, lut);
        i += 16U;
    }
    if (i < count) {
        blend_r8_span_scalar(dst + i, alpha + i, count - i, fg, lut);
    }
}

}  // namespace uyawa::render::simd
#endif
