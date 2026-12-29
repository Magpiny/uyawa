// /////////////////////////////////////////////////////////////////////////////
// Name:        src/render/line_shaper_cache.cpp
// Purpose:     HarfBuzz line shaper with LRU caching & ultra-long line slicing
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/render/line_shaper_cache.hpp"

#include <hb.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace uyawa::render {

namespace {

constexpr std::size_t LONG_LINE_MARGIN_BYTES = 256U;

/// @brief Decodes one UTF-8 codepoint starting at `pos` and advances `pos`.
[[nodiscard]] std::uint32_t next_utf8_codepoint(std::string_view text, std::size_t &pos) noexcept {
    const auto b0 = static_cast<unsigned char>(text[pos]);
    if (b0 < 0x80U) {
        ++pos;
        return b0;
    }
    if ((b0 & 0xE0U) == 0xC0U && pos + 1U < text.size()) {
        const auto b1 = static_cast<unsigned char>(text[pos + 1U]);
        pos += 2U;
        return ((static_cast<std::uint32_t>(b0 & 0x1FU)) << 6U) | (b1 & 0x3FU);
    }
    if ((b0 & 0xF0U) == 0xE0U && pos + 2U < text.size()) {
        const auto b1 = static_cast<unsigned char>(text[pos + 1U]);
        const auto b2 = static_cast<unsigned char>(text[pos + 2U]);
        pos += 3U;
        return ((static_cast<std::uint32_t>(b0 & 0x0FU)) << 12U) |
               ((static_cast<std::uint32_t>(b1 & 0x3FU)) << 6U) | (b2 & 0x3FU);
    }
    if ((b0 & 0xF8U) == 0xF0U && pos + 3U < text.size()) {
        const auto b1 = static_cast<unsigned char>(text[pos + 1U]);
        const auto b2 = static_cast<unsigned char>(text[pos + 2U]);
        const auto b3 = static_cast<unsigned char>(text[pos + 3U]);
        pos += 4U;
        return ((static_cast<std::uint32_t>(b0 & 0x07U)) << 18U) |
               ((static_cast<std::uint32_t>(b1 & 0x3FU)) << 12U) |
               ((static_cast<std::uint32_t>(b2 & 0x3FU)) << 6U) | (b3 & 0x3FU);
    }
    ++pos;
    return 0xFFFDU;
}

[[nodiscard]] std::size_t align_start_utf8(std::string_view text, std::size_t pos) noexcept {
    if (pos >= text.size()) {
        return text.size();
    }
    while (pos > 0U && (static_cast<unsigned char>(text[pos]) & 0xC0U) == 0x80U) {
        --pos;
    }
    return pos;
}

[[nodiscard]] std::size_t align_end_utf8(std::string_view text, std::size_t pos) noexcept {
    if (pos >= text.size()) {
        return text.size();
    }
    while (pos < text.size() && (static_cast<unsigned char>(text[pos]) & 0xC0U) == 0x80U) {
        ++pos;
    }
    return pos;
}

}  // namespace

LineShaperCache::LineShaperCache(std::size_t max_entries)
    : m_max_entries(max_entries), m_hb_buffer(hb_buffer_create()) {
    if (max_entries == 0U) {
        hb_buffer_destroy(m_hb_buffer);
        throw std::invalid_argument("LineShaperCache: max_entries cannot be zero");
    }
}

LineShaperCache::~LineShaperCache() {
    if (m_hb_buffer != nullptr) {
        hb_buffer_destroy(m_hb_buffer);
    }
}

LineShaperCache::LineShaperCache(LineShaperCache &&other) noexcept
    : m_max_entries(other.m_max_entries),
      m_hb_buffer(other.m_hb_buffer),
      m_lru(std::move(other.m_lru)),
      m_map(std::move(other.m_map)),
      m_hits(other.m_hits),
      m_misses(other.m_misses) {
    other.m_hb_buffer = nullptr;
}

