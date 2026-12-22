// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/image_canvas.cpp
// Purpose:     Baked-in native Photo & SVG Image Viewer canvas implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/image_canvas.hpp"

#include <wx/dcbuffer.h>
#include <wx/log.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>

#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

namespace {

[[nodiscard]] std::string lower_ext(const std::filesystem::path &p) {
    std::string ext = p.extension().string();
    for (char &ch : ext) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return ext;
}

}  // namespace

bool is_supported_image_file(const std::filesystem::path &path) {
    const std::string ext = lower_ext(path);
    return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".webp" || ext == ".svg" ||
           ext == ".bmp" || ext == ".gif" || ext == ".ico";
}

ImageCanvas::ImageCanvas(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                         const std::filesystem::path &image_path)
    : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
      m_registry(&registry),
      m_path(image_path) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    LoadImageFile();

    Bind(wxEVT_PAINT, &ImageCanvas::OnPaint, this);
    Bind(wxEVT_SIZE, &ImageCanvas::OnSize, this);
    Bind(wxEVT_MOUSEWHEEL, &ImageCanvas::OnMouseWheel, this);
    Bind(wxEVT_LEFT_DOWN, &ImageCanvas::OnLeftDown, this);
    Bind(wxEVT_LEFT_DCLICK, &ImageCanvas::OnLeftDClick, this);
    Bind(wxEVT_MOTION, &ImageCanvas::OnMouseMove, this);
    Bind(wxEVT_LEFT_UP, &ImageCanvas::OnLeftUp, this);
}

void ImageCanvas::LoadImageFile() {
    m_loaded = false;
    m_is_svg = (lower_ext(m_path) == ".svg");
    if (m_is_svg) {
        m_svg_bundle =
            wxBitmapBundle::FromSVGFile(wxString::FromUTF8(m_path.string()), wxSize(512, 512));
        if (m_svg_bundle.IsOk()) {
            const wxSize def_sz = m_svg_bundle.GetDefaultSize();
            m_natural_w = std::max(1, def_sz.GetWidth());
            m_natural_h = std::max(1, def_sz.GetHeight());
            m_loaded = true;
        }
    } else {
        wxLogNull suppress_wx_log;
        if (m_raster_image.LoadFile(wxString::FromUTF8(m_path.string())) && m_raster_image.IsOk()) {
            m_natural_w = m_raster_image.GetWidth();
            m_natural_h = m_raster_image.GetHeight();
            m_loaded = true;
        }
    }
}

void ImageCanvas::ApplyTheme() {
    Refresh(false);
}

void ImageCanvas::ResetFit() {
    m_fit_to_view = true;
    m_pan_x = 0.0;
    m_pan_y = 0.0;
    Refresh(false);
}

void ImageCanvas::SetActualSize() {
    m_fit_to_view = false;
    m_zoom = 1.0;
    m_pan_x = 0.0;
    m_pan_y = 0.0;
    Refresh(false);
}

double ImageCanvas::EffectiveZoom(wxSize client) const {
    if (!m_loaded || m_natural_w <= 0 || m_natural_h <= 0) {
        return 1.0;
    }
    if (!m_fit_to_view) {
        return m_zoom;
    }
    const double pad = static_cast<double>(FromDIP(48));
    const double avail_w = std::max(32.0, static_cast<double>(client.GetWidth()) - pad);
    const double avail_h = std::max(32.0, static_cast<double>(client.GetHeight()) - pad);
    return std::min({1.0, avail_w / static_cast<double>(m_natural_w),
                     avail_h / static_cast<double>(m_natural_h)});
}

