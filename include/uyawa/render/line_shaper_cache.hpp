// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/render/line_shaper_cache.hpp
// Purpose:     HarfBuzz line shaper with 4,096-entry LRU cache & long-line slicer
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstddef>
#include <cstdint>
#include <list>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "uyawa/render/font_manager.hpp"

struct hb_buffer_t;

namespace uyawa::render {

inline constexpr std::size_t DEFAULT_SHAPER_LRU_CAPACITY = 4096U;
inline constexpr std::size_t MAX_UNCLAMPED_LINE_BYTES = 10240U;  // Ultra-long line guardrail

enum class LigatureMode : std::uint8_t { ENABLED, DISABLED };

struct ShapedGlyph {
    FontFaceId m_face_id{0};
    GlyphId m_glyph_id{0};
    std::uint32_t m_cluster_byte{0};  // Byte offset in source line
    float m_x_advance{0.0F};
    float m_x_offset{0.0F};
    float m_y_offset{0.0F};
};

struct ShapedLine {
    std::vector<ShapedGlyph> m_glyphs;
    float m_total_advance{0.0F};
    std::uint32_t m_sliced_start_byte{0};
};

/// @brief Shapes UTF-8 source lines via HarfBuzz with content-hashed LRU caching.
///
/// Automatically slices ultra-long (> 10 KB) minified lines to the visible horizontal
/// window before shaping so frame times stay bounded even on 20 MB single-line JSON files.
class LineShaperCache {
   public:
    explicit LineShaperCache(std::size_t max_entries = DEFAULT_SHAPER_LRU_CAPACITY);
    ~LineShaperCache();

    LineShaperCache(const LineShaperCache &) = delete;
    LineShaperCache &operator=(const LineShaperCache &) = delete;
    LineShaperCache(LineShaperCache &&) noexcept;
    LineShaperCache &operator=(LineShaperCache &&) noexcept;

    /// @brief Shapes `line_utf8` (slicing if > 10 KB) and caches the result by content/size hash.
    [[nodiscard]] const ShapedLine &ShapeLine(const FontManager &fonts, std::string_view line_utf8,
                                              LigatureMode ligatures = LigatureMode::ENABLED,
                                              std::size_t visible_offset = 0U,
                                              std::size_t visible_bytes = MAX_UNCLAMPED_LINE_BYTES);

    void Clear() noexcept;

    [[nodiscard]] std::size_t CachedLineCount() const noexcept { return m_map.size(); }
    [[nodiscard]] std::uint64_t CacheHits() const noexcept { return m_hits; }
    [[nodiscard]] std::uint64_t CacheMisses() const noexcept { return m_misses; }

   private:
    struct CacheNode {
        std::uint64_t m_key{0};
        ShapedLine m_value;
    };

    using LruList = std::list<CacheNode>;

    [[nodiscard]] static std::uint64_t ComputeLineHash(std::string_view slice,
                                                       std::uint16_t pixel_size,
                                                       LigatureMode ligatures,
                                                       std::size_t face_count) noexcept;

    [[nodiscard]] ShapedLine ShapeUncached(const FontManager &fonts, std::string_view slice,
                                           std::uint32_t base_byte_offset, LigatureMode ligatures);

    std::size_t m_max_entries{DEFAULT_SHAPER_LRU_CAPACITY};
    hb_buffer_t *m_hb_buffer{nullptr};
    LruList m_lru;
    std::unordered_map<std::uint64_t, LruList::iterator> m_map;
    std::uint64_t m_hits{0};
    std::uint64_t m_misses{0};
};

}  // namespace uyawa::render
