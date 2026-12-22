// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_stage02_render_pipeline.cpp
// Purpose:     Tests for FreeType FontManager, HarfBuzz LRU, R8 Atlas & SIMD CPU
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <optional>
#include <string>

#include "uyawa/render/font_manager.hpp"
#include "uyawa/render/glyph_atlas.hpp"
#include "uyawa/render/line_shaper_cache.hpp"
#include "uyawa/render/simd_cpu_backend.hpp"
#include "uyawa/theme/tulivu_theme.hpp"

namespace {

namespace fs = std::filesystem;

[[nodiscard]] std::optional<fs::path> find_system_monospace_font() {
    const std::array<const char *, 8> candidates{{
        "/usr/share/fonts/noto/NotoSansMono-Regular.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
        "/usr/share/fonts/TTF/DejaVuSansMono.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf",
        "/usr/share/fonts/liberation/LiberationMono-Regular.ttf",
        "C:/Windows/Fonts/consola.ttf",
        "C:/Windows/Fonts/lucon.ttf",
        "C:/Windows/Fonts/cour.ttf",
    }};
    std::error_code ec;
    for (const char *path : candidates) {
        if (fs::is_regular_file(path, ec) && !ec) {
            return fs::path(path);
        }
        ec.clear();
    }
    return std::nullopt;
}

}  // namespace

TEST_CASE("FontManager, HarfBuzz LineShaperCache, and R8 GlyphAtlas shape and pack glyphs",
          "[render][stage02]") {
    const auto font_path = find_system_monospace_font();
    REQUIRE(font_path.has_value());

    auto fonts = uyawa::render::FontManager::Create();
    REQUIRE(fonts.has_value());

    const auto face_id = fonts->LoadFaceFromFile(*font_path, 16U);
    REQUIRE(face_id.has_value());
    CHECK(*face_id == 0U);
    CHECK(fonts->PrimaryMetrics().m_cell_width > 4.0F);
    CHECK(fonts->PrimaryMetrics().m_line_height >= 12.0F);

    uyawa::render::LineShaperCache shaper(128U);
    const auto &first = shaper.ShapeLine(*fonts, "const auto &uyawa = 42;");
    const auto &second = shaper.ShapeLine(*fonts, "const auto &uyawa = 42;");
    CHECK(first.m_glyphs.size() == 23U);
    CHECK(second.m_glyphs.size() == 23U);
    CHECK(shaper.CacheMisses() == 1U);
    CHECK(shaper.CacheHits() == 1U);

    // Ultra-long 40 KB minified line must slice horizontally rather than shaping all 40 KB.
    const std::string minified(40000U, 'x');
    const auto &sliced =
        shaper.ShapeLine(*fonts, minified, uyawa::render::LigatureMode::ENABLED, 2000U, 200U);
    CHECK(sliced.m_glyphs.size() < 1000U);
    CHECK(sliced.m_sliced_start_byte > 0U);

    uyawa::render::GlyphAtlas atlas(512U, 128U);
    for (const auto &sg : first.m_glyphs) {
        const uyawa::render::GlyphKey key{sg.m_face_id, sg.m_glyph_id, fonts->PixelSize()};
        const auto entry = atlas.GetOrRasterize(*fonts, key);
        REQUIRE(entry.has_value());
    }
    CHECK(atlas.CachedGlyphCount() > 10U);
    CHECK(atlas.DirtyStripR8().m_dirty);
    CHECK_FALSE(atlas.HasColorAtlas());  // Lazy RGBA8 emoji atlas stays 0 bytes until needed!
}

TEST_CASE("SimdCpuBackend produces bit-identical pixels across Scalar and host SIMD tier",
          "[render][simd][parity]") {
    const auto font_path = find_system_monospace_font();
    REQUIRE(font_path.has_value());

    auto fonts = uyawa::render::FontManager::Create();
    REQUIRE(fonts.has_value());
    REQUIRE(fonts->LoadFaceFromFile(*font_path, 16U).has_value());

    uyawa::render::LineShaperCache shaper;
    uyawa::render::GlyphAtlas atlas(512U, 128U);

    const auto &theme = uyawa::theme::resolve_builtin_theme(uyawa::theme::ThemeId::MAWE,
                                                            uyawa::theme::Polarity::DARK);

    uyawa::render::FrameCommandList cmds;
    cmds.m_clear_color = uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_canvas);
    cmds.m_rects.push_back(uyawa::render::RectCmd{
        0.0F, 24.0F, 640.0F, 22.0F, 0.0F,
        uyawa::render::ColorRgba::FromRgb24(theme.m_editor.m_active_line_bg)});
    cmds.m_squiggles.push_back(
        uyawa::render::SquiggleCmd{20.0F, 44.0F, 120.0F, 1.5F, 6.0F,
                                   uyawa::render::ColorRgba::FromRgb24(theme.m_status.m_error)});

    const auto &line = shaper.ShapeLine(*fonts, "fn uyawa_fast() -> i32 { 120 }");
    float pen_x = 16.0F;
    const float base = 40.0F;
    for (const auto &sg : line.m_glyphs) {
        const uyawa::render::GlyphKey key{sg.m_face_id, sg.m_glyph_id, fonts->PixelSize()};
        const auto entry = atlas.GetOrRasterize(*fonts, key);
        REQUIRE(entry.has_value());
        if (entry->m_width > 0U && entry->m_height > 0U) {
            cmds.m_mono_glyphs.push_back(uyawa::render::GlyphCmd{
                pen_x + sg.m_x_offset + static_cast<float>(entry->m_bearing_x),
                base - sg.m_y_offset - static_cast<float>(entry->m_bearing_y), entry->m_x,
                entry->m_y, entry->m_width, entry->m_height,
                uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_text_primary)});
        }
        pen_x += sg.m_x_advance;
    }

    const uyawa::render::ViewportSize vp{640U, 120U};

    uyawa::render::SimdCpuBackend scalar_be(uyawa::platform::SimdTier::SCALAR);
    scalar_be.BeginFrame(vp);
    scalar_be.SubmitCommands(cmds, atlas);
    scalar_be.EndFrame();

    const auto host_tier = uyawa::platform::detect_cpu_features().m_best_tier;
    uyawa::render::SimdCpuBackend fast_be(host_tier);
    fast_be.BeginFrame(vp);
    fast_be.SyncAtlas(atlas);
    fast_be.SubmitCommands(cmds, atlas);
    fast_be.EndFrame();

    CHECK_FALSE(atlas.DirtyStripR8().m_dirty);
    REQUIRE(scalar_be.FramebufferBgra().size() == fast_be.FramebufferBgra().size());

    // Exact bit-for-bit parity between Scalar and AVX2/SSE2/NEON blitters!
    std::size_t non_bg_pixels = 0U;
    const auto bg_pixel = fast_be.FramebufferBgra()[0];
    for (std::size_t i = 0U; i < scalar_be.FramebufferBgra().size(); ++i) {
        REQUIRE(scalar_be.FramebufferBgra()[i] == fast_be.FramebufferBgra()[i]);
        if (fast_be.FramebufferBgra()[i] != bg_pixel) {
            ++non_bg_pixels;
        }
    }
    CHECK(non_bg_pixels > 200U);

    // Verify vertical scroll memmove shifts rows cleanly without corruption.
    const auto saved_row_40 = fast_be.FramebufferBgra()[40U * vp.m_width + 24U];
    fast_be.ScrollPixelsVertical(10);
    CHECK(fast_be.FramebufferBgra()[30U * vp.m_width + 24U] == saved_row_40);
}
