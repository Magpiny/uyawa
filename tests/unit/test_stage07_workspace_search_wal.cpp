// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_stage07_workspace_search_wal.cpp
// Purpose:     Tests for FuzzyMatcher, WorkspaceIndexer, SearchEngine, & WAL
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "uyawa/core/fuzzy_matcher.hpp"
#include "uyawa/core/wal_recovery.hpp"
#include "uyawa/services/search_engine.hpp"
#include "uyawa/services/workspace_indexer.hpp"

namespace {

namespace fs = std::filesystem;

struct ScopedWorkspace {
    fs::path m_root;

    explicit ScopedWorkspace(std::string_view suffix)
        : m_root(fs::temp_directory_path() / ("uyawa_ws_" + std::string(suffix))) {
        std::error_code ec;
        fs::remove_all(m_root, ec);
        fs::create_directories(m_root);
    }

    ~ScopedWorkspace() {
        std::error_code ec;
        fs::remove_all(m_root, ec);
    }

    void WriteFile(std::string_view rel, std::string_view content) const {
        const fs::path p = m_root / rel;
        fs::create_directories(p.parent_path());
        std::ofstream out(p, std::ios::binary | std::ios::trunc);
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
    }

    ScopedWorkspace(const ScopedWorkspace &) = delete;
    ScopedWorkspace &operator=(const ScopedWorkspace &) = delete;
    ScopedWorkspace(ScopedWorkspace &&) = delete;
    ScopedWorkspace &operator=(ScopedWorkspace &&) = delete;
};

}  // namespace

TEST_CASE("FuzzyMatcher ranks basename and word-boundary hits ahead of noisy paths",
          "[core][fuzzy]") {
    const std::vector<std::string> candidates{
        "docs/notes/something_unrelated_t_b_u_f.md",
        "include/uyawa/core/text_buffer.hpp",
        "src/render/simd_cpu_backend.cpp",
        "src/core/text_buffer.cpp",
    };

    const auto hits = uyawa::core::fuzzy_rank("tbuf", candidates, 10U);
    REQUIRE(hits.size() == 3U);
    // Both text_buffer files must outrank the scattered noisy match.
    CHECK((candidates[hits[0].m_candidate_index].find("text_buffer") != std::string::npos));
    CHECK(hits[0].m_match.m_positions.size() == 4U);
}

