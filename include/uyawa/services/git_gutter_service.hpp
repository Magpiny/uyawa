// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/services/git_gutter_service.hpp
// Purpose:     Line diff engine (Git gutter & SplitDiffView) and .git/HEAD reader
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "uyawa/core/types.hpp"

namespace uyawa::services {

enum class GutterDiffKind : std::uint8_t { UNCHANGED, ADDED, MODIFIED, DELETED_BELOW };

struct DiffHunk {
    uyawa::core::LineIndex m_old_start{0};
    uyawa::core::LineIndex m_old_count{0};
    uyawa::core::LineIndex m_new_start{0};
    uyawa::core::LineIndex m_new_count{0};
    GutterDiffKind m_kind{GutterDiffKind::MODIFIED};
};

/// @brief Aligned side-by-side row for the native Split Diff Viewer.
struct SplitDiffRow {
    std::optional<uyawa::core::LineIndex> m_left_line_no;  // 1-based when present
    std::string m_left_text;
    std::optional<uyawa::core::LineIndex> m_right_line_no;  // 1-based when present
    std::string m_right_text;
    GutterDiffKind m_kind{GutterDiffKind::UNCHANGED};
};

/// @brief Splits a UTF-8 document into LF-normalized lines (strips trailing '\r').
[[nodiscard]] std::vector<std::string> split_lines_utf8(std::string_view text);

/// @brief Computes line-level diff hunks between `base_lines` (e.g. HEAD) and `current_lines`.
[[nodiscard]] std::vector<DiffHunk> compute_line_diff(std::span<const std::string> base_lines,
                                                      std::span<const std::string> current_lines);

/// @brief Projects diff hunks into a dense per-line gutter marker array for `current_line_count`.
[[nodiscard]] std::vector<GutterDiffKind> project_gutter_markers(
    std::span<const DiffHunk> hunks, uyawa::core::LineIndex current_line_count);

/// @brief Builds aligned left/right rows for side-by-side Split Diff rendering.
[[nodiscard]] std::vector<SplitDiffRow> build_split_diff_rows(
    std::span<const std::string> base_lines, std::span<const std::string> current_lines);

/// @brief Walks upward from `path` to locate the enclosing Git repository root (contains `.git`).
[[nodiscard]] std::optional<std::filesystem::path> find_git_repo_root(
    const std::filesystem::path &path);

/// @brief Reads active Git branch name or detached short SHA directly from `.git/HEAD` (no fork).
[[nodiscard]] std::optional<std::string> read_git_branch_name(
    const std::filesystem::path &workspace_root);

/// @brief Live working-tree & branch summary for a Git repository (shown on StatusBar).
struct GitRepoStatus {
    bool m_is_repo{false};
    std::string m_branch;
    std::uint32_t m_added{0};     // staged new + untracked files
    std::uint32_t m_modified{0};  // staged or unstaged modified / renamed / typechanged
    std::uint32_t m_deleted{0};   // staged or unstaged deleted
    std::uint32_t m_ahead{0};     // commits ahead of upstream
    std::uint32_t m_behind{0};    // commits behind upstream

    [[nodiscard]] bool IsClean() const noexcept {
        return m_added == 0U && m_modified == 0U && m_deleted == 0U;
    }
};

/// @brief Pure parser for `git status --porcelain=v1 --branch` output.
[[nodiscard]] GitRepoStatus parse_git_status_porcelain(std::string_view porcelain_output);

/// @brief Queries live Git repo status asynchronously-friendly via `git status --porcelain=v1 -b`.
[[nodiscard]] GitRepoStatus read_git_repo_status(const std::filesystem::path &workspace_root);

/// @brief Inline Git blame metadata for a single source line (Zed / VS Code style).
struct GitBlameInfo {
    std::string m_commit_short;
    std::string m_author;
    std::string m_relative_time;
    std::string m_summary;
};

/// @brief Reads the `HEAD` revision of `file_path` via `git show HEAD:<rel>` if tracked.
[[nodiscard]] std::optional<std::string> read_git_head_file_content(
    const std::filesystem::path &file_path);

/// @brief Runs `git blame --porcelain -L line,line` to fetch inline blame for a single line.
[[nodiscard]] std::optional<GitBlameInfo> read_git_blame_line(
    const std::filesystem::path &file_path, std::uint32_t one_based_line);

}  // namespace uyawa::services
