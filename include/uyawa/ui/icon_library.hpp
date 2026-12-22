// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/icon_library.hpp
// Purpose:     Crisp MDL v2.0 vector SVG icon set with dynamic Tulivu tinting
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/bmpbndl.h>
#include <wx/gdicmn.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace uyawa::ui {

enum class UiIconId : std::uint8_t {
    APP_LOGO,
    APP_LOGO_CHROME,
    FILE_NEW,
    FILE_OPEN,
    FOLDER,
    FOLDER_OPEN,
    FILE_CODE,
    FILE_TEXT,
    FILE_MARKDOWN,
    FILE_IMAGE,
    SAVE,
    SEARCH,
    PALETTE,
    SIDEBAR,
    LAYOUT_RESET,
    SETTINGS,
    INFO,
    ERROR_CIRCLE,
    WARNING_TRIANGLE,
    CHEVRON_RIGHT,
    CHEVRON_DOWN,
    DEBUG_BUG
};

/// @brief Returns raw SVG source for `id` (using `currentColor` for UI icons).
[[nodiscard]] std::string_view get_ui_icon_svg(UiIconId id) noexcept;

/// @brief Renders a HiDPI-crisp wxBitmapBundle tinted to `rgb24` at `logical_size_dip`.
[[nodiscard]] wxBitmapBundle render_tinted_svg(UiIconId id, std::uint32_t rgb24,
                                               wxSize logical_size_dip);

/// @brief Resolves a programming language / dev file icon stem (e.g. "cmake", "git", "cpp")
/// for `path`, or returns empty string if no specialized PL icon applies.
[[nodiscard]] std::string resolve_pl_icon_name(const std::filesystem::path &path);

/// @brief Dynamically loads a crisp SVG icon from `assets/icons/pl-icons/` for `path`
/// (with in-memory caching), falling back to tinted generic UI icons if not found.
[[nodiscard]] wxBitmapBundle load_pl_icon_for_path(const std::filesystem::path &path,
                                                   std::uint32_t fallback_rgb24,
                                                   wxSize logical_size_dip);

}  // namespace uyawa::ui
