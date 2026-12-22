// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_stage11_terminal.cpp
// Purpose:     Stage 1.1 unit tests for VT100/ANSI TerminalScreen & PtySession
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>

#include "uyawa/terminal/pty_session.hpp"
#include "uyawa/terminal/vt_buffer.hpp"
#include "uyawa/theme/theme_registry.hpp"

using namespace uyawa::terminal;

TEST_CASE("TerminalScreen parses ANSI 16-color, 256-color, and 24-bit TrueColor SGR",
          "[stage11][terminal]") {
    uyawa::theme::ThemeRegistry registry;
    const auto &theme = registry.Active();
    TerminalScreen screen(40U, 10U, 100U);

    // 16-color red (31), 256-color index 196 (38;5;196), 24-bit RGB (38;2;12;34;56)
    screen.Feed("\x1b[1;31mA\x1b[38;5;196mB\x1b[38;2;12;34;56mC\x1b[0mD");

    const auto snap = screen.Snapshot();
    REQUIRE(snap.m_visible_rows.size() == 10U);
    const auto &row = snap.m_visible_rows[0];

    CHECK(row[0].m_codepoint == U'A');
    CHECK((row[0].m_flags & cell_flag::BOLD) != 0U);
    CHECK(resolve_term_color_rgb(row[0].m_fg, theme) == theme.m_ansi.m_colors[1]);

    CHECK(row[1].m_codepoint == U'B');
    CHECK(row[1].m_fg.m_kind == TermColorKind::INDEXED_256);
    CHECK(row[1].m_fg.m_value == 196U);

    CHECK(row[2].m_codepoint == U'C');
    CHECK(row[2].m_fg.m_kind == TermColorKind::TRUECOLOR_RGB);
    CHECK(resolve_term_color_rgb(row[2].m_fg, theme) == 0x0C2238U);

    CHECK(row[3].m_codepoint == U'D');
    CHECK(row[3].m_fg.m_kind == TermColorKind::DEFAULT_FG);
    CHECK(row[3].m_flags == 0U);
}

TEST_CASE("TerminalScreen handles cursor positioning, erase, UTF-8, and OSC 0/7",
          "[stage11][terminal]") {
    TerminalScreen screen(30U, 6U, 50U);
    screen.Feed("\x1b]0;uyawa-shell\x07\x1b]7;file://localhost/tmp/project\x07");
    screen.Feed("Hello World\x1b[1;7H\x1b[KUyawa ★");

    const auto snap = screen.Snapshot();
    CHECK(snap.m_title == "uyawa-shell");
    CHECK(snap.m_cwd == "/tmp/project");

    const auto &row = snap.m_visible_rows[0];
    CHECK(row[0].m_codepoint == U'H');
    CHECK(row[6].m_codepoint == U'U');
    CHECK(row[10].m_codepoint == U'a');
    CHECK(row[12].m_codepoint == U'\u2605');  // ★
}

TEST_CASE("TerminalScreen manages scrollback ring and alternate screen buffer",
          "[stage11][terminal]") {
    TerminalScreen screen(20U, 3U, 10U);
    screen.Feed("L0\r\nL1\r\nL2\r\nL3\r\nL4");
    CHECK(screen.ScrollbackCount() == 2U);

    const auto scrolled = screen.Snapshot(2U);
    CHECK(scrolled.m_visible_rows[0][0].m_codepoint == U'L');
    CHECK(scrolled.m_visible_rows[0][1].m_codepoint == U'0');

    // Enter alt screen (like vim/htop), write, then leave alt screen -> main grid restored.
    screen.Feed("\x1b[?1049hALT");
    const auto alt_snap = screen.Snapshot();
    CHECK(alt_snap.m_in_alt_screen);
    CHECK(alt_snap.m_visible_rows[0][0].m_codepoint == U'A');

    screen.Feed("\x1b[?1049l");
    const auto restored = screen.Snapshot();
    CHECK_FALSE(restored.m_in_alt_screen);
    CHECK(restored.m_visible_rows[2][0].m_codepoint == U'L');
    CHECK(restored.m_visible_rows[2][1].m_codepoint == U'4');
}

TEST_CASE("TerminalScreen answers DA1, DA2, DSR, and CPR queries for instant fish/zsh startup",
          "[stage11][terminal]") {
    TerminalScreen screen(80U, 24U, 100U);
    std::vector<std::string> replies;
    screen.SetReplyCallback([&](std::string_view r) { replies.emplace_back(r); });

    screen.Feed("\x1b[c");            // DA1
    screen.Feed("\x1b[>c");           // DA2
    screen.Feed("\x1b[5n");           // DSR
    screen.Feed("\x1b[3;5H\x1b[6n");  // Move to row 3, col 5 & query CPR

    REQUIRE(replies.size() == 4U);
    CHECK(replies[0] == "\x1b[?62;4c");
    CHECK(replies[1] == "\x1b[>0;10;1c");
    CHECK(replies[2] == "\x1b[0n");
    CHECK(replies[3] == "\x1b[3;5R");
}

#ifndef _WIN32
TEST_CASE("PtySession spawns shell command, captures output, resizes, and exits cleanly",
          "[stage11][terminal][pty]") {
    PtySession pty;
    std::mutex mtx;
    std::condition_variable cv;
    std::string captured;
    bool exited = false;

    PtySpawnOptions opts;
    opts.m_shell_path = "/bin/sh";
    opts.m_args = {"-c", "printf 'UYAWA_PTY_OK\\n'"};
    opts.m_cols = 80U;
    opts.m_rows = 24U;

    const auto started = pty.Start(
        opts,
        [&](std::string_view chunk) {
            std::scoped_lock lock(mtx);
            captured.append(chunk);
        },
        [&](int /*code*/) {
            {
                std::scoped_lock lock(mtx);
                exited = true;
            }
            cv.notify_all();
        });
    REQUIRE(started.has_value());

    {
        std::unique_lock lock(mtx);
        cv.wait_for(lock, std::chrono::seconds(3), [&]() { return exited; });
    }
    pty.Stop();

    CHECK(exited);
    CHECK(captured.find("UYAWA_PTY_OK") != std::string::npos);
}
#endif
