// /////////////////////////////////////////////////////////////////////////////
// Name:        src/core/wal_recovery.cpp
// Purpose:     CRC32-verified Write-Ahead Log (WAL) crash recovery implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/core/wal_recovery.hpp"

#include <cstring>
#include <fstream>
#include <sstream>
#include <system_error>

#include "uyawa/platform/fs_atomic.hpp"

namespace uyawa::core {

namespace {

constexpr std::string_view WAL_MAGIC = "UYWAL001";

void append_u32_le(std::string &buf, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) {
        buf.push_back(static_cast<char>((v >> (i * 8)) & 0xFFU));
    }
}

void append_u64_le(std::string &buf, std::uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        buf.push_back(static_cast<char>((v >> (i * 8)) & 0xFFU));
    }
}

[[nodiscard]] std::uint32_t read_u32_le(const char *p) noexcept {
    return static_cast<std::uint32_t>(static_cast<unsigned char>(p[0])) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(p[1])) << 8U) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(p[2])) << 16U) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(p[3])) << 24U);
}

[[nodiscard]] std::uint64_t read_u64_le(const char *p) noexcept {
    std::uint64_t out = 0U;
    for (int i = 0; i < 8; ++i) {
        out |= static_cast<std::uint64_t>(static_cast<unsigned char>(p[i])) << (i * 8);
    }
    return out;
}

}  // namespace

std::uint32_t crc32_bytes(std::string_view data) noexcept {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (const char ch : data) {
        crc ^= static_cast<unsigned char>(ch);
        for (int bit = 0; bit < 8; ++bit) {
            const std::uint32_t mask = (crc & 1U) != 0U ? 0xEDB88320U : 0U;
            crc = (crc >> 1U) ^ mask;
        }
    }
    return ~crc;
}

auto write_wal_snapshot(const std::filesystem::path &wal_file, const WalSnapshot &snapshot)
    -> std::expected<void, WalError> {
    std::string payload;
    payload.reserve(16U + snapshot.m_source_path.size() + snapshot.m_content_utf8.size());
    append_u64_le(payload, snapshot.m_revision);
    append_u32_le(payload, static_cast<std::uint32_t>(snapshot.m_source_path.size()));
    append_u32_le(payload, static_cast<std::uint32_t>(snapshot.m_content_utf8.size()));
    payload.append(snapshot.m_source_path);
    payload.append(snapshot.m_content_utf8);

    std::string frame;
    frame.reserve(WAL_MAGIC.size() + 4U + payload.size());
    frame.append(WAL_MAGIC);
    append_u32_le(frame, crc32_bytes(payload));
    frame.append(payload);

    auto res = uyawa::platform::write_file_atomic(wal_file, frame,
                                                  uyawa::platform::SyncPolicy::FLUSH_ONLY);
    if (!res) {
        return std::unexpected(WalError::IO_FAILED);
    }
    return {};
}

auto read_wal_snapshot(const std::filesystem::path &wal_file)
    -> std::expected<WalSnapshot, WalError> {
    std::ifstream in(wal_file, std::ios::binary);
    if (!in.is_open()) {
        return std::unexpected(WalError::IO_FAILED);
    }
    std::ostringstream oss;
    oss << in.rdbuf();
    const std::string raw = oss.str();
    constexpr std::size_t HEADER_LEN = WAL_MAGIC.size() + 4U + 16U;
    if (raw.size() < HEADER_LEN) {
        return std::unexpected(WalError::TRUNCATED_RECORD);
    }
    if (std::string_view(raw.data(), WAL_MAGIC.size()) != WAL_MAGIC) {
        return std::unexpected(WalError::INVALID_MAGIC);
    }

    const std::uint32_t stored_crc = read_u32_le(raw.data() + WAL_MAGIC.size());
    const std::string_view payload(raw.data() + WAL_MAGIC.size() + 4U,
                                   raw.size() - WAL_MAGIC.size() - 4U);
    if (crc32_bytes(payload) != stored_crc) {
        return std::unexpected(WalError::CHECKSUM_MISMATCH);
    }

    WalSnapshot snap;
    snap.m_revision = read_u64_le(payload.data());
    const std::uint32_t path_len = read_u32_le(payload.data() + 8U);
    const std::uint32_t body_len = read_u32_le(payload.data() + 12U);
    if (16U + static_cast<std::size_t>(path_len) + static_cast<std::size_t>(body_len) !=
        payload.size()) {
        return std::unexpected(WalError::TRUNCATED_RECORD);
    }

    snap.m_source_path.assign(payload.data() + 16U, path_len);
    snap.m_content_utf8.assign(payload.data() + 16U + path_len, body_len);
    return snap;
}

void clear_wal_snapshot(const std::filesystem::path &wal_file) noexcept {
    std::error_code ec;
    std::filesystem::remove(wal_file, ec);
}

}  // namespace uyawa::core
