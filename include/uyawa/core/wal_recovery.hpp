// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/core/wal_recovery.hpp
// Purpose:     CRC32-verified Write-Ahead Log (WAL) for instant crash recovery
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>

#include "uyawa/core/types.hpp"

namespace uyawa::core {

enum class WalError : std::uint8_t {
    IO_FAILED,
    INVALID_MAGIC,
    CHECKSUM_MISMATCH,
    TRUNCATED_RECORD
};

struct WalSnapshot {
    std::uint64_t m_revision{0};
    std::string m_source_path;
    std::string m_content_utf8;
};

/// @brief Computes IEEE 802.3 CRC32 over raw bytes for WAL integrity verification.
[[nodiscard]] std::uint32_t crc32_bytes(std::string_view data) noexcept;

/// @brief Atomically writes a CRC32-protected crash-recovery WAL snapshot.
[[nodiscard]] auto write_wal_snapshot(const std::filesystem::path &wal_file,
                                      const WalSnapshot &snapshot) -> std::expected<void, WalError>;

/// @brief Reads and CRC32-verifies a WAL snapshot; rejects torn or corrupted records.
[[nodiscard]] auto read_wal_snapshot(const std::filesystem::path &wal_file)
    -> std::expected<WalSnapshot, WalError>;

/// @brief Removes a WAL file cleanly after the user saves or closes the buffer normally.
void clear_wal_snapshot(const std::filesystem::path &wal_file) noexcept;

}  // namespace uyawa::core
