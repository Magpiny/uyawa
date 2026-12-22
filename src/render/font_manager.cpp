// /////////////////////////////////////////////////////////////////////////////
// Name:        src/render/font_manager.cpp
// Purpose:     RAII FreeType + HarfBuzz font loader, stem darkening, and rasterizer
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/render/font_manager.hpp"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MODULE_H
#include FT_SYNTHESIS_H
#include <hb-ft.h>
#include <hb.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace uyawa::render {

namespace {

struct FaceEntry {
    FT_Face m_ft_face{nullptr};
    hb_font_t *m_hb_font{nullptr};
    std::vector<std::uint8_t> m_owned_memory;  // Keeps in-memory fonts alive for FT_Face

    ~FaceEntry() {
        if (m_hb_font != nullptr) {
            hb_font_destroy(m_hb_font);
        }
        if (m_ft_face != nullptr) {
            FT_Done_Face(m_ft_face);
        }
    }

    FaceEntry() = default;
    FaceEntry(const FaceEntry &) = delete;
    FaceEntry &operator=(const FaceEntry &) = delete;

    FaceEntry(FaceEntry &&other) noexcept
        : m_ft_face(other.m_ft_face),
          m_hb_font(other.m_hb_font),
          m_owned_memory(std::move(other.m_owned_memory)) {
        other.m_ft_face = nullptr;
        other.m_hb_font = nullptr;
    }

    FaceEntry &operator=(FaceEntry &&other) noexcept {
        if (this != &other) {
            if (m_hb_font != nullptr) {
                hb_font_destroy(m_hb_font);
            }
            if (m_ft_face != nullptr) {
                FT_Done_Face(m_ft_face);
            }
            m_ft_face = other.m_ft_face;
            m_hb_font = other.m_hb_font;
            m_owned_memory = std::move(other.m_owned_memory);
            other.m_ft_face = nullptr;
            other.m_hb_font = nullptr;
        }
        return *this;
    }
};

[[nodiscard]] bool configure_face_pixel_size(FT_Face face, std::uint16_t pixel_size) noexcept {
    if (FT_Set_Pixel_Sizes(face, 0U, pixel_size) == 0) {
        return true;
    }
    // Bitmap-only emoji fonts (e.g. CBDT/CBLC) require selecting the nearest fixed strike.
    if (face->num_fixed_sizes > 0) {
        int best_idx = 0;
        int best_diff = std::abs(face->available_sizes[0].height - static_cast<int>(pixel_size));
        for (int i = 1; i < face->num_fixed_sizes; ++i) {
            const int diff =
                std::abs(face->available_sizes[i].height - static_cast<int>(pixel_size));
            if (diff < best_diff) {
                best_diff = diff;
                best_idx = i;
            }
        }
        return FT_Select_Size(face, best_idx) == 0;
    }
    return false;
}

}  // namespace

struct FontManager::Impl {
    FT_Library m_ft_lib{nullptr};
    std::uint16_t m_pixel_size{16U};
    bool m_bold{false};
    bool m_italic{false};
    std::vector<FaceEntry> m_faces;
    FontMetrics m_primary_metrics;

    ~Impl() {
        m_faces.clear();
        if (m_ft_lib != nullptr) {
            FT_Done_FreeType(m_ft_lib);
        }
    }

    void RefreshPrimaryMetrics() noexcept {
        if (m_faces.empty() || m_faces[0].m_ft_face == nullptr) {
            return;
        }
        FT_Face face = m_faces[0].m_ft_face;
        const auto &metrics = face->size->metrics;

        m_primary_metrics.m_ascender = static_cast<float>(metrics.ascender) / 64.0F;
        m_primary_metrics.m_descender = static_cast<float>(metrics.descender) / 64.0F;
        m_primary_metrics.m_line_height = std::ceil(static_cast<float>(metrics.height) / 64.0F);
        if (m_primary_metrics.m_line_height < 1.0F) {
            m_primary_metrics.m_line_height = static_cast<float>(m_pixel_size);
        }

        // Measure 'M' advance for deterministic monospace cell width.
        const FT_UInt m_glyph = FT_Get_Char_Index(face, 'M');
        if (m_glyph != 0U && FT_Load_Glyph(face, m_glyph, FT_LOAD_DEFAULT) == 0) {
            m_primary_metrics.m_cell_width =
                std::round(static_cast<float>(face->glyph->advance.x) / 64.0F);
        } else {
            m_primary_metrics.m_cell_width =
                std::round(static_cast<float>(metrics.max_advance) / 64.0F);
        }
        if (m_primary_metrics.m_cell_width < 1.0F) {
            m_primary_metrics.m_cell_width = static_cast<float>(m_pixel_size) * 0.6F;
        }
    }
};

