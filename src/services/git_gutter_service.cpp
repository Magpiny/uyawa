// /////////////////////////////////////////////////////////////////////////////
// Name:        src/services/git_gutter_service.cpp
// Purpose:     Line diff engine & zero-subprocess .git/HEAD reader implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/services/git_gutter_service.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string_view>

#include "uyawa/platform/process_spawner.hpp"

namespace uyawa::services {

std::vector<std::string> split_lines_utf8(std::string_view text) {
    std::vector<std::string> lines;
    std::size_t pos = 0U;
    while (pos <= text.size()) {
        const std::size_t nl = text.find('\n', pos);
        const std::size_t end = (nl == std::string_view::npos) ? text.size() : nl;
        std::string_view slice = text.substr(pos, end - pos);
        if (!slice.empty() && slice.back() == '\r') {
            slice.remove_suffix(1U);
        }
        lines.emplace_back(slice);
        if (nl == std::string_view::npos) {
            break;
        }
        pos = nl + 1U;
    }
    return lines;
}

std::vector<DiffHunk> compute_line_diff(std::span<const std::string> base_lines,
                                        std::span<const std::string> current_lines) {
    // Trim common prefix and suffix first so small edits in huge files run in O(delta).
    std::size_t prefix = 0U;
    while (prefix < base_lines.size() && prefix < current_lines.size() &&
           base_lines[prefix] == current_lines[prefix]) {
        ++prefix;
    }

    std::size_t old_end = base_lines.size();
    std::size_t new_end = current_lines.size();
    while (old_end > prefix && new_end > prefix &&
           base_lines[old_end - 1U] == current_lines[new_end - 1U]) {
        --old_end;
        --new_end;
    }

    if (prefix == old_end && prefix == new_end) {
        return {};
    }

    const std::size_t m = old_end - prefix;
    const std::size_t n = new_end - prefix;

    // Guardrail: for massive unrelated diffs (> 4000x4000), emit a single summary hunk.
    if (m * n > 4000000U) {
        const GutterDiffKind kind = (m == 0U)   ? GutterDiffKind::ADDED
                                    : (n == 0U) ? GutterDiffKind::DELETED_BELOW
                                                : GutterDiffKind::MODIFIED;
        return {DiffHunk{static_cast<uyawa::core::LineIndex>(prefix),
                         static_cast<uyawa::core::LineIndex>(m),
                         static_cast<uyawa::core::LineIndex>(prefix),
                         static_cast<uyawa::core::LineIndex>(n), kind}};
    }

    // Standard LCS DP table over the trimmed middle window [prefix, old_end) x [prefix, new_end).
    const std::size_t stride = n + 1U;
    std::vector<std::uint32_t> dp((m + 1U) * stride, 0U);
    for (std::size_t i = m; i-- > 0U;) {
        for (std::size_t j = n; j-- > 0U;) {
            if (base_lines[prefix + i] == current_lines[prefix + j]) {
                dp[(i * stride) + j] = dp[((i + 1U) * stride) + (j + 1U)] + 1U;
            } else {
                dp[(i * stride) + j] =
                    std::max(dp[((i + 1U) * stride) + j], dp[(i * stride) + (j + 1U)]);
            }
        }
    }

    std::vector<DiffHunk> hunks;
    std::size_t i = 0U;
    std::size_t j = 0U;

    while (i < m || j < n) {
        if (i < m && j < n && base_lines[prefix + i] == current_lines[prefix + j]) {
            ++i;
            ++j;
            continue;
        }

        const std::size_t old_start = prefix + i;
        const std::size_t new_start = prefix + j;
        while ((i < m || j < n) &&
               !(i < m && j < n && base_lines[prefix + i] == current_lines[prefix + j])) {
            if (i < m && (j == n || dp[((i + 1U) * stride) + j] >= dp[(i * stride) + (j + 1U)])) {
                ++i;
            } else {
                ++j;
            }
        }

        const auto old_cnt = static_cast<uyawa::core::LineIndex>((prefix + i) - old_start);
        const auto new_cnt = static_cast<uyawa::core::LineIndex>((prefix + j) - new_start);
        GutterDiffKind kind = GutterDiffKind::MODIFIED;
        if (old_cnt == 0U) {
            kind = GutterDiffKind::ADDED;
        } else if (new_cnt == 0U) {
            kind = GutterDiffKind::DELETED_BELOW;
        }
        hunks.push_back(DiffHunk{static_cast<uyawa::core::LineIndex>(old_start), old_cnt,
                                 static_cast<uyawa::core::LineIndex>(new_start), new_cnt, kind});
    }

    return hunks;
}

std::vector<GutterDiffKind> project_gutter_markers(std::span<const DiffHunk> hunks,
                                                   uyawa::core::LineIndex current_line_count) {
    std::vector<GutterDiffKind> markers(current_line_count, GutterDiffKind::UNCHANGED);
    if (current_line_count == 0U) {
        return markers;
    }

    for (const auto &h : hunks) {
        if (h.m_kind == GutterDiffKind::DELETED_BELOW) {
            const uyawa::core::LineIndex anchor =
                h.m_new_start > 0U ? std::min(h.m_new_start - 1U, current_line_count - 1U) : 0U;
            if (markers[anchor] == GutterDiffKind::UNCHANGED) {
                markers[anchor] = GutterDiffKind::DELETED_BELOW;
            }
        } else {
            const uyawa::core::LineIndex end =
                std::min(h.m_new_start + h.m_new_count, current_line_count);
            for (uyawa::core::LineIndex row = h.m_new_start; row < end; ++row) {
                markers[row] = h.m_kind;
            }
        }
    }
    return markers;
}

std::vector<SplitDiffRow> build_split_diff_rows(std::span<const std::string> base_lines,
                                                std::span<const std::string> current_lines) {
    const auto hunks = compute_line_diff(base_lines, current_lines);
    std::vector<SplitDiffRow> rows;
    rows.reserve(std::max(base_lines.size(), current_lines.size()) + hunks.size());

    std::size_t old_idx = 0U;
    std::size_t new_idx = 0U;

    auto emit_unchanged_until = [&](std::size_t old_limit, std::size_t new_limit) {
        while (old_idx < old_limit && new_idx < new_limit) {
            rows.push_back(SplitDiffRow{static_cast<uyawa::core::LineIndex>(old_idx + 1U),
                                        base_lines[old_idx],
                                        static_cast<uyawa::core::LineIndex>(new_idx + 1U),
                                        current_lines[new_idx], GutterDiffKind::UNCHANGED});
            ++old_idx;
            ++new_idx;
        }
    };

    for (const auto &h : hunks) {
        emit_unchanged_until(h.m_old_start, h.m_new_start);
        const std::size_t pair_count = std::max<std::size_t>(h.m_old_count, h.m_new_count);
        for (std::size_t k = 0U; k < pair_count; ++k) {
            SplitDiffRow row;
            const bool has_old = k < h.m_old_count && (h.m_old_start + k) < base_lines.size();
            const bool has_new = k < h.m_new_count && (h.m_new_start + k) < current_lines.size();
            if (has_old) {
                row.m_left_line_no = static_cast<uyawa::core::LineIndex>(h.m_old_start + k + 1U);
                row.m_left_text = base_lines[h.m_old_start + k];
            }
            if (has_new) {
                row.m_right_line_no = static_cast<uyawa::core::LineIndex>(h.m_new_start + k + 1U);
                row.m_right_text = current_lines[h.m_new_start + k];
            }
            if (has_old && has_new) {
                row.m_kind = GutterDiffKind::MODIFIED;
            } else if (has_new) {
                row.m_kind = GutterDiffKind::ADDED;
            } else {
                row.m_kind = GutterDiffKind::DELETED_BELOW;
            }
            rows.push_back(std::move(row));
        }
        old_idx = h.m_old_start + h.m_old_count;
        new_idx = h.m_new_start + h.m_new_count;
    }

    emit_unchanged_until(base_lines.size(), current_lines.size());
    return rows;
}

std::optional<std::filesystem::path> find_git_repo_root(const std::filesystem::path &path) {
    std::error_code ec;
    std::filesystem::path cur = std::filesystem::is_directory(path, ec) ? path : path.parent_path();
    while (!cur.empty()) {
        const auto git_entry = cur / ".git";
        if (std::filesystem::exists(git_entry, ec) && !ec) {
            return cur;
        }
        const auto parent = cur.parent_path();
        if (parent == cur) {
            break;
        }
        cur = parent;
    }
    return std::nullopt;
}

std::optional<std::string> read_git_branch_name(const std::filesystem::path &workspace_root) {
    const auto repo_root = find_git_repo_root(workspace_root);
    if (!repo_root.has_value()) {
        return std::nullopt;
    }
    std::error_code ec;
    const auto head_path = *repo_root / ".git" / "HEAD";
    if (!std::filesystem::is_regular_file(head_path, ec) || ec) {
        return std::nullopt;
    }
    std::ifstream in(head_path);
    std::string line;
    if (!std::getline(in, line)) {
        return std::nullopt;
    }
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ')) {
        line.pop_back();
    }
    constexpr std::string_view REF_PREFIX = "ref: refs/heads/";
    if (line.starts_with(REF_PREFIX)) {
        return line.substr(REF_PREFIX.size());
    }
    if (line.size() >= 7U) {
        return line.substr(0U, 7U);  // Detached HEAD short commit hash
    }
    return std::nullopt;
}

