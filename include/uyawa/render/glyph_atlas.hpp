// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/render/glyph_atlas.hpp
// Purpose:     Shelf-packed CPU-first R8 master glyph atlas + lazy RGBA8 emoji atlas
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <expected>
#include <span>
#include <unordered_map>
#include <vector>

#include "uyawa/render/font_manager.hpp"

namespace uyawa::render {

inline constexpr std::uint16_t DEFAULT_R8_ATLAS_DIM = 2048U;   // 4 MB R8 master atlas
inline constexpr std::uint16_t DEFAULT_RGBA_ATLAS_DIM = 512U;  // Lazy 1 MB color emoji atlas

struct GlyphKey {
    FontFaceId m_face_id{0};
    GlyphId m_glyph_id{0};
    std::uint16_t m_pixel_size{0};

    [[nodiscard]] constexpr bool operator==(const GlyphKey &) const noexcept = default;
};

struct GlyphKeyHash {
    [[nodiscard]] std::size_t operator()(const GlyphKey &k) const noexcept {
        const std::uint64_t packed = (static_cast<std::uint64_t>(k.m_face_id) << 48U) |
                                     (static_cast<std::uint64_t>(k.m_pixel_size) << 32U) |
                                     static_cast<std::uint64_t>(k.m_glyph_id);
        return static_cast<std::size_t>(packed * 0x9E3779B97F4A7C15ULL);
    }
};

struct AtlasEntry {
    GlyphFormat m_format{GlyphFormat::ALPHA_R8};
    std::uint16_t m_x{0};
    std::uint16_t m_y{0};
    std::uint16_t m_width{0};
    std::uint16_t m_height{0};
    std::int16_t m_bearing_x{0};
    std::int16_t m_bearing_y{0};
    float m_advance_x{0.0F};
};

struct DirtyAtlasStrip {
    std::uint16_t m_y_min{0};
    std::uint16_t m_y_max{0};
    bool m_dirty{false};
};

/// @brief CPU-first shelf-packed glyph atlas shared identically by GPU and SIMD CPU backends.
///
/// GPU backends upload only `DirtyStripR8()` (a few scanlines per frame); SimdCpuBackend
/// reads directly from `PixelsR8()` in system RAM with zero copies.
class GlyphAtlas {
   public:
    explicit GlyphAtlas(std::uint16_t r8_dim = DEFAULT_R8_ATLAS_DIM,
                        std::uint16_t rgba_dim = DEFAULT_RGBA_ATLAS_DIM);
    ~GlyphAtlas() = default;

    GlyphAtlas(const GlyphAtlas &) = delete;
    GlyphAtlas &operator=(const GlyphAtlas &) = delete;
    GlyphAtlas(GlyphAtlas &&) noexcept = default;
    GlyphAtlas &operator=(GlyphAtlas &&) noexcept = default;

    /// @brief Returns cached atlas entry or rasterizes + packs on miss.
    [[nodiscard]] auto GetOrRasterize(const FontManager &fonts, const GlyphKey &key)
        -> std::expected<AtlasEntry, RenderError>;

    /// @brief Clears all packed glyphs and shelves (e.g. after extreme zoom changes).
    void Clear() noexcept;

    [[nodiscard]] std::uint16_t WidthR8() const noexcept { return m_r8_dim; }
    [[nodiscard]] std::uint16_t HeightR8() const noexcept { return m_r8_dim; }
    [[nodiscard]] std::span<const std::uint8_t> PixelsR8() const noexcept { return m_r8_pixels; }
    [[nodiscard]] DirtyAtlasStrip DirtyStripR8() const noexcept { return m_r8_dirty; }
    void ClearDirtyR8() noexcept { m_r8_dirty.m_dirty = false; }

    [[nodiscard]] bool HasColorAtlas() const noexcept { return !m_rgba_pixels.empty(); }
    [[nodiscard]] std::uint16_t WidthRgba() const noexcept { return m_rgba_dim; }
    [[nodiscard]] std::uint16_t HeightRgba() const noexcept { return m_rgba_dim; }
    [[nodiscard]] std::span<const std::uint8_t> PixelsRgba() const noexcept {
        return m_rgba_pixels;
    }
    [[nodiscard]] DirtyAtlasStrip DirtyStripRgba() const noexcept { return m_rgba_dirty; }
    void ClearDirtyRgba() noexcept { m_rgba_dirty.m_dirty = false; }

    [[nodiscard]] std::size_t CachedGlyphCount() const noexcept { return m_entries.size(); }
    [[nodiscard]] std::uint64_t Generation() const noexcept { return m_generation; }
    [[nodiscard]] std::uint64_t RevisionR8() const noexcept { return m_r8_revision; }
    [[nodiscard]] std::uint64_t RevisionRgba() const noexcept { return m_rgba_revision; }

   private:
    struct ShelfPacker {
        std::uint16_t m_cursor_x{1};
        std::uint16_t m_cursor_y{1};
        std::uint16_t m_shelf_height{0};

        void Reset() noexcept {
            m_cursor_x = 1U;
            m_cursor_y = 1U;
            m_shelf_height = 0U;
        }
    };

    [[nodiscard]] bool AllocateRect(ShelfPacker &packer, std::uint16_t atlas_dim, std::uint16_t w,
                                    std::uint16_t h, std::uint16_t &out_x,
                                    std::uint16_t &out_y) noexcept;

    std::uint16_t m_r8_dim{DEFAULT_R8_ATLAS_DIM};
    std::uint16_t m_rgba_dim{DEFAULT_RGBA_ATLAS_DIM};
    std::vector<std::uint8_t> m_r8_pixels;
    std::vector<std::uint8_t> m_rgba_pixels;  // Lazily allocated
    ShelfPacker m_r8_packer;
    ShelfPacker m_rgba_packer;
    DirtyAtlasStrip m_r8_dirty;
    DirtyAtlasStrip m_rgba_dirty;
    std::unordered_map<GlyphKey, AtlasEntry, GlyphKeyHash> m_entries;
    std::uint64_t m_generation{1};
    std::uint64_t m_r8_revision{1};
    std::uint64_t m_rgba_revision{1};
};

}  // namespace uyawa::render