LineShaperCache &LineShaperCache::operator=(LineShaperCache &&other) noexcept {
    if (this != &other) {
        if (m_hb_buffer != nullptr) {
            hb_buffer_destroy(m_hb_buffer);
        }
        m_max_entries = other.m_max_entries;
        m_hb_buffer = other.m_hb_buffer;
        m_lru = std::move(other.m_lru);
        m_map = std::move(other.m_map);
        m_hits = other.m_hits;
        m_misses = other.m_misses;
        other.m_hb_buffer = nullptr;
    }
    return *this;
}

void LineShaperCache::Clear() noexcept {
    m_map.clear();
    m_lru.clear();
}

std::uint64_t LineShaperCache::ComputeLineHash(std::string_view slice, std::uint16_t pixel_size,
                                               LigatureMode ligatures,
                                               std::size_t face_count) noexcept {
    // 64-bit FNV-1a seeded with pixel size, ligature mode, and loaded face count.
    std::uint64_t h = 14695981039346656037ULL;
    auto mix = [&h](std::uint64_t v) {
        h ^= v;
        h *= 1099511628211ULL;
    };
    mix(pixel_size);
    mix(static_cast<std::uint64_t>(ligatures));
    mix(face_count);
    for (const char ch : slice) {
        h ^= static_cast<unsigned char>(ch);
        h *= 1099511628211ULL;
    }
    return h;
}

ShapedLine LineShaperCache::ShapeUncached(const FontManager &fonts, std::string_view slice,
                                          std::uint32_t base_byte_offset, LigatureMode ligatures) {
    ShapedLine out;
    out.m_sliced_start_byte = base_byte_offset;
    if (slice.empty() || fonts.FaceCount() == 0U) {
        return out;
    }

    const std::array<hb_feature_t, 2> enable_lig_features{{
        {HB_TAG('l', 'i', 'g', 'a'), 1U, 0U, static_cast<unsigned int>(-1)},
        {HB_TAG('c', 'a', 'l', 't'), 1U, 0U, static_cast<unsigned int>(-1)},
    }};
    const std::array<hb_feature_t, 2> no_lig_features{{
        {HB_TAG('l', 'i', 'g', 'a'), 0U, 0U, static_cast<unsigned int>(-1)},
        {HB_TAG('c', 'a', 'l', 't'), 0U, 0U, static_cast<unsigned int>(-1)},
    }};
    const hb_feature_t *feat_ptr =
        (ligatures == LigatureMode::DISABLED) ? no_lig_features.data() : enable_lig_features.data();
    const unsigned int feat_len = 2U;

    // Partition slice into maximal runs sharing the same resolved fallback FontFaceId,
    // expanding hard tab ('\t') characters to clean tab-stop whitespace (zero .notdef tofu boxes).
    const float cell_w = std::max(4.0F, fonts.PrimaryMetrics().m_cell_width);
    const float tab_w = cell_w * 4.0F;
    const GlyphId space_glyph = fonts.ResolveGlyphId(0U, static_cast<std::uint32_t>(' '));

    std::size_t pos = 0U;
    while (pos < slice.size()) {
        const auto raw_ch = static_cast<unsigned char>(slice[pos]);
        if (raw_ch == '\t') {
            const float rem = std::fmod(out.m_total_advance, tab_w);
            const float adv = (tab_w - rem < 0.5F) ? tab_w : (tab_w - rem);
            ShapedGlyph g;
            g.m_face_id = 0U;
            g.m_glyph_id = space_glyph;
            g.m_cluster_byte = base_byte_offset + static_cast<std::uint32_t>(pos);
            g.m_x_advance = adv;
            out.m_total_advance += adv;
            out.m_glyphs.push_back(g);
            ++pos;
            continue;
        }
        // Skip stray non-printable ASCII control bytes (e.g. \r in CRLF lines) so fonts
        // never emit unfamiliar .notdef / control-picture glyphs in GPU or CPU mode.
        if (raw_ch < 0x20U || raw_ch == 0x7FU) {
            ++pos;
            continue;
        }

        const std::size_t run_start = pos;
        const std::uint32_t first_cp = next_utf8_codepoint(slice, pos);
        const FontFaceId run_face = fonts.ResolveFaceForCodepoint(first_cp);

        while (pos < slice.size()) {
            const auto next_raw = static_cast<unsigned char>(slice[pos]);
            if (next_raw < 0x20U || next_raw == 0x7FU) {
                break;
            }
            const std::size_t save_pos = pos;
            const std::uint32_t cp = next_utf8_codepoint(slice, pos);
            if (fonts.ResolveFaceForCodepoint(cp) != run_face) {
                pos = save_pos;
                break;
            }
        }

        hb_font_t *hb_font = fonts.GetHarfBuzzFont(run_face);
        if (hb_font == nullptr) {
            continue;
        }

        hb_buffer_clear_contents(m_hb_buffer);
        hb_buffer_add_utf8(m_hb_buffer, slice.data() + run_start, static_cast<int>(pos - run_start),
                           0U, static_cast<int>(pos - run_start));
        hb_buffer_guess_segment_properties(m_hb_buffer);
        hb_shape(hb_font, m_hb_buffer, feat_ptr, feat_len);

        unsigned int glyph_count = 0U;
        const auto *infos = hb_buffer_get_glyph_infos(m_hb_buffer, &glyph_count);
        const auto *positions = hb_buffer_get_glyph_positions(m_hb_buffer, &glyph_count);

        out.m_glyphs.reserve(out.m_glyphs.size() + glyph_count);
        for (unsigned int i = 0U; i < glyph_count; ++i) {
            ShapedGlyph g;
            g.m_face_id = run_face;
            g.m_glyph_id = infos[i].codepoint;
            g.m_cluster_byte =
                base_byte_offset + static_cast<std::uint32_t>(run_start) + infos[i].cluster;
            g.m_x_advance = static_cast<float>(positions[i].x_advance) / 64.0F;
            g.m_x_offset = static_cast<float>(positions[i].x_offset) / 64.0F;
            g.m_y_offset = static_cast<float>(positions[i].y_offset) / 64.0F;
            out.m_total_advance += g.m_x_advance;
            out.m_glyphs.push_back(g);
        }
    }

    return out;
}

