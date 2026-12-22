// /////////////////////////////////////////////////////////////////////////////
// Name:        src/render/glyph_atlas.cpp
// Purpose:     Shelf-packed CPU-first R8 master glyph atlas + lazy RGBA8 emoji atlas
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/render/glyph_atlas.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace uyawa::render {

namespace {

constexpr std::uint16_t GLYPH_PADDING = 1U;

void expand_dirty_strip(DirtyAtlasStrip &strip, std::uint16_t y_min, std::uint16_t y_max) noexcept {
    if (!strip.m_dirty) {
        strip.m_y_min = y_min;
        strip.m_y_max = y_max;
        strip.m_dirty = true;
    } else {
        strip.m_y_min = std::min(strip.m_y_min, y_min);
        strip.m_y_max = std::max(strip.m_y_max, y_max);
    }
}

}  // namespace

GlyphAtlas::GlyphAtlas(std::uint16_t r8_dim, std::uint16_t rgba_dim)
    : m_r8_dim(r8_dim), m_rgba_dim(rgba_dim) {
    if (r8_dim < 64U || rgba_dim < 64U) {
        throw std::invalid_argument("GlyphAtlas: atlas dimensions must be at least 64x64");
    }
    m_r8_pixels.assign(static_cast<std::size_t>(m_r8_dim) * m_r8_dim, 0U);
}

void GlyphAtlas::Clear() noexcept {
    std::fill(m_r8_pixels.begin(), m_r8_pixels.end(), static_cast<std::uint8_t>(0U));
    if (!m_rgba_pixels.empty()) {
        std::fill(m_rgba_pixels.begin(), m_rgba_pixels.end(), static_cast<std::uint8_t>(0U));
    }
    m_r8_packer.Reset();
    m_rgba_packer.Reset();
    m_entries.clear();
    m_r8_dirty = DirtyAtlasStrip{0U, m_r8_dim, true};
    m_rgba_dirty = DirtyAtlasStrip{0U, m_rgba_dim, !m_rgba_pixels.empty()};
    ++m_generation;
    ++m_r8_revision;
    ++m_rgba_revision;
}

bool GlyphAtlas::AllocateRect(ShelfPacker &packer, std::uint16_t atlas_dim, std::uint16_t w,
                              std::uint16_t h, std::uint16_t &out_x,
                              std::uint16_t &out_y) noexcept {
    const std::uint32_t padded_w = static_cast<std::uint32_t>(w) + GLYPH_PADDING;
    const std::uint32_t padded_h = static_cast<std::uint32_t>(h) + GLYPH_PADDING;

    if (padded_w + 1U > atlas_dim || padded_h + 1U > atlas_dim) {
        return false;
    }

    if (static_cast<std::uint32_t>(packer.m_cursor_x) + padded_w > atlas_dim) {
        packer.m_cursor_x = 1U;
        packer.m_cursor_y = static_cast<std::uint16_t>(packer.m_cursor_y + packer.m_shelf_height);
        packer.m_shelf_height = 0U;
    }

    if (static_cast<std::uint32_t>(packer.m_cursor_y) + padded_h > atlas_dim) {
        return false;
    }

    out_x = packer.m_cursor_x;
    out_y = packer.m_cursor_y;
    packer.m_cursor_x = static_cast<std::uint16_t>(packer.m_cursor_x + padded_w);
    packer.m_shelf_height = std::max(packer.m_shelf_height, static_cast<std::uint16_t>(padded_h));
    return true;
}

auto GlyphAtlas::GetOrRasterize(const FontManager &fonts, const GlyphKey &key)
    -> std::expected<AtlasEntry, RenderError> {
    if (const auto it = m_entries.find(key); it != m_entries.end()) {
        return it->second;
    }

    auto raster = fonts.RasterizeGlyph(key.m_face_id, key.m_glyph_id);
    if (!raster) {
        return std::unexpected(raster.error());
    }

    AtlasEntry entry;
    entry.m_format = raster->m_format;
    entry.m_width = raster->m_width;
    entry.m_height = raster->m_height;
    entry.m_bearing_x = raster->m_bearing_x;
    entry.m_bearing_y = raster->m_bearing_y;
    entry.m_advance_x = raster->m_advance_x;

    // Whitespace glyphs (space, tab) have 0x0 bitmaps and occupy zero atlas space.
    if (entry.m_width == 0U || entry.m_height == 0U) {
        m_entries.emplace(key, entry);
        return entry;
    }

    if (entry.m_format == GlyphFormat::ALPHA_R8) {
        if (!AllocateRect(m_r8_packer, m_r8_dim, entry.m_width, entry.m_height, entry.m_x,
                          entry.m_y)) {
            Clear();
            if (!AllocateRect(m_r8_packer, m_r8_dim, entry.m_width, entry.m_height, entry.m_x,
                              entry.m_y)) {
                return std::unexpected(RenderError::ATLAS_GLYPH_TOO_LARGE);
            }
        }
        for (std::uint16_t row = 0U; row < entry.m_height; ++row) {
            const auto *src =
                raster->m_pixels.data() + (static_cast<std::size_t>(row) * entry.m_width);
            auto *dst = m_r8_pixels.data() +
                        (static_cast<std::size_t>(entry.m_y + row) * m_r8_dim) + entry.m_x;
            std::memcpy(dst, src, entry.m_width);
        }
        expand_dirty_strip(m_r8_dirty, entry.m_y,
                           static_cast<std::uint16_t>(entry.m_y + entry.m_height));
        ++m_r8_revision;
    } else {
        if (m_rgba_pixels.empty()) {
            m_rgba_pixels.assign(static_cast<std::size_t>(m_rgba_dim) * m_rgba_dim * 4U, 0U);
        }
        if (!AllocateRect(m_rgba_packer, m_rgba_dim, entry.m_width, entry.m_height, entry.m_x,
                          entry.m_y)) {
            Clear();
            if (!AllocateRect(m_rgba_packer, m_rgba_dim, entry.m_width, entry.m_height, entry.m_x,
                              entry.m_y)) {
                return std::unexpected(RenderError::ATLAS_GLYPH_TOO_LARGE);
            }
        }
        for (std::uint16_t row = 0U; row < entry.m_height; ++row) {
            const auto *src =
                raster->m_pixels.data() + (static_cast<std::size_t>(row) * entry.m_width * 4U);
            auto *dst = m_rgba_pixels.data() +
                        ((static_cast<std::size_t>(entry.m_y + row) * m_rgba_dim + entry.m_x) * 4U);
            std::memcpy(dst, src, static_cast<std::size_t>(entry.m_width) * 4U);
        }
        expand_dirty_strip(m_rgba_dirty, entry.m_y,
                           static_cast<std::uint16_t>(entry.m_y + entry.m_height));
        ++m_rgba_revision;
    }

    m_entries.emplace(key, entry);
    return entry;
}

}  // namespace uyawa::render
