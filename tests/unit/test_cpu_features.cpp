// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_cpu_features.cpp
// Purpose:     Unit tests for runtime CPU SIMD tier detection
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <catch2/catch_test_macros.hpp>

#include "uyawa/platform/cpu_features.hpp"

TEST_CASE("CPU feature probe produces a consistent SIMD tier", "[platform][cpu]") {
    const auto cpu = uyawa::platform::detect_cpu_features();

    CHECK_FALSE(uyawa::platform::simd_tier_name(cpu.m_best_tier).empty());

#if defined(__x86_64__) || defined(_M_X64)
    // SSE2 is architecturally mandatory on all x86_64 CPUs.
    CHECK(cpu.m_has_sse2);
    if (cpu.m_has_avx2) {
        CHECK(cpu.m_best_tier == uyawa::platform::SimdTier::AVX2);
    } else {
        CHECK(cpu.m_best_tier == uyawa::platform::SimdTier::SSE2);
    }
#elif defined(__aarch64__) || defined(_M_ARM64)
    CHECK(cpu.m_has_neon);
    CHECK(cpu.m_best_tier == uyawa::platform::SimdTier::NEON);
#endif
}
