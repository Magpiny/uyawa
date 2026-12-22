// /////////////////////////////////////////////////////////////////////////////
// Name:        src/platform/cpu_features.cpp
// Purpose:     Runtime CPU ISA detection for portable SIMD compositor dispatch
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/platform/cpu_features.hpp"

#include <array>
#include <cstdint>

#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#define UYAWA_ARCH_X86 1
#if defined(_MSC_VER)
#include <immintrin.h>
#include <intrin.h>
#else
#include <cpuid.h>
#endif
#elif defined(__aarch64__) || defined(_M_ARM64)
#define UYAWA_ARCH_ARM64 1
#endif

namespace uyawa::platform {

namespace {

#ifdef UYAWA_ARCH_X86
[[nodiscard]] std::array<std::uint32_t, 4> query_cpuid(std::uint32_t leaf,
                                                       std::uint32_t subleaf) noexcept {
    std::array<std::uint32_t, 4> regs{0, 0, 0, 0};
#if defined(_MSC_VER)
    int raw[4]{0, 0, 0, 0};
    __cpuidex(raw, static_cast<int>(leaf), static_cast<int>(subleaf));
    regs = {static_cast<std::uint32_t>(raw[0]), static_cast<std::uint32_t>(raw[1]),
            static_cast<std::uint32_t>(raw[2]), static_cast<std::uint32_t>(raw[3])};
#else
    __cpuid_count(leaf, subleaf, regs[0], regs[1], regs[2], regs[3]);
#endif
    return regs;
}

/// @brief Reads XCR0 to confirm the OS saves/restores 256-bit YMM registers on context switch.
[[nodiscard]] std::uint64_t read_xcr0() noexcept {
#if defined(_MSC_VER)
    return _xgetbv(0);
#else
    std::uint32_t eax = 0;
    std::uint32_t edx = 0;
    __asm__ __volatile__("xgetbv" : "=a"(eax), "=d"(edx) : "c"(0));
    return (static_cast<std::uint64_t>(edx) << 32U) | static_cast<std::uint64_t>(eax);
#endif
}
#endif

}  // namespace

CpuFeatures detect_cpu_features() noexcept {
    CpuFeatures features;

#ifdef UYAWA_ARCH_X86
    const auto leaf0 = query_cpuid(0, 0);
    const auto max_leaf = leaf0[0];
    if (max_leaf >= 1U) {
        const auto leaf1 = query_cpuid(1, 0);
        const auto ecx1 = leaf1[2];
        const auto edx1 = leaf1[3];

        features.m_has_sse2 = (edx1 & (1U << 26U)) != 0U;

        const bool has_osxsave = (ecx1 & (1U << 27U)) != 0U;
        const bool has_avx = (ecx1 & (1U << 28U)) != 0U;
        const bool has_fma = (ecx1 & (1U << 12U)) != 0U;

        // AVX2 is only safe when both the CPU and OS (XCR0 bits 1 & 2: XMM + YMM) enable it.
        bool os_ymm_enabled = false;
        if (has_osxsave && has_avx) {
            constexpr std::uint64_t XMM_YMM_MASK = 0x6ULL;
            os_ymm_enabled = (read_xcr0() & XMM_YMM_MASK) == XMM_YMM_MASK;
        }

        if (os_ymm_enabled && max_leaf >= 7U) {
            const auto leaf7 = query_cpuid(7, 0);
            features.m_has_avx2 = (leaf7[1] & (1U << 5U)) != 0U;
            features.m_has_fma = has_fma;
        }
    }

    if (features.m_has_avx2) {
        features.m_best_tier = SimdTier::AVX2;
    } else if (features.m_has_sse2) {
        features.m_best_tier = SimdTier::SSE2;
    } else {
        features.m_best_tier = SimdTier::SCALAR;
    }
#elif defined(UYAWA_ARCH_ARM64)
    // Advanced SIMD (NEON) is architecturally mandatory on AArch64 / Windows ARM64.
    features.m_has_neon = true;
    features.m_best_tier = SimdTier::NEON;
#else
    features.m_best_tier = SimdTier::SCALAR;
#endif

    return features;
}

}  // namespace uyawa::platform