GitRepoStatus parse_git_status_porcelain(std::string_view porcelain_output) {
    GitRepoStatus st;
    st.m_is_repo = true;

    std::size_t pos = 0U;
    while (pos < porcelain_output.size()) {
        const std::size_t nl = porcelain_output.find('\n', pos);
        const std::size_t end = (nl == std::string_view::npos) ? porcelain_output.size() : nl;
        std::string_view line = porcelain_output.substr(pos, end - pos);
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1U);
        }
        pos = (nl == std::string_view::npos) ? porcelain_output.size() : (nl + 1U);
        if (line.empty()) {
            continue;
        }

        if (line.starts_with("## ")) {
            std::string_view hdr = line.substr(3U);
            // Parse "[ahead N, behind M]" suffix if present.
            if (const auto lb = hdr.rfind(" [");
                lb != std::string_view::npos && hdr.back() == ']') {
                const std::string_view meta = hdr.substr(lb + 2U, hdr.size() - lb - 3U);
                auto parse_num = [&](std::string_view key) -> std::uint32_t {
                    const auto kpos = meta.find(key);
                    if (kpos == std::string_view::npos) {
                        return 0U;
                    }
                    std::size_t i = kpos + key.size();
                    std::uint32_t val = 0U;
                    while (i < meta.size() && meta[i] >= '0' && meta[i] <= '9') {
                        val = (val * 10U) + static_cast<std::uint32_t>(meta[i] - '0');
                        ++i;
                    }
                    return val;
                };
                st.m_ahead = parse_num("ahead ");
                st.m_behind = parse_num("behind ");
                hdr = hdr.substr(0U, lb);
            }
            constexpr std::string_view kNoCommits = "No commits yet on ";
            constexpr std::string_view kInitial = "Initial commit on ";
            if (hdr.starts_with(kNoCommits)) {
                hdr.remove_prefix(kNoCommits.size());
            } else if (hdr.starts_with(kInitial)) {
                hdr.remove_prefix(kInitial.size());
            }
            if (const auto dots = hdr.find("..."); dots != std::string_view::npos) {
                hdr = hdr.substr(0U, dots);
            }
            if (!hdr.empty() && !hdr.starts_with("HEAD (")) {
                st.m_branch = std::string(hdr);
            }
            continue;
        }

        if (line.size() < 2U) {
            continue;
        }
        const char x = line[0];
        const char y = line[1];
        if (x == '?' && y == '?') {
            ++st.m_added;
        } else if (x == '!' && y == '!') {
            continue;  // Ignored
        } else if (x == 'D' || y == 'D') {
            ++st.m_deleted;
        } else if (x == 'A' || y == 'A') {
            ++st.m_added;
        } else if (x != ' ' || y != ' ') {
            ++st.m_modified;
        }
    }
    return st;
}

