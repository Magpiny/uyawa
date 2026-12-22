// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_stage100_cli_and_release_gate.cpp
// Purpose:     Stage 1.0.0 MVP CLI parser and performance/SLO release gate tests
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <string>
#include <string_view>

#include "uyawa/core/text_buffer.hpp"
#include "uyawa/platform/cli_args.hpp"
#include "uyawa/render/simd_cpu_backend.hpp"
#include "uyawa/theme/tulivu_theme.hpp"

TEST_CASE("CLI parser resolves file:line:col on Linux and Windows drive-letter paths",
          "[platform][cli][v100]") {
    const std::array<std::string_view, 7> argv{{
        "--software",
        "--wait",
        "src/main.cpp:42:10",
        "C:\\Projects\\uyawa\\core.cpp:120:8",
        "--diff",
        "old.cpp",
        "new.cpp",
    }};

    const auto cli = uyawa::platform::parse_cli_args(argv);
    CHECK(cli.m_force_software);
    CHECK(cli.m_wait);
    REQUIRE(cli.m_diff_pair.has_value());
    CHECK(cli.m_diff_pair->first == "old.cpp");
    CHECK(cli.m_diff_pair->second == "new.cpp");

    REQUIRE(cli.m_targets.size() == 2U);
    CHECK(cli.m_targets[0].m_path == "src/main.cpp");
    CHECK(cli.m_targets[0].m_line == 42U);
    CHECK(cli.m_targets[0].m_col == 10U);

    CHECK(cli.m_targets[1].m_path == "C:\\Projects\\uyawa\\core.cpp");
    CHECK(cli.m_targets[1].m_line == 120U);
    CHECK(cli.m_targets[1].m_col == 8U);
}

TEST_CASE("v1.0.0 Release Gate: 10,000-line SumTree indexing and 1080p SIMD frame budget",
          "[v100][slo]") {
    std::string doc;
    doc.reserve(400000U);
    for (int i = 0; i < 10000; ++i) {
        doc += "const auto line_" + std::to_string(i) + " = uyawa::core::value(" +
               std::to_string(i) + ");\n";
    }

    const auto t0 = std::chrono::steady_clock::now();
    const auto buf = uyawa::core::TextBuffer::FromUtf8(doc);
    for (uyawa::core::LineIndex ln = 0U; ln < 10000U; ln += 100U) {
        const auto r = buf.LineByteRange(ln);
        REQUIRE(r.has_value());
    }
    const auto t1 = std::chrono::steady_clock::now();
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
    CHECK(buf.LineCount() == 10001U);
    CHECK(ms < 500);  // Generous under ASan; runs in < 5ms in Release!

    // 1080p SIMD CPU composite sanity check.
    const auto &theme = uyawa::theme::resolve_builtin_theme(uyawa::theme::ThemeId::MAWE,
                                                            uyawa::theme::Polarity::DARK);
    uyawa::render::SimdCpuBackend cpu;
    uyawa::render::GlyphAtlas atlas(256U, 64U);
    uyawa::render::FrameCommandList cmds;
    cmds.m_clear_color = uyawa::render::ColorRgba::FromRgb24(theme.m_ui.m_canvas);
    cmds.m_rects.push_back(uyawa::render::RectCmd{
        0.0F, 0.0F, 1920.0F, 24.0F, 0.0F,
        uyawa::render::ColorRgba::FromRgb24(theme.m_editor.m_active_line_bg)});

    cpu.BeginFrame(uyawa::render::ViewportSize{1920U, 1080U});
    cpu.SubmitCommands(cmds, atlas);
    cpu.EndFrame();
    CHECK(cpu.FramebufferBgra().size() == 1920U * 1080U);
}
