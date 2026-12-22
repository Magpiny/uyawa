// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/wx_color_bridge.hpp
// Purpose:     Helpers converting MDL 0xRRGGBB tokens into wxColour values
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/colour.h>

#include <cstdint>

namespace uyawa::ui {

[[nodiscard]] inline wxColour to_wx_colour(std::uint32_t rgb24,
                                           std::uint8_t alpha = 255U) noexcept {
    return wxColour(static_cast<unsigned char>((rgb24 >> 16U) & 0xFFU),
                    static_cast<unsigned char>((rgb24 >> 8U) & 0xFFU),
                    static_cast<unsigned char>(rgb24 & 0xFFU), static_cast<unsigned char>(alpha));
}

}  // namespace uyawa::ui
