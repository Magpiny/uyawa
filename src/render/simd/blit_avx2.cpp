// /////////////////////////////////////////////////////////////////////////////
// Name:        src/render/simd/blit_avx2.cpp
// Purpose:     AVX2 8-pixel-wide span fill & fast-skip R8 glyph blitter (per-TU ISA)
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>

#include "uyawa/render/simd_cpu_backend.hpp"

#if defined(__x86_64__) || defined(_M_X64)
#include <immintrin.h>

namespace uyawa::render::simd {

void fill_span_avx2(std::uint32_t *dst, std::size_t count, std::uint32_t bgra) noexcept {
    const __m256i val = _mm256_set1_epi32(static_cast<int>(bgra));
    std::size_t i = 0U;
    for (; i + 8U <= count; i += 8U) {
        _mm256_storeu_si256(reinterpret_cast<__m256i *>(dst + i), val);
    }
    for (; i < count; ++i) {
        dst[i] = bgra;
    }
}

void blend_r8_span_avx2(std::uint32_t *dst, const std::uint8_t *alpha, std::size_t count,
                        ColorRgba fg, const GammaLut &lut) noexcept {
    std::size_t i = 0U;
    const __m256i zero = _mm256_setzero_si256();
    // Skip empty glyph margin blocks 32 pixels at a time; exact gamma LUT match to scalar.
    while (i + 32U <= count) {
        const __m256i cov = _mm256_loadu_si256(reinterpret_cast<const __m256i *>(alpha + i));
        const std::uint32_t mask =
            static_cast<std::uint32_t>(_mm256_movemask_epi8(_mm256_cmpeq_epi8(cov, zero)));
        if (mask == 0xFFFFFFFFU) {
            i += 32U;
            continue;
        }
        blend_r8_span_scalar(dst + i, alpha + i, 32U, fg, lut);
        i += 32U;
    }
    if (i < count) {
        blend_r8_span_scalar(dst + i, alpha + i, count - i, fg, lut);
    }
}

}  // namespace uyawa::render::simd
#endif
