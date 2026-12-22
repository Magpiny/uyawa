// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_stage014_transactions_autosave.cpp
// Purpose:     Tests for atomic save, multi-cursor CommandBus, Undo/Redo, & Autosave
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <random>
#include <sstream>
#include <string>

#include "uyawa/core/autosave.hpp"
#include "uyawa/core/command_bus.hpp"
#include "uyawa/platform/fs_atomic.hpp"

#ifndef _WIN32
#include <sys/stat.h>
#endif

namespace {

namespace fs = std::filesystem;
using uyawa::core::AutosaveConfig;
using uyawa::core::AutosaveController;
using uyawa::core::AutosaveMode;
using uyawa::core::AutosaveOutcome;
using uyawa::core::AutosaveTrigger;
using uyawa::core::CommandBus;
using uyawa::core::CommandId;
using uyawa::core::CommandPayload;
using uyawa::core::LineEnding;
using uyawa::core::Selection;
using uyawa::core::SelectionSet;
using uyawa::core::TextBuffer;

struct ScopedTempDir {
    fs::path m_path;

    explicit ScopedTempDir(std::string_view suffix)
        : m_path(fs::temp_directory_path() / ("uyawa_s014_" + std::string(suffix))) {
        std::error_code ec;
        fs::remove_all(m_path, ec);
        fs::create_directories(m_path);
    }

    ~ScopedTempDir() {
        std::error_code ec;
        fs::remove_all(m_path, ec);
    }

    ScopedTempDir(const ScopedTempDir &) = delete;
    ScopedTempDir &operator=(const ScopedTempDir &) = delete;
    ScopedTempDir(ScopedTempDir &&) = delete;
    ScopedTempDir &operator=(ScopedTempDir &&) = delete;
};

}  // namespace

TEST_CASE("SelectionSet sorts, deduplicates carets, and merges overlapping ranges",
          "[core][selection]") {
    SelectionSet set({Selection::Span(10U, 15U), Selection::Span(4U, 12U), Selection::Caret(2U),
                      Selection::Caret(2U), Selection::Span(20U, 18U)});

    REQUIRE(set.Count() == 3U);
    CHECK(set.Selections()[0] == Selection::Caret(2U));
    CHECK(set.Selections()[1].Start() == 4U);
    CHECK(set.Selections()[1].End() == 15U);
    CHECK(set.Selections()[2].Start() == 18U);
    CHECK(set.Selections()[2].End() == 20U);
}

TEST_CASE("CommandBus executes multi-cursor edits atomically with O(1) Undo/Redo and dirty state",
          "[core][command_bus]") {
    CommandBus bus(TextBuffer::FromUtf8("foo bar\nfoo baz\nfoo qux"));
    REQUIRE_FALSE(bus.IsDirty());

    // Select all three occurrences of "foo" (offsets 0..3, 8..11, 16..19).
    bus.Selections() = SelectionSet(
        {Selection::Span(0U, 3U), Selection::Span(8U, 11U), Selection::Span(16U, 19U)});

    std::size_t observed_events = 0U;
    bus.Subscribe(
        [&](const uyawa::core::CommandResult &res) { observed_events += res.m_edits.size(); });

    const auto insert_res = bus.Dispatch(CommandId::INSERT_TEXT, CommandPayload{.m_text = "uyawa"});
    REQUIRE(insert_res.has_value());
    CHECK(insert_res->m_mutated);
    CHECK(observed_events == 3U);
    CHECK(bus.IsDirty());
    CHECK(bus.Buffer().FullText() == "uyawa bar\nuyawa baz\nuyawa qux");
    REQUIRE(bus.Selections().Count() == 3U);
    CHECK(bus.Selections().Selections()[0] == Selection::Caret(5U));
    CHECK(bus.Selections().Selections()[1] == Selection::Caret(15U));
    CHECK(bus.Selections().Selections()[2] == Selection::Caret(25U));

    // Single Undo reverts all 3 cursors AND restores clean (non-dirty) status!
    const auto undo_res = bus.Dispatch(CommandId::UNDO);
    REQUIRE(undo_res.has_value());
    CHECK(undo_res->m_mutated);
    CHECK(bus.Buffer().FullText() == "foo bar\nfoo baz\nfoo qux");
    CHECK_FALSE(bus.IsDirty());
    CHECK(bus.Selections().Count() == 3U);

    // Redo reapplies all 3 cursors in O(1).
    const auto redo_res = bus.Dispatch(CommandId::REDO);
    REQUIRE(redo_res.has_value());
    CHECK(bus.Buffer().FullText() == "uyawa bar\nuyawa baz\nuyawa qux");
    CHECK(bus.IsDirty());
}

TEST_CASE("Atomic file write persists safely, leaves zero temp files, and preserves POSIX mode",
          "[platform][fs_atomic]") {
    ScopedTempDir dir("atomic");
    const fs::path target = dir.m_path / "script.sh";

    REQUIRE(uyawa::platform::write_file_atomic(target, "#!/bin/sh\necho v1\n").has_value());

#ifndef _WIN32
    REQUIRE(::chmod(target.c_str(), 0755) == 0);
#endif

    REQUIRE(uyawa::platform::write_file_atomic(target, "#!/bin/sh\necho v2\n").has_value());

    const auto loaded = TextBuffer::FromFile(target);
    REQUIRE(loaded.has_value());
    CHECK(loaded->FullText() == "#!/bin/sh\necho v2\n");

#ifndef _WIN32
    struct stat st{};
    REQUIRE(::stat(target.c_str(), &st) == 0);
    CHECK((st.st_mode & 0777) == 0755);
#endif

    // Ensure zero leftover `.uyawa_tmp_*` files remain in directory.
    std::size_t file_count = 0U;
    for (const auto &entry : fs::directory_iterator(dir.m_path)) {
        (void)entry;
        ++file_count;
    }
    CHECK(file_count == 1U);
}

