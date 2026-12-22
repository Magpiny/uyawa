// /////////////////////////////////////////////////////////////////////////////
// Name:        src/platform/fs_atomic.cpp
// Purpose:     Crash-safe atomic file write implementation for Linux and Windows
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/platform/fs_atomic.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>
#include <system_error>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#endif

namespace uyawa::platform {

namespace {

using uyawa::core::IoError;

std::atomic<std::uint64_t> s_temp_counter{0};

[[nodiscard]] std::filesystem::path make_sibling_temp_path(const std::filesystem::path &target) {
    const auto seq = s_temp_counter.fetch_add(1U, std::memory_order_relaxed);
#ifdef _WIN32
    const auto pid = static_cast<std::uint64_t>(GetCurrentProcessId());
#else
    const auto pid = static_cast<std::uint64_t>(getpid());
#endif
    const std::string name =
        ".uyawa_tmp_" + std::to_string(pid) + "_" + std::to_string(seq) + ".tmp";
    const auto parent =
        target.has_parent_path() ? target.parent_path() : std::filesystem::path(".");
    return parent / name;
}

#ifndef _WIN32
[[nodiscard]] auto write_all_posix(int fd, std::string_view data) -> std::expected<void, IoError> {
    std::size_t written = 0;
    while (written < data.size()) {
        const ssize_t n = ::write(fd, data.data() + written, data.size() - written);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return std::unexpected(IoError::WRITE_FAILED);
        }
        written += static_cast<std::size_t>(n);
    }
    return {};
}
#endif

}  // namespace

auto write_file_atomic(const std::filesystem::path &target_path, std::string_view data,
                       SyncPolicy sync_policy) -> std::expected<void, IoError> {
    std::error_code ec;
    std::filesystem::path resolved_target = target_path;

    // Preserve symlinks by writing atomically to the symlink's real destination when present.
    if (std::filesystem::is_symlink(target_path, ec) && !ec) {
        const auto canonical_dest = std::filesystem::weakly_canonical(target_path, ec);
        if (!ec && !canonical_dest.empty()) {
            resolved_target = canonical_dest;
        }
    }

    const auto parent_dir = resolved_target.has_parent_path() ? resolved_target.parent_path()
                                                              : std::filesystem::path(".");
    if (!parent_dir.empty() && !std::filesystem::exists(parent_dir, ec)) {
        std::filesystem::create_directories(parent_dir, ec);
        if (ec) {
            return std::unexpected(IoError::ACCESS_DENIED);
        }
    }

    const auto temp_path = make_sibling_temp_path(resolved_target);

#ifdef _WIN32
    HANDLE handle = CreateFileW(temp_path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                FILE_ATTRIBUTE_TEMPORARY | FILE_ATTRIBUTE_HIDDEN, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        return std::unexpected(IoError::ACCESS_DENIED);
    }

    std::size_t written = 0;
    while (written < data.size()) {
        const auto chunk =
            static_cast<DWORD>(std::min<std::size_t>(data.size() - written, 16U * 1024U * 1024U));
        DWORD out_bytes = 0;
        if (!WriteFile(handle, data.data() + written, chunk, &out_bytes, nullptr)) {
            CloseHandle(handle);
            DeleteFileW(temp_path.c_str());
            return std::unexpected(IoError::WRITE_FAILED);
        }
        written += out_bytes;
    }

    if (!FlushFileBuffers(handle)) {
        CloseHandle(handle);
        DeleteFileW(temp_path.c_str());
        return std::unexpected(IoError::SYNC_FAILED);
    }
    CloseHandle(handle);

    // Strip temporary/hidden attributes before promoting temp file to final target.
    SetFileAttributesW(temp_path.c_str(), FILE_ATTRIBUTE_NORMAL);

    const bool target_exists = std::filesystem::exists(resolved_target, ec);
    constexpr int MAX_RETRIES = 6;
    for (int attempt = 0; attempt < MAX_RETRIES; ++attempt) {
        BOOL ok = FALSE;
        if (target_exists) {
            ok = ReplaceFileW(resolved_target.c_str(), temp_path.c_str(), nullptr,
                              REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr);
        } else {
            const DWORD flags = (sync_policy == SyncPolicy::FSYNC_DATA_AND_DIR)
                                    ? (MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)
                                    : MOVEFILE_REPLACE_EXISTING;
            ok = MoveFileExW(temp_path.c_str(), resolved_target.c_str(), flags);
        }

        if (ok) {
            return {};
        }

        const DWORD err = GetLastError();
        // Transient Windows Defender / search-indexer sharing locks clear within milliseconds.
        if ((err == ERROR_SHARING_VIOLATION || err == ERROR_ACCESS_DENIED) &&
            attempt + 1 < MAX_RETRIES) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5 * (attempt + 1)));
            continue;
        }
        break;
    }

    DeleteFileW(temp_path.c_str());
    return std::unexpected(IoError::RENAME_FAILED);
#else
    mode_t target_mode = 0644;
    struct stat st{};
    const bool has_existing = (::stat(resolved_target.c_str(), &st) == 0);
    if (has_existing) {
        target_mode = st.st_mode & 07777;
    }

    const int fd = ::open(temp_path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, target_mode);
    if (fd < 0) {
        return std::unexpected(errno == EACCES ? IoError::ACCESS_DENIED : IoError::WRITE_FAILED);
    }

    if (has_existing) {
        // Explicit fchmod overrides process umask so existing executable bits stay intact.
        (void)::fchmod(fd, target_mode);
    }

    if (auto res = write_all_posix(fd, data); !res) {
        ::close(fd);
        ::unlink(temp_path.c_str());
        return std::unexpected(res.error());
    }

    if (::fsync(fd) != 0) {
        ::close(fd);
        ::unlink(temp_path.c_str());
        return std::unexpected(IoError::SYNC_FAILED);
    }

    if (::close(fd) != 0) {
        ::unlink(temp_path.c_str());
        return std::unexpected(IoError::WRITE_FAILED);
    }

    if (::rename(temp_path.c_str(), resolved_target.c_str()) != 0) {
        ::unlink(temp_path.c_str());
        return std::unexpected(IoError::RENAME_FAILED);
    }

    if (sync_policy == SyncPolicy::FSYNC_DATA_AND_DIR) {
        const int dir_fd = ::open(parent_dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (dir_fd >= 0) {
            (void)::fsync(dir_fd);
            ::close(dir_fd);
        }
    }
    return {};
#endif
}

}  // namespace uyawa::platform
