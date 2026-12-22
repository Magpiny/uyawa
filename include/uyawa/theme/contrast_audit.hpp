// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/theme/contrast_audit.hpp
// Purpose:     WCAG 2.2 luminance ratio & APCA Lc perceptual contrast verifiers
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace uyawa::theme {

[[nodiscard]] inline double srgb_channel_to_linear(std::uint8_t c) noexcept {
    const double s = static_cast<double>(c) / 255.0;
    return (s <= 0.04045) ? (s / 12.92) : std::pow((s + 0.055) / 1.055, 2.4);
}

[[nodiscard]] inline double relative_luminance(std::uint32_t rgb24) noexcept {
    const auto r = static_cast<std::uint8_t>((rgb24 >> 16U) & 0xFFU);
    const auto g = static_cast<std::uint8_t>((rgb24 >> 8U) & 0xFFU);
    const auto b = static_cast<std::uint8_t>(rgb24 & 0xFFU);
    return (0.2126 * srgb_channel_to_linear(r)) + (0.7152 * srgb_channel_to_linear(g)) +
           (0.0722 * srgb_channel_to_linear(b));
}

/// @brief Computes WCAG 2.2 luminance contrast ratio in [1.0, 21.0].
[[nodiscard]] inline double wcag_contrast_ratio(std::uint32_t fg_rgb,
                                                std::uint32_t bg_rgb) noexcept {
    const double l1 = relative_luminance(fg_rgb);
    const double l2 = relative_luminance(bg_rgb);
    const double hi = std::max(l1, l2);
    const double lo = std::min(l1, l2);
    return (hi + 0.05) / (lo + 0.05);
}

/// @brief Computes APCA-W3 0.0.98G-4g perceptual lightness contrast |Lc| (target >= 75 for body).
[[nodiscard]] inline double apca_contrast_abs_lc(std::uint32_t text_rgb,
                                                 std::uint32_t bg_rgb) noexcept {
    auto apca_y = [](std::uint32_t rgb) {
        const double r = std::pow(static_cast<double>((rgb >> 16U) & 0xFFU) / 255.0, 2.4);
        const double g = std::pow(static_cast<double>((rgb >> 8U) & 0xFFU) / 255.0, 2.4);
        const double b = std::pow(static_cast<double>(rgb & 0xFFU) / 255.0, 2.4);
        double y = (0.2126729 * r) + (0.7151522 * g) + (0.0721750 * b);
        if (y < 0.022) {
            y += std::pow(0.022 - y, 1.414);
        }
        return y;
    };

    const double yt = apca_y(text_rgb);
    const double yb = apca_y(bg_rgb);
    if (std::abs(yb - yt) < 0.0005) {
        return 0.0;
    }

    double sapc = 0.0;
    if (yb > yt) {
        sapc = (std::pow(yb, 0.56) - std::pow(yt, 0.57)) * 1.14;
        return sapc < 0.1 ? 0.0 : (sapc - 0.027) * 100.0;
    }
    sapc = (std::pow(yb, 0.65) - std::pow(yt, 0.62)) * 1.14;
    return std::abs(sapc) < 0.1 ? 0.0 : std::abs((sapc + 0.027) * 100.0);
}

}  // namespace uyawa::theme
