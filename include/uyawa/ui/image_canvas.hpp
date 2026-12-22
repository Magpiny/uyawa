// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/image_canvas.hpp
// Purpose:     Baked-in native Photo & SVG Image Viewer canvas (zoom & pan)
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/bmpbndl.h>
#include <wx/image.h>
#include <wx/window.h>

#include <filesystem>
#include <string>

#include "uyawa/theme/theme_registry.hpp"

namespace uyawa::ui {

/// @brief Returns true if `path` has a supported raster or SVG image extension.
[[nodiscard]] bool is_supported_image_file(const std::filesystem::path &path);

/// @brief Baked-in native photo & vector SVG viewer with zoom, drag-pan & checkerboard backdrop.
class ImageCanvas final : public wxWindow {
   public:
    ImageCanvas(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                const std::filesystem::path &image_path);
    ~ImageCanvas() override = default;

    void ApplyTheme();
    void ResetFit();
    void SetActualSize();

    [[nodiscard]] const std::filesystem::path &FilePath() const noexcept { return m_path; }
    [[nodiscard]] bool IsLoaded() const noexcept { return m_loaded; }
    [[nodiscard]] int NaturalWidth() const noexcept { return m_natural_w; }
    [[nodiscard]] int NaturalHeight() const noexcept { return m_natural_h; }

   private:
    void LoadImageFile();
    [[nodiscard]] double EffectiveZoom(wxSize client) const;

    void OnPaint(wxPaintEvent &evt);
    void OnSize(wxSizeEvent &evt);
    void OnMouseWheel(wxMouseEvent &evt);
    void OnLeftDown(wxMouseEvent &evt);
    void OnLeftDClick(wxMouseEvent &evt);
    void OnMouseMove(wxMouseEvent &evt);
    void OnLeftUp(wxMouseEvent &evt);

    const uyawa::theme::ThemeRegistry *m_registry{nullptr};
    std::filesystem::path m_path;
    bool m_is_svg{false};
    bool m_loaded{false};
    wxImage m_raster_image;
    wxBitmapBundle m_svg_bundle;
    int m_natural_w{0};
    int m_natural_h{0};
    bool m_fit_to_view{true};
    double m_zoom{1.0};
    double m_pan_x{0.0};
    double m_pan_y{0.0};
    bool m_dragging{false};
    wxPoint m_drag_start;
    double m_drag_pan_start_x{0.0};
    double m_drag_pan_start_y{0.0};
};

}  // namespace uyawa::ui
