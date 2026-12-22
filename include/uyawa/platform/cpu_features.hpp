// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/platform/cpu_features.hpp
// Purpose:     Runtime CPU ISA detection for portable SIMD compositor dispatch
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <string_view>

namespace uyawa::platform {

enum class SimdTier : std::uint8_t { SCALAR, SSE2, AVX2, NEON };

/// @brief Detected runtime CPU capabilities used to dispatch SIMD blitters safely.
/// Thread-safety: Immutable value object computed via pure read-only hardware probe.
struct CpuFeatures {
    bool m_has_sse2{false};
    bool m_has_avx2{false};
    bool m_has_fma{false};
    bool m_has_neon{false};
    SimdTier m_best_tier{SimdTier::SCALAR};
};

/// @brief Probes the host CPU (and OS XSAVE state for AVX2) once at runtime.
[[nodiscard]] CpuFeatures detect_cpu_features() noexcept;

/// @brief Returns the human-readable badge string for status bars and telemetry.
[[nodiscard]] constexpr std::string_view simd_tier_name(SimdTier tier) noexcept {
    switch (tier) {
        case SimdTier::SCALAR:
            return "Scalar";
        case SimdTier::SSE2:
            return "SSE2";
        case SimdTier::AVX2:
            return "AVX2";
        case SimdTier::NEON:
            return "NEON";
    }
    return "Scalar";
}

}  // namespace uyawa::platform