TEST_CASE("WorkspaceIndexer honors .gitignore rules off-thread and serves fuzzy queries",
          "[services][indexer]") {
    ScopedWorkspace ws("indexer");
    ws.WriteFile(".gitignore", "build/\n*.o\n!keep.o\n");
    ws.WriteFile("src/main.cpp", "int main() { return 0; }\n");
    ws.WriteFile("src/ignored.o", "obj");
    ws.WriteFile("src/keep.o", "kept");
    ws.WriteFile("build/output.bin", "bin");
    ws.WriteFile(".git/HEAD", "ref: refs/heads/main\n");
    ws.WriteFile("node_modules/pkg/index.js", "module.exports = {};\n");
    ws.WriteFile("sub/.gitignore", "*.tmp\n");
    ws.WriteFile("sub/scratch.tmp", "temp");
    ws.WriteFile("sub/active.hpp", "struct Active {};\n");

    std::atomic<bool> finished{false};
    uyawa::services::WorkspaceIndexer indexer;
    indexer.StartScan(ws.m_root, [&](std::size_t) { finished.store(true); });

    for (int i = 0; i < 200 && !finished.load(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    REQUIRE(finished.load());

    const auto paths = indexer.SnapshotPaths();
    CHECK(std::find(paths.begin(), paths.end(), "src/main.cpp") != paths.end());
    CHECK(std::find(paths.begin(), paths.end(), "src/keep.o") != paths.end());
    CHECK(std::find(paths.begin(), paths.end(), "sub/active.hpp") != paths.end());
    CHECK(std::find(paths.begin(), paths.end(), "src/ignored.o") == paths.end());
    CHECK(std::find(paths.begin(), paths.end(), "build/output.bin") == paths.end());
    CHECK(std::find(paths.begin(), paths.end(), ".git/HEAD") == paths.end());
    CHECK(std::find(paths.begin(), paths.end(), "node_modules/pkg/index.js") == paths.end());
    CHECK(std::find(paths.begin(), paths.end(), "sub/scratch.tmp") == paths.end());

    const auto fuzzy = indexer.FuzzyQuery("main");
    REQUIRE_FALSE(fuzzy.empty());
    CHECK(fuzzy[0].m_relative_path == "src/main.cpp");

    // 64-bit ASCII bitmask pre-filter quickly rejects impossible queries.
    CHECK(indexer.FuzzyQuery("zzzz_nonexistent_xyz").empty());
}

TEST_CASE("SearchEngine executes literal, case-insensitive, regex, and workspace searches",
          "[services][search]") {
    using uyawa::services::CaseSensitivity;
    using uyawa::services::SearchError;
    using uyawa::services::SearchMode;
    using uyawa::services::SearchOptions;

    const auto buf =
        uyawa::core::TextBuffer::FromUtf8("Uyawa Editor\nuyawa_core 123\nUYAWA_RENDER 456\n");

    const auto ci_hits = uyawa::services::search_buffer(
        buf, "uyawa", SearchOptions{CaseSensitivity::INSENSITIVE, SearchMode::LITERAL, 100U});
    REQUIRE(ci_hits.has_value());
    CHECK(ci_hits->size() == 3U);

    const auto re_hits = uyawa::services::search_buffer(
        buf, "[0-9]+", SearchOptions{CaseSensitivity::SENSITIVE, SearchMode::REGEX, 100U});
    REQUIRE(re_hits.has_value());
    CHECK(re_hits->size() == 2U);
    CHECK((*re_hits)[0].m_point.m_row == 1U);
    CHECK((*re_hits)[1].m_point.m_row == 2U);

    const auto bad_re = uyawa::services::search_buffer(
        buf, "[unclosed", SearchOptions{CaseSensitivity::SENSITIVE, SearchMode::REGEX, 100U});
    REQUIRE_FALSE(bad_re.has_value());
    CHECK(bad_re.error() == SearchError::INVALID_REGEX);

    ScopedWorkspace ws("search");
    ws.WriteFile("a.cpp", "const int uyawa_speed = 120;\n");
    ws.WriteFile("b.bin", std::string("\x00\x01uyawa_speed\x00", 14));
    const std::vector<std::string> files{"a.cpp", "b.bin"};
    const auto ws_hits = uyawa::services::search_workspace(ws.m_root, files, "uyawa_speed");
    REQUIRE(ws_hits.has_value());
    REQUIRE(ws_hits->size() == 1U);  // Binary file skipped cleanly
    CHECK((*ws_hits)[0].m_relative_path == "a.cpp");
}

TEST_CASE("WAL crash recovery round-trips snapshots and detects CRC32 corruption", "[core][wal]") {
    ScopedWorkspace ws("wal");
    const fs::path wal_path = ws.m_root / "buf_01.wal";

    uyawa::core::WalSnapshot snap;
    snap.m_revision = 42U;
    snap.m_source_path = "/work/main.cpp";
    snap.m_content_utf8 = "unsaved edits 🚀\nline 2";

    REQUIRE(uyawa::core::write_wal_snapshot(wal_path, snap).has_value());

    const auto recovered = uyawa::core::read_wal_snapshot(wal_path);
    REQUIRE(recovered.has_value());
    CHECK(recovered->m_revision == 42U);
    CHECK(recovered->m_source_path == "/work/main.cpp");
    CHECK(recovered->m_content_utf8 == "unsaved edits 🚀\nline 2");

    // Flip 1 byte in the payload -> CRC32 must reject the corrupted WAL record.
    {
        std::fstream f(wal_path, std::ios::binary | std::ios::in | std::ios::out);
        f.seekp(-2, std::ios::end);
        char b = 0;
        f.read(&b, 1);
        b ^= 0x55;
        f.seekp(-2, std::ios::end);
        f.write(&b, 1);
    }
    const auto corrupted = uyawa::core::read_wal_snapshot(wal_path);
    REQUIRE_FALSE(corrupted.has_value());
    CHECK(corrupted.error() == uyawa::core::WalError::CHECKSUM_MISMATCH);

    uyawa::core::clear_wal_snapshot(wal_path);
    CHECK_FALSE(fs::exists(wal_path));
}
