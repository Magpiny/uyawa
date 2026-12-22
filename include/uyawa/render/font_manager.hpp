// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/render/font_manager.hpp
// Purpose:     RAII FreeType + HarfBuzz font loader, fallback chain, and rasterizer
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

struct hb_font_t;

namespace uyawa::render {

using FontFaceId = std::uint16_t;
using GlyphId = std::uint32_t;

enum class RenderError : std::uint8_t {
    FREETYPE_INIT_FAILED,
    FONT_LOAD_FAILED,
    INVALID_FACE_ID,
    GLYPH_RASTERIZE_FAILED,
    ATLAS_GLYPH_TOO_LARGE,
    BACKEND_INIT_FAILED
};

enum class GlyphFormat : std::uint8_t {
    ALPHA_R8,    // Single-channel stem-darkened grayscale coverage
    COLOR_RGBA8  // Pre-multiplied RGBA8 color emoji bitmap
};

struct FontMetrics {
    float m_cell_width{8.0F};
    float m_line_height{16.0F};
    float m_ascender{12.0F};
    float m_descender{-4.0F};
    float m_underline_position{-2.0F};
    float m_underline_thickness{1.0F};
};

struct RasterizedGlyph {
    GlyphFormat m_format{GlyphFormat::ALPHA_R8};
    std::uint16_t m_width{0};
    std::uint16_t m_height{0};
    std::int16_t m_bearing_x{0};
    std::int16_t m_bearing_y{0};
    float m_advance_x{0.0F};
    std::vector<std::uint8_t> m_pixels;  // R8 (w*h) or RGBA8 (w*h*4)
};

/// @brief Owns FreeType library state, loaded font faces, fallback chain, and HarfBuzz fonts.
///
/// Enables FreeType CFF/auto-hinter stem darkening and physical HiDPI pixel sizing so GPU
/// and SIMD CPU backends render 100% pixel-identical typography.
class FontManager {
   public:
    FontManager();
    ~FontManager();

    FontManager(const FontManager &) = delete;
    FontManager &operator=(const FontManager &) = delete;
    FontManager(FontManager &&) noexcept;
    FontManager &operator=(FontManager &&) noexcept;

    [[nodiscard]] static auto Create() -> std::expected<FontManager, RenderError>;

    /// @brief Loads a TrueType/OpenType font file and appends it to the fallback chain.
    [[nodiscard]] auto LoadFaceFromFile(const std::filesystem::path &font_path,
                                        std::uint16_t pixel_size)
        -> std::expected<FontFaceId, RenderError>;

    /// @brief Loads a font from an in-memory byte buffer (kept alive by FontManager).
    [[nodiscard]] auto LoadFaceFromMemory(std::span<const std::uint8_t> bytes,
                                          std::uint16_t pixel_size)
        -> std::expected<FontFaceId, RenderError>;

    /// @brief Updates physical pixel size across all loaded faces (e.g. HiDPI scale or zoom).
    [[nodiscard]] auto SetPixelSize(std::uint16_t pixel_size) -> std::expected<void, RenderError>;

    /// @brief Configures optional synthetic Bold and Italic rendering (off by default).
    void SetStyle(bool bold, bool italic) noexcept;
    [[nodiscard]] bool IsBold() const noexcept;
    [[nodiscard]] bool IsItalic() const noexcept;

    [[nodiscard]] std::uint16_t PixelSize() const noexcept;
    [[nodiscard]] std::size_t FaceCount() const noexcept;
    [[nodiscard]] FontMetrics PrimaryMetrics() const noexcept;

    /// @brief Resolves which loaded face in the fallback chain contains `codepoint`.
    [[nodiscard]] FontFaceId ResolveFaceForCodepoint(std::uint32_t codepoint) const noexcept;

    /// @brief Resolves the nominal GlyphId for `codepoint` in `face_id` (0 if missing).
    [[nodiscard]] GlyphId ResolveGlyphId(FontFaceId face_id,
                                         std::uint32_t codepoint) const noexcept;

    /// @brief Returns the HarfBuzz font handle for a loaded face (non-owning observer).
    [[nodiscard]] hb_font_t *GetHarfBuzzFont(FontFaceId face_id) const noexcept;

    /// @brief Rasterizes a single glyph into R8 (or RGBA8 for color emoji) pixels.
    [[nodiscard]] auto RasterizeGlyph(FontFaceId face_id, GlyphId glyph_id) const
        -> std::expected<RasterizedGlyph, RenderError>;

   private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

}  // namespace uyawa::render
