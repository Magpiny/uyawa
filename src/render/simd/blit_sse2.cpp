// /////////////////////////////////////////////////////////////////////////////
// Name:        src/render/simd/blit_sse2.cpp
// Purpose:     Baseline x86-64 SSE2 4-pixel-wide span fill & R8 glyph blitter
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>

#include "uyawa/render/simd_cpu_backend.hpp"

#if defined(__x86_64__) || defined(_M_X64)
#include <emmintrin.h>

namespace uyawa::render::simd {

void fill_span_sse2(std::uint32_t *dst, std::size_t count, std::uint32_t bgra) noexcept {
    const __m128i val = _mm_set1_epi32(static_cast<int>(bgra));
    std::size_t i = 0U;
    for (; i + 4U <= count; i += 4U) {
        _mm_storeu_si128(reinterpret_cast<__m128i *>(dst + i), val);
    }
    for (; i < count; ++i) {
        dst[i] = bgra;
    }
}

void blend_r8_span_sse2(std::uint32_t *dst, const std::uint8_t *alpha, std::size_t count,
                        ColorRgba fg, const GammaLut &lut) noexcept {
    std::size_t i = 0U;
    // Fast-skip zero-coverage runs 16 pixels at a time via SSE2 movemask.
    const __m128i zero = _mm_setzero_si128();
    while (i + 16U <= count) {
        const __m128i cov = _mm_loadu_si128(reinterpret_cast<const __m128i *>(alpha + i));
        const int mask = _mm_movemask_epi8(_mm_cmpeq_epi8(cov, zero));
        if (mask == 0xFFFF) {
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