void ImageCanvas::OnPaint(wxPaintEvent & /*evt*/) {
    wxAutoBufferedPaintDC dc(this);
    const wxSize sz = GetClientSize();
    const auto &ui = m_registry->Active().m_ui;

    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(to_wx_colour(ui.m_canvas)));
    dc.DrawRectangle(wxRect(sz));

    if (!m_loaded) {
        dc.SetTextForeground(to_wx_colour(ui.m_text_muted));
        const wxString msg =
            "Could not load image: " + wxString::FromUTF8(m_path.filename().string());
        const wxSize ext = dc.GetTextExtent(msg);
        dc.DrawText(msg, (sz.GetWidth() - ext.GetWidth()) / 2,
                    (sz.GetHeight() - ext.GetHeight()) / 2);
        return;
    }

    const double zoom = EffectiveZoom(sz);
    const int draw_w = std::max(1, static_cast<int>(std::lround(m_natural_w * zoom)));
    const int draw_h = std::max(1, static_cast<int>(std::lround(m_natural_h * zoom)));
    const int x = ((sz.GetWidth() - draw_w) / 2) + static_cast<int>(std::lround(m_pan_x));
    const int y = ((sz.GetHeight() - draw_h) / 2) + static_cast<int>(std::lround(m_pan_y));

    // MDL transparency checkerboard behind image bounds.
    const int tile = FromDIP(12);
    const wxBrush b_even(to_wx_colour(ui.m_surface));
    const wxBrush b_odd(to_wx_colour(ui.m_sunken));
    dc.SetClippingRegion(x, y, draw_w, draw_h);
    for (int ty = y; ty < y + draw_h; ty += tile) {
        const int row_idx = (ty - y) / tile;
        for (int tx = x; tx < x + draw_w; tx += tile) {
            const int col_idx = (tx - x) / tile;
            dc.SetBrush(((row_idx + col_idx) % 2 == 0) ? b_even : b_odd);
            dc.DrawRectangle(tx, ty, tile, tile);
        }
    }
    dc.DestroyClippingRegion();

    if (m_is_svg) {
        const wxBitmap bmp = m_svg_bundle.GetBitmap(wxSize(draw_w, draw_h));
        if (bmp.IsOk()) {
            dc.DrawBitmap(bmp, x, y, true);
        }
    } else if (m_raster_image.IsOk()) {
        const wxImage scaled = m_raster_image.Scale(draw_w, draw_h, wxIMAGE_QUALITY_BILINEAR);
        dc.DrawBitmap(wxBitmap(scaled), x, y, true);
    }

    // Subtle 1px frame border around image.
    dc.SetBrush(*wxTRANSPARENT_BRUSH);
    dc.SetPen(wxPen(to_wx_colour(ui.m_border_strong), 1));
    dc.DrawRectangle(x, y, draw_w, draw_h);

    // Floating MDL HUD pill at bottom-right.
    const std::string hud =
        std::format("{} × {}  |  {}%  |  Scroll: Zoom · Dbl-Click: Fit/1:1", m_natural_w,
                    m_natural_h, static_cast<int>(std::lround(zoom * 100.0)));
    wxFont hud_font = GetFont();
    hud_font.SetFractionalPointSize(8.5);
    dc.SetFont(hud_font);
    const wxString hud_ws = wxString::FromUTF8(hud);
    const wxSize hud_ext = dc.GetTextExtent(hud_ws);
    const int h_pad = FromDIP(10);
    const int v_pad = FromDIP(5);
    const int pill_w = hud_ext.GetWidth() + (h_pad * 2);
    const int pill_h = hud_ext.GetHeight() + (v_pad * 2);
    const int pill_x = sz.GetWidth() - pill_w - FromDIP(12);
    const int pill_y = sz.GetHeight() - pill_h - FromDIP(12);

    dc.SetPen(wxPen(to_wx_colour(ui.m_border), 1));
    dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface_elev)));
    dc.DrawRoundedRectangle(pill_x, pill_y, pill_w, pill_h,
                            static_cast<double>(FromDIP(uyawa::theme::radius::SM)));
    dc.SetTextForeground(to_wx_colour(ui.m_text_muted));
    dc.DrawText(hud_ws, pill_x + h_pad, pill_y + v_pad);
}

void ImageCanvas::OnSize(wxSizeEvent &evt) {
    Refresh(false);
    evt.Skip();
}

void ImageCanvas::OnMouseWheel(wxMouseEvent &evt) {
    if (!m_loaded) {
        return;
    }
    const double cur = EffectiveZoom(GetClientSize());
    m_fit_to_view = false;
    const double factor = (evt.GetWheelRotation() > 0) ? 1.15 : (1.0 / 1.15);
    m_zoom = std::clamp(cur * factor, 0.10, 8.0);
    Refresh(false);
}

void ImageCanvas::OnLeftDown(wxMouseEvent &evt) {
    SetFocus();
    m_dragging = true;
    m_drag_start = evt.GetPosition();
    m_drag_pan_start_x = m_pan_x;
    m_drag_pan_start_y = m_pan_y;
    CaptureMouse();
}

void ImageCanvas::OnLeftDClick(wxMouseEvent & /*evt*/) {
    if (m_fit_to_view) {
        SetActualSize();
    } else {
        ResetFit();
    }
}

void ImageCanvas::OnMouseMove(wxMouseEvent &evt) {
    if (!m_dragging || !evt.Dragging()) {
        return;
    }
    const wxPoint delta = evt.GetPosition() - m_drag_start;
    m_pan_x = m_drag_pan_start_x + static_cast<double>(delta.x);
    m_pan_y = m_drag_pan_start_y + static_cast<double>(delta.y);
    Refresh(false);
}

void ImageCanvas::OnLeftUp(wxMouseEvent & /*evt*/) {
    if (m_dragging) {
        m_dragging = false;
        if (HasCapture()) {
            ReleaseMouse();
        }
    }
}

}  // namespace uyawa::ui
