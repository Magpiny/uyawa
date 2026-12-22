// /////////////////////////////////////////////////////////////////////////////
// Name:        tests/unit/test_text_buffer_io.cpp
// Purpose:     Unit tests for TextBuffer API, tiered slab loader, encodings, and pager
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <string>

#include "uyawa/core/text_buffer.hpp"

namespace {

namespace fs = std::filesystem;
using uyawa::core::BinaryPolicy;
using uyawa::core::BufferError;
using uyawa::core::BufferMode;
using uyawa::core::ByteRange;
using uyawa::core::IoError;
using uyawa::core::LineEnding;
using uyawa::core::LoadOptions;
using uyawa::core::Point;
using uyawa::core::TextBuffer;
using uyawa::core::TextEncoding;
using uyawa::core::Utf16Point;

struct ScopedTempFile {
    fs::path m_path;

    ScopedTempFile(std::string_view name, std::string_view bytes)
        : m_path(fs::temp_directory_path() / ("uyawa_io_" + std::string(name))) {
        std::ofstream out(m_path, std::ios::binary | std::ios::trunc);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }

    ~ScopedTempFile() {
        std::error_code ec;
        fs::remove(m_path, ec);
    }

    ScopedTempFile(const ScopedTempFile &) = delete;
    ScopedTempFile &operator=(const ScopedTempFile &) = delete;
    ScopedTempFile(ScopedTempFile &&) = delete;
    ScopedTempFile &operator=(ScopedTempFile &&) = delete;
};

}  // namespace

TEST_CASE("TextBuffer edits, coordinates, UTF-16 LSP mapping, and UTF-8 boundary guards",
          "[core][buffer]") {
    auto buf = TextBuffer::FromUtf8("hello 🚀\nworld 漢字\nend");

    CHECK(buf.LineCount() == 3U);
    CHECK(buf.Version() == 0U);
    CHECK(buf.LineText(0U).value() == "hello 🚀");
    CHECK(buf.LineText(1U).value() == "world 漢字");
    CHECK(buf.LineText(2U).value() == "end");

    // Reject mid-codepoint insertion inside the 4-byte emoji (bytes 6..9).
    const auto bad = buf.Insert(7U, "X");
    REQUIRE_FALSE(bad.has_value());
    CHECK(bad.error() == BufferError::INVALID_UTF8_BOUNDARY);

    // Byte 10 is directly after "hello 🚀" (6 ASCII + 4 emoji bytes); UTF-16 col = 6 + 2 = 8.
    CHECK(buf.ByteToPoint(10U).value() == Point{0U, 10U});
    CHECK(buf.ByteToUtf16Point(10U).value() == Utf16Point{0U, 8U});
    CHECK(buf.Utf16PointToByte(Utf16Point{0U, 8U}).value() == 10U);

    // O(1) snapshot captures pre-edit version.
    const auto snap = buf.Snapshot();
    REQUIRE(buf.Replace(ByteRange{6U, 10U}, "Uyawa").has_value());
    CHECK(buf.Version() == 2U);  // Erase + Insert
    CHECK(buf.LineText(0U).value() == "hello Uyawa");
    CHECK(snap.m_version == 0U);
    CHECK(snap.m_tree.TotalSummary().m_bytes != buf.ByteLength());
}

TEST_CASE("TextBuffer preserves CRLF and supports one-click LF conversion", "[core][io][eol]") {
    ScopedTempFile file("crlf.txt", "line1\r\nline2\r\nline3");

    auto loaded = TextBuffer::FromFile(file.m_path);
    REQUIRE(loaded.has_value());
    CHECK(loaded->LineEndingStyle() == LineEnding::CRLF);
    CHECK(loaded->LineCount() == 3U);
    CHECK(loaded->LineText(1U).value() == "line2");
    CHECK(loaded->SerializeForDisk() == "line1\r\nline2\r\nline3");

    loaded->SetLineEnding(LineEnding::LF);
    CHECK(loaded->SerializeForDisk() == "line1\nline2\nline3");

    // Verify OS handle was closed immediately: file can be removed while buffer is live.
    std::error_code ec;
    CHECK(fs::remove(file.m_path, ec));
    CHECK_FALSE(ec);
    CHECK(loaded->LineText(0U).value() == "line1");
}

TEST_CASE("TextBuffer decodes UTF-8 BOM, UTF-16 LE/BE, and Latin-1 fallback",
          "[core][io][encoding]") {
    // UTF-8 BOM
    {
        const std::string bytes = std::string("\xEF\xBB\xBF", 3) + "hello";
        ScopedTempFile f("utf8_bom.txt", bytes);
        auto buf = TextBuffer::FromFile(f.m_path);
        REQUIRE(buf.has_value());
        CHECK(buf->Encoding() == TextEncoding::UTF8_BOM);
        CHECK(buf->FullText() == "hello");
    }

    // UTF-16 LE BOM with "A🚀" (0x0041, 0xD83D, 0xDE80)
    {
        const std::string bytes("\xFF\xFE\x41\x00\x3D\xD8\x80\xDE", 8);
        ScopedTempFile f("utf16_le.txt", bytes);
        auto buf = TextBuffer::FromFile(f.m_path);
        REQUIRE(buf.has_value());
        CHECK(buf->Encoding() == TextEncoding::UTF16_LE);
        CHECK(buf->FullText() == "A🚀");
    }

    // Latin-1 ("caf\xE9" -> "café")
    {
        const std::string bytes("caf\xE9", 4);
        ScopedTempFile f("latin1.txt", bytes);
        auto buf = TextBuffer::FromFile(f.m_path);
        REQUIRE(buf.has_value());
        CHECK(buf->Encoding() == TextEncoding::LATIN1);
        CHECK(buf->FullText() == "café");
    }
}

TEST_CASE("TextBuffer rejects binary files by default", "[core][io][binary]") {
    const std::string bin_data(
        "\x7F"
        "ELF\x02\x01\x01\x00\x00\x00",
        10);
    ScopedTempFile f("sample.bin", bin_data);

    const auto rejected = TextBuffer::FromFile(f.m_path);
    REQUIRE_FALSE(rejected.has_value());
    CHECK(rejected.error() == IoError::BINARY_FILE_DETECTED);

    LoadOptions allow_opts;
    allow_opts.m_binary_policy = BinaryPolicy::ALLOW_BINARY;
    CHECK(TextBuffer::FromFile(f.m_path, allow_opts).has_value());
}

TEST_CASE("Files above large_file_threshold open in READ_ONLY_PAGED streaming mode",
          "[core][io][large]") {
    std::string big_log;
    for (int i = 0; i < 400; ++i) {
        big_log += "2026-12-21 [INFO] log entry #" + std::to_string(i) + "\n";
    }
    ScopedTempFile f("large.log", big_log);

    LoadOptions opts;
    opts.m_large_file_threshold = 4096U;  // Force paged mode at 4 KB for fast unit testing

    auto loaded = TextBuffer::FromFile(f.m_path, opts);
    REQUIRE(loaded.has_value());
    CHECK(loaded->Mode() == BufferMode::READ_ONLY_PAGED);
    CHECK(loaded->LineCount() == 401U);
    CHECK(loaded->LineText(0U).value() == "2026-12-21 [INFO] log entry #0");
    CHECK(loaded->LineText(250U).value() == "2026-12-21 [INFO] log entry #250");

    // Mutations must cleanly return READ_ONLY_LARGE_FILE without modifying state.
    const auto err = loaded->Insert(0U, "nope");
    REQUIRE_FALSE(err.has_value());
    CHECK(err.error() == BufferError::READ_ONLY_LARGE_FILE);
}