FontManager::FontManager() : m_impl(std::make_unique<Impl>()) {}
FontManager::~FontManager() = default;
FontManager::FontManager(FontManager &&) noexcept = default;
FontManager &FontManager::operator=(FontManager &&) noexcept = default;

auto FontManager::Create() -> std::expected<FontManager, RenderError> {
    FontManager mgr;
    if (FT_Init_FreeType(&mgr.m_impl->m_ft_lib) != 0) {
        return std::unexpected(RenderError::FREETYPE_INIT_FAILED);
    }

    // Keep stem darkening disabled by default so Regular fonts render at true Regular weight.
    FT_Bool no_stem_darkening = 1;
    (void)FT_Property_Set(mgr.m_impl->m_ft_lib, "cff", "no-stem-darkening", &no_stem_darkening);
    (void)FT_Property_Set(mgr.m_impl->m_ft_lib, "autofitter", "no-stem-darkening",
                          &no_stem_darkening);
    return mgr;
}

auto FontManager::LoadFaceFromFile(const std::filesystem::path &font_path, std::uint16_t pixel_size)
    -> std::expected<FontFaceId, RenderError> {
    FaceEntry entry;
    const std::string utf8_path = font_path.string();
    if (FT_New_Face(m_impl->m_ft_lib, utf8_path.c_str(), 0, &entry.m_ft_face) != 0) {
        return std::unexpected(RenderError::FONT_LOAD_FAILED);
    }
    if (!configure_face_pixel_size(entry.m_ft_face, pixel_size)) {
        return std::unexpected(RenderError::FONT_LOAD_FAILED);
    }

    entry.m_hb_font = hb_ft_font_create_referenced(entry.m_ft_face);
    if (entry.m_hb_font == nullptr) {
        return std::unexpected(RenderError::FONT_LOAD_FAILED);
    }

    m_impl->m_pixel_size = pixel_size;
    const auto id = static_cast<FontFaceId>(m_impl->m_faces.size());
    m_impl->m_faces.push_back(std::move(entry));
    if (id == 0U) {
        m_impl->RefreshPrimaryMetrics();
    }
    return id;
}

auto FontManager::LoadFaceFromMemory(std::span<const std::uint8_t> bytes, std::uint16_t pixel_size)
    -> std::expected<FontFaceId, RenderError> {
    if (bytes.empty()) {
        return std::unexpected(RenderError::FONT_LOAD_FAILED);
    }

    FaceEntry entry;
    entry.m_owned_memory.assign(bytes.begin(), bytes.end());
    if (FT_New_Memory_Face(m_impl->m_ft_lib, entry.m_owned_memory.data(),
                           static_cast<FT_Long>(entry.m_owned_memory.size()), 0,
                           &entry.m_ft_face) != 0) {
        return std::unexpected(RenderError::FONT_LOAD_FAILED);
    }
    if (!configure_face_pixel_size(entry.m_ft_face, pixel_size)) {
        return std::unexpected(RenderError::FONT_LOAD_FAILED);
    }

    entry.m_hb_font = hb_ft_font_create_referenced(entry.m_ft_face);
    if (entry.m_hb_font == nullptr) {
        return std::unexpected(RenderError::FONT_LOAD_FAILED);
    }

    m_impl->m_pixel_size = pixel_size;
    const auto id = static_cast<FontFaceId>(m_impl->m_faces.size());
    m_impl->m_faces.push_back(std::move(entry));
    if (id == 0U) {
        m_impl->RefreshPrimaryMetrics();
    }
    return id;
}

auto FontManager::SetPixelSize(std::uint16_t pixel_size) -> std::expected<void, RenderError> {
    if (pixel_size == 0U) {
        return std::unexpected(RenderError::FONT_LOAD_FAILED);
    }
    m_impl->m_pixel_size = pixel_size;
    for (auto &entry : m_impl->m_faces) {
        if (!configure_face_pixel_size(entry.m_ft_face, pixel_size)) {
            return std::unexpected(RenderError::FONT_LOAD_FAILED);
        }
        hb_ft_font_changed(entry.m_hb_font);
    }
    m_impl->RefreshPrimaryMetrics();
    return {};
}

std::uint16_t FontManager::PixelSize() const noexcept {
    return m_impl->m_pixel_size;
}

void FontManager::SetStyle(bool bold, bool italic) noexcept {
    m_impl->m_bold = bold;
    m_impl->m_italic = italic;
}

bool FontManager::IsBold() const noexcept {
    return m_impl->m_bold;
}

bool FontManager::IsItalic() const noexcept {
    return m_impl->m_italic;
}

std::size_t FontManager::FaceCount() const noexcept {
    return m_impl->m_faces.size();
}

FontMetrics FontManager::PrimaryMetrics() const noexcept {
    return m_impl->m_primary_metrics;
}