GitRepoStatus read_git_repo_status(const std::filesystem::path &workspace_root) {
    const auto repo_root = find_git_repo_root(workspace_root);
    if (!repo_root.has_value()) {
        return {};
    }

    auto proc = uyawa::platform::ChildProcess::Spawn(uyawa::platform::ProcessConfig{
        .m_executable = "git",
        .m_args = {"--no-pager", "status", "--porcelain=v1", "--branch"},
        .m_working_dir = *repo_root,
        .m_suppress_stderr = true,
    });
    if (!proc) {
        GitRepoStatus fallback;
        fallback.m_is_repo = true;
        if (auto b = read_git_branch_name(*repo_root); b) {
            fallback.m_branch = *b;
        }
        return fallback;
    }
    proc->CloseStdin();

    std::string output;
    std::array<char, 4096> chunk{};
    while (output.size() < 262144U) {
        const auto got = proc->ReadStdout(chunk);
        if (!got || *got == 0U) {
            break;
        }
        output.append(chunk.data(), *got);
    }

    GitRepoStatus st = parse_git_status_porcelain(output);
    if (st.m_branch.empty()) {
        if (auto b = read_git_branch_name(*repo_root); b) {
            st.m_branch = *b;
        }
    }
    return st;
}

std::optional<std::string> read_git_head_file_content(const std::filesystem::path &file_path) {
    std::error_code ec;
    const auto abs_file = std::filesystem::weakly_canonical(file_path, ec);
    if (ec || abs_file.empty()) {
        return std::nullopt;
    }
    const auto repo_root = find_git_repo_root(abs_file);
    if (!repo_root.has_value()) {
        return std::nullopt;
    }
    const auto rel = std::filesystem::relative(abs_file, *repo_root, ec);
    if (ec || rel.empty()) {
        return std::nullopt;
    }
    const std::string spec = "HEAD:" + rel.generic_string();
    auto proc = uyawa::platform::ChildProcess::Spawn(uyawa::platform::ProcessConfig{
        .m_executable = "git",
        .m_args = {"--no-pager", "show", spec},
        .m_working_dir = *repo_root,
        .m_suppress_stderr = true,
    });
    if (!proc) {
        return std::nullopt;
    }
    proc->CloseStdin();

    std::string output;
    std::array<char, 8192> chunk{};
    constexpr std::size_t kMaxHeadBytes = 4ULL * 1024ULL * 1024ULL;
    while (output.size() < kMaxHeadBytes) {
        const auto got = proc->ReadStdout(chunk);
        if (!got || *got == 0U) {
            break;
        }
        output.append(chunk.data(), *got);
    }
    if (output.empty()) {
        // Distinguish empty tracked file vs git error (untracked/not in HEAD): check ls-files.
        auto check = uyawa::platform::ChildProcess::Spawn(uyawa::platform::ProcessConfig{
            .m_executable = "git",
            .m_args = {"ls-files", "--error-unmatch", rel.generic_string()},
            .m_working_dir = *repo_root,
            .m_suppress_stderr = true,
        });
        if (!check) {
            return std::nullopt;
        }
        check->CloseStdin();
        std::string ls_out;
        while (true) {
            const auto got = check->ReadStdout(chunk);
            if (!got || *got == 0U) {
                break;
            }
            ls_out.append(chunk.data(), *got);
        }
        if (ls_out.empty()) {
            return std::nullopt;
        }
    }
    return output;
}

