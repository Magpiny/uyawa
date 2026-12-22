// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_stage05_keymap_and_multicursor.cpp
// Purpose:     Tests for chorded KeymapEngine, Ctrl+D, navigation, and auto-pair
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>

#include "uyawa/core/command_bus.hpp"
#include "uyawa/services/keymap_engine.hpp"

TEST_CASE("KeymapEngine resolves 1-key bindings, 2-key chords, context scopes, and timeouts",
          "[services][keymap]") {
    using uyawa::services::KeyContext;
    using uyawa::services::KeymapEngine;
    using uyawa::services::KeyMatchStatus;
    using uyawa::services::KeyMod;
    using uyawa::services::KeyStroke;

    auto km = KeymapEngine::CreateDefault();
    const auto t0 = KeymapEngine::Clock::now();
    const auto ctrl = static_cast<std::uint8_t>(KeyMod::CTRL);

    // 2-key chord: Ctrl+K -> PENDING_CHORD -> Ctrl+T -> appearance.select_theme
    const auto p1 = km.ProcessKey(KeyContext::EDITOR, KeyStroke{'K', ctrl}, t0);
    CHECK(p1.m_status == KeyMatchStatus::PENDING_CHORD);
    CHECK(p1.m_pending_label == "Ctrl+K ...");

    const auto p2 = km.ProcessKey(KeyContext::EDITOR, KeyStroke{'T', ctrl},
                                  t0 + std::chrono::milliseconds(200));
    CHECK(p2.m_status == KeyMatchStatus::MATCHED);
    CHECK(p2.m_action_id == "appearance.select_theme");
    CHECK_FALSE(km.HasPendingChord());

    // Chord timeout resets stale prefix cleanly.
    CHECK(km.ProcessKey(KeyContext::EDITOR, KeyStroke{'K', ctrl}, t0).m_status ==
          KeyMatchStatus::PENDING_CHORD);
    const auto after_timeout = km.ProcessKey(KeyContext::EDITOR, KeyStroke{'B', ctrl},
                                             t0 + std::chrono::milliseconds(3000));
    CHECK(after_timeout.m_status == KeyMatchStatus::MATCHED);
    CHECK(after_timeout.m_action_id == "view.toggle_sidebar");

    // Context isolation: Ctrl+D matches in EDITOR, not in SIDEBAR.
    CHECK(km.ProcessKey(KeyContext::EDITOR, KeyStroke{'D', ctrl}, t0).m_action_id ==
          "editor.select_next_occurrence");
    CHECK(km.ProcessKey(KeyContext::SIDEBAR, KeyStroke{'D', ctrl}, t0).m_status ==
          KeyMatchStatus::NO_MATCH);
}

TEST_CASE("CommandBus supports Ctrl+D multi-cursor selection, auto-pair, and line duplication",
          "[core][stage05]") {
    using uyawa::core::CommandBus;
    using uyawa::core::CommandId;
    using uyawa::core::CommandPayload;
    using uyawa::core::Selection;
    using uyawa::core::SelectionMoveMode;
    using uyawa::core::TextBuffer;

    CommandBus bus(TextBuffer::FromUtf8("let count = 1;\ncount += 2;\nreturn count;"));
    bus.Selections().SetSingle(Selection::Caret(5U));  // Inside "count"

    // 1st Ctrl+D selects "count" under caret; 2nd & 3rd add the next two occurrences!
    REQUIRE(bus.Dispatch(CommandId::SELECT_NEXT_OCCURRENCE).has_value());
    CHECK(bus.ExtractSelectedText() == "count");
    REQUIRE(bus.Dispatch(CommandId::SELECT_NEXT_OCCURRENCE).has_value());
    REQUIRE(bus.Dispatch(CommandId::SELECT_NEXT_OCCURRENCE).has_value());
    CHECK(bus.Selections().Count() == 3U);

    // Replace all 3 occurrences simultaneously in one atomic transaction.
    REQUIRE(bus.Dispatch(CommandId::INSERT_TEXT, CommandPayload{.m_text = "total"}).has_value());
    CHECK(bus.Buffer().FullText() == "let total = 1;\ntotal += 2;\nreturn total;");

    // Auto-pair '(' inserts "()" and centers the caret inside.
    CommandBus pair_bus(TextBuffer::FromUtf8("fn"));
    pair_bus.Selections().SetSingle(Selection::Caret(2U));
    REQUIRE(
        pair_bus.Dispatch(CommandId::INSERT_AUTO_PAIR, CommandPayload{.m_text = "("}).has_value());
    CHECK(pair_bus.Buffer().FullText() == "fn()");
    CHECK(pair_bus.Selections().Primary() == Selection::Caret(3U));

    // Shift+Right extends selection; Duplicate Line appends copy below.
    REQUIRE(pair_bus
                .Dispatch(CommandId::MOVE_RIGHT,
                          CommandPayload{.m_move_mode = SelectionMoveMode::EXTEND})
                .has_value());
    CHECK(pair_bus.ExtractSelectedText() == ")");
    REQUIRE(pair_bus.Dispatch(CommandId::DUPLICATE_LINE).has_value());
    CHECK(pair_bus.Buffer().FullText() == "fn()\nfn()");
}