FontFaceId FontManager::ResolveFaceForCodepoint(std::uint32_t codepoint) const noexcept {
    for (std::size_t i = 0; i < m_impl->m_faces.size(); ++i) {
        if (FT_Get_Char_Index(m_impl->m_faces[i].m_ft_face, codepoint) != 0U) {
            return static_cast<FontFaceId>(i);
        }
    }
    return 0U;
}

GlyphId FontManager::ResolveGlyphId(FontFaceId face_id, std::uint32_t codepoint) const noexcept {
    if (face_id >= m_impl->m_faces.size() || m_impl->m_faces[face_id].m_ft_face == nullptr) {
        return 0U;
    }
    return static_cast<GlyphId>(FT_Get_Char_Index(m_impl->m_faces[face_id].m_ft_face, codepoint));
}

hb_font_t *FontManager::GetHarfBuzzFont(FontFaceId face_id) const noexcept {
    if (face_id >= m_impl->m_faces.size()) {
        return nullptr;
    }
    return m_impl->m_faces[face_id].m_hb_font;
}

auto FontManager::RasterizeGlyph(FontFaceId face_id, GlyphId glyph_id) const
    -> std::expected<RasterizedGlyph, RenderError> {
    if (face_id >= m_impl->m_faces.size()) {
        return std::unexpected(RenderError::INVALID_FACE_ID);
    }

    FT_Face face = m_impl->m_faces[face_id].m_ft_face;
    const bool apply_style = (m_impl->m_bold || m_impl->m_italic);
    const FT_Int32 load_flags = apply_style
                                    ? (FT_LOAD_TARGET_LIGHT | FT_LOAD_COLOR)
                                    : (FT_LOAD_RENDER | FT_LOAD_TARGET_LIGHT | FT_LOAD_COLOR);
    if (FT_Load_Glyph(face, glyph_id, load_flags) != 0) {
        return std::unexpected(RenderError::GLYPH_RASTERIZE_FAILED);
    }

    const FT_GlyphSlot slot = face->glyph;
    if (apply_style) {
        if (m_impl->m_italic && slot->format == FT_GLYPH_FORMAT_OUTLINE) {
            FT_GlyphSlot_Oblique(slot);
        }
        if (m_impl->m_bold && slot->format == FT_GLYPH_FORMAT_OUTLINE) {
            FT_GlyphSlot_Embolden(slot);
        }
        if (slot->format != FT_GLYPH_FORMAT_BITMAP &&
            FT_Render_Glyph(slot, FT_RENDER_MODE_LIGHT) != 0) {
            return std::unexpected(RenderError::GLYPH_RASTERIZE_FAILED);
        }
    }
    const FT_Bitmap &bmp = slot->bitmap;

    RasterizedGlyph out;
    out.m_width = static_cast<std::uint16_t>(bmp.width);
    out.m_height = static_cast<std::uint16_t>(bmp.rows);
    out.m_bearing_x = static_cast<std::int16_t>(slot->bitmap_left);
    out.m_bearing_y = static_cast<std::int16_t>(slot->bitmap_top);
    out.m_advance_x = static_cast<float>(slot->advance.x) / 64.0F;

    if (out.m_width == 0U || out.m_height == 0U) {
        out.m_format = GlyphFormat::ALPHA_R8;
        return out;
    }

    const int pitch = std::abs(bmp.pitch);
    if (bmp.pixel_mode == FT_PIXEL_MODE_BGRA) {
        out.m_format = GlyphFormat::COLOR_RGBA8;
        out.m_pixels.resize(static_cast<std::size_t>(out.m_width) * out.m_height * 4U);
        for (std::uint16_t row = 0U; row < out.m_height; ++row) {
            const auto *src =
                bmp.buffer + (static_cast<std::size_t>(row) * static_cast<std::size_t>(pitch));
            auto *dst = out.m_pixels.data() + (static_cast<std::size_t>(row) * out.m_width * 4U);
            for (std::uint16_t col = 0U; col < out.m_width; ++col) {
                dst[(col * 4U) + 0U] = src[(col * 4U) + 2U];  // R
                dst[(col * 4U) + 1U] = src[(col * 4U) + 1U];  // G
                dst[(col * 4U) + 2U] = src[(col * 4U) + 0U];  // B
                dst[(col * 4U) + 3U] = src[(col * 4U) + 3U];  // A
            }
        }
    } else {
        out.m_format = GlyphFormat::ALPHA_R8;
        out.m_pixels.resize(static_cast<std::size_t>(out.m_width) * out.m_height);
        for (std::uint16_t row = 0U; row < out.m_height; ++row) {
            const auto *src =
                bmp.buffer + (static_cast<std::size_t>(row) * static_cast<std::size_t>(pitch));
            auto *dst = out.m_pixels.data() + (static_cast<std::size_t>(row) * out.m_width);
            std::memcpy(dst, src, out.m_width);
        }
    }
    return out;
}

}  // namespace uyawa::render