std::optional<GitBlameInfo> read_git_blame_line(const std::filesystem::path &file_path,
                                                std::uint32_t one_based_line) {
    if (one_based_line == 0U) {
        return std::nullopt;
    }
    std::error_code ec;
    const auto abs_file = std::filesystem::weakly_canonical(file_path, ec);
    if (ec || abs_file.empty()) {
        return std::nullopt;
    }
    const auto repo_root = find_git_repo_root(abs_file);
    if (!repo_root.has_value()) {
        return std::nullopt;
    }
    const auto rel = std::filesystem::relative(abs_file, *repo_root, ec);
    if (ec || rel.empty()) {
        return std::nullopt;
    }

    const std::string line_spec =
        std::to_string(one_based_line) + "," + std::to_string(one_based_line);
    auto proc = uyawa::platform::ChildProcess::Spawn(uyawa::platform::ProcessConfig{
        .m_executable = "git",
        .m_args = {"--no-pager", "blame", "--porcelain", "-L", line_spec, "--",
                   rel.generic_string()},
        .m_working_dir = *repo_root,
        .m_suppress_stderr = true,
    });
    if (!proc) {
        return std::nullopt;
    }
    proc->CloseStdin();

    std::string output;
    std::array<char, 4096> chunk{};
    while (output.size() < 65536U) {
        const auto got = proc->ReadStdout(chunk);
        if (!got || *got == 0U) {
            break;
        }
        output.append(chunk.data(), *got);
    }
    if (output.empty()) {
        return std::nullopt;
    }

    GitBlameInfo info;
    std::int64_t author_epoch = 0;
    std::istringstream iss(output);
    std::string line;
    bool first_line = true;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (first_line) {
            first_line = false;
            const auto sp = line.find(' ');
            const std::string hash = (sp == std::string::npos) ? line : line.substr(0U, sp);
            if (hash.size() < 7U) {
                return std::nullopt;
            }
            info.m_commit_short = hash.substr(0U, 7U);
            continue;
        }
        if (line.starts_with("author ")) {
            info.m_author = line.substr(7U);
        } else if (line.starts_with("author-time ")) {
            try {
                author_epoch = std::stoll(line.substr(12U));
            } catch (...) {
                author_epoch = 0;
            }
        } else if (line.starts_with("summary ")) {
            info.m_summary = line.substr(8U);
        }
    }

    if (info.m_commit_short == "0000000") {
        info.m_author = "You";
        info.m_relative_time = "Uncommitted";
        info.m_summary = "Not committed yet";
        return info;
    }

    if (author_epoch > 0) {
        const auto now_sec = std::chrono::duration_cast<std::chrono::seconds>(
                                 std::chrono::system_clock::now().time_since_epoch())
                                 .count();
        const std::int64_t diff = std::max<std::int64_t>(0, now_sec - author_epoch);
        if (diff < 60) {
            info.m_relative_time = "just now";
        } else if (diff < 3600) {
            info.m_relative_time = std::to_string(diff / 60) + "m ago";
        } else if (diff < 86400) {
            info.m_relative_time = std::to_string(diff / 3600) + "h ago";
        } else if (diff < 86400 * 30) {
            info.m_relative_time = std::to_string(diff / 86400) + "d ago";
        } else if (diff < 86400 * 365) {
            info.m_relative_time = std::to_string(diff / (86400 * 30)) + "mo ago";
        } else {
            info.m_relative_time = std::to_string(diff / (86400 * 365)) + "y ago";
        }
    }
    if (info.m_author.empty()) {
        return std::nullopt;
    }
    return info;
}

}  // namespace uyawa::services