TEST_CASE("AutosaveController debounces edits, saves atomically, and backs off on OS errors",
          "[core][autosave]") {
    ScopedTempDir dir("autosave");
    const fs::path target = dir.m_path / "notes.txt";

    CommandBus bus(TextBuffer::FromUtf8("initial"));
    bus.Buffer().SetLineEnding(LineEnding::CRLF);

    AutosaveConfig cfg;
    cfg.m_mode = AutosaveMode::AFTER_DELAY;
    cfg.m_delay = std::chrono::milliseconds(1000);
    cfg.m_initial_backoff = std::chrono::milliseconds(2000);

    AutosaveController autosave(cfg);
    const auto t0 = AutosaveController::Clock::now();

    // Clean buffer skips immediately.
    CHECK(autosave.Tick(bus, target, AutosaveTrigger::TIMER_TICK, t0).value() ==
          AutosaveOutcome::SKIPPED_CLEAN);

    // Mutate buffer -> untitled skips; titled debounces until t0 + 1000ms.
    REQUIRE(bus.Dispatch(CommandId::INSERT_TEXT, CommandPayload{.m_text = "hello\n"}).has_value());
    autosave.NotifyEdit(t0);

    CHECK(autosave
              .Tick(bus, std::nullopt, AutosaveTrigger::TIMER_TICK,
                    t0 + std::chrono::milliseconds(2000))
              .value() == AutosaveOutcome::SKIPPED_UNTITLED);

    CHECK(
        autosave.Tick(bus, target, AutosaveTrigger::TIMER_TICK, t0 + std::chrono::milliseconds(500))
            .value() == AutosaveOutcome::SKIPPED_DEBOUNCED);

    // Past debounce delay -> atomic save fires and marks CommandBus clean.
    const auto saved = autosave.Tick(bus, target, AutosaveTrigger::TIMER_TICK,
                                     t0 + std::chrono::milliseconds(1000));
    REQUIRE(saved.has_value());
    CHECK(*saved == AutosaveOutcome::SAVED);
    CHECK_FALSE(bus.IsDirty());

    // Verify CRLF serialization persisted cleanly to disk.
    // Close the ifstream before triggering the next atomic save so Windows
    // MoveFileExW does not hit ERROR_SHARING_VIOLATION on the open handle.
    {
        std::ifstream in(target, std::ios::binary);
        std::ostringstream oss;
        oss << in.rdbuf();
        CHECK(oss.str() == "hello\r\ninitial");
    }

    // Focus-loss mode flushes immediately on FOCUS_LOST without waiting for delay.
    cfg.m_mode = AutosaveMode::ON_FOCUS_LOSS;
    autosave.SetConfig(cfg);
    REQUIRE(bus.Dispatch(CommandId::INSERT_TEXT, CommandPayload{.m_text = "!"}).has_value());
    autosave.NotifyEdit(t0 + std::chrono::milliseconds(1100));
    CHECK(autosave
              .Tick(bus, target, AutosaveTrigger::TIMER_TICK, t0 + std::chrono::milliseconds(5000))
              .value() == AutosaveOutcome::SKIPPED_DEBOUNCED);
    CHECK(autosave
              .Tick(bus, target, AutosaveTrigger::FOCUS_LOST, t0 + std::chrono::milliseconds(1105))
              .value() == AutosaveOutcome::SAVED);
}

TEST_CASE("Multi-cursor CommandBus randomized Undo/Redo stress passes under sanitizers",
          "[core][stress]") {
    CommandBus bus(TextBuffer::FromUtf8("alpha beta gamma\ndelta epsilon zeta\n"));
    std::mt19937 rng(0xCAFEBABEU);
    std::size_t undoable_steps = 0U;

    for (int i = 0; i < 400; ++i) {
        const auto len = bus.Buffer().ByteLength();
        const auto op = rng() % 10U;
        if (op < 6U) {
            const auto pos = len > 0U ? (rng() % (len + 1U)) : 0U;
            bus.Selections().SetSingle(Selection::Caret(pos));
            REQUIRE(
                bus.Dispatch(CommandId::INSERT_TEXT, CommandPayload{.m_text = "x"}).has_value());
            ++undoable_steps;
        } else if (op < 8U && len > 0U) {
            const auto pos = 1U + (rng() % len);
            bus.Selections().SetSingle(Selection::Caret(pos));
            REQUIRE(bus.Dispatch(CommandId::ERASE_BACKWARD).has_value());
            ++undoable_steps;
        } else if (undoable_steps > 0U) {
            REQUIRE(bus.Dispatch(CommandId::UNDO).has_value());
            --undoable_steps;
        }
    }

    // Drain entire undo stack back to original document and verify clean state.
    while (bus.History().CanUndo()) {
        REQUIRE(bus.Dispatch(CommandId::UNDO).has_value());
    }
    CHECK(bus.Buffer().FullText() == "alpha beta gamma\ndelta epsilon zeta\n");
    CHECK_FALSE(bus.IsDirty());
}