const ShapedLine &LineShaperCache::ShapeLine(const FontManager &fonts, std::string_view line_utf8,
                                             LigatureMode ligatures, std::size_t visible_offset,
                                             std::size_t visible_bytes) {
    std::string_view target = line_utf8;
    std::size_t start_byte = 0U;

    // Ultra-long minified line guard: slice horizontally around the visible viewport window.
    if (line_utf8.size() > MAX_UNCLAMPED_LINE_BYTES) {
        const std::size_t raw_start = visible_offset > LONG_LINE_MARGIN_BYTES
                                          ? (visible_offset - LONG_LINE_MARGIN_BYTES)
                                          : 0U;
        const std::size_t window = std::min<std::size_t>(visible_bytes, MAX_UNCLAMPED_LINE_BYTES);
        const std::size_t raw_end = std::min<std::size_t>(
            line_utf8.size(), visible_offset + window + LONG_LINE_MARGIN_BYTES);
        start_byte = align_start_utf8(line_utf8, raw_start);
        const std::size_t end_byte = align_end_utf8(line_utf8, raw_end);
        target = line_utf8.substr(start_byte, end_byte - start_byte);
    }

    const std::uint64_t key =
        ComputeLineHash(target, fonts.PixelSize(), ligatures, fonts.FaceCount());

    if (const auto it = m_map.find(key); it != m_map.end()) {
        ++m_hits;
        m_lru.splice(m_lru.begin(), m_lru, it->second);
        return it->second->m_value;
    }

    ++m_misses;
    ShapedLine shaped =
        ShapeUncached(fonts, target, static_cast<std::uint32_t>(start_byte), ligatures);

    if (m_lru.size() >= m_max_entries) {
        const std::uint64_t victim_key = m_lru.back().m_key;
        m_map.erase(victim_key);
        m_lru.pop_back();
    }

    m_lru.push_front(CacheNode{key, std::move(shaped)});
    m_map.emplace(key, m_lru.begin());
    return m_lru.front().m_value;
}

}  // namespace uyawa::render
