// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/platform/fs_atomic.hpp
// Purpose:     Crash-safe atomic file write with Linux POSIX & Win32 quirks handled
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
#include <string_view>

#include "uyawa/core/types.hpp"

namespace uyawa::platform {

enum class SyncPolicy : std::uint8_t {
    FSYNC_DATA_AND_DIR,  // Strict crash-safe durability (fsync file + parent dir)
    FLUSH_ONLY           // Faster flush without parent-dir fsync (e.g. frequent autosave)
};

/// @brief Atomically writes `data` to `target_path` via a sibling temp file + atomic replace.
///
/// Linux/POSIX: Preserves existing file mode, resolves symlink target, fsyncs temp file
///              and parent directory, and atomically renames on the same filesystem.
/// Windows:     Flushes via FlushFileBuffers, preserves NTFS ACLs via ReplaceFileW (or
///              MoveFileExW for new files), and retries transient AV sharing violations.
[[nodiscard]] auto write_file_atomic(const std::filesystem::path &target_path,
                                     std::string_view data,
                                     SyncPolicy sync_policy = SyncPolicy::FSYNC_DATA_AND_DIR)
    -> std::expected<void, uyawa::core::IoError>;

}  // namespace uyawa::platform
