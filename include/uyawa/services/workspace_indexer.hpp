// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/services/workspace_indexer.hpp
// Purpose:     .gitignore-aware std::jthread workspace file indexer & fuzzy query
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "uyawa/core/fuzzy_matcher.hpp"
#include "uyawa/services/gitignore_filter.hpp"

namespace uyawa::services {

using IndexCompletedCallback = std::function<void(std::size_t file_count)>;

struct FuzzyFileResult {
    std::string m_relative_path;
    uyawa::core::FuzzyMatch m_match;
};

/// @brief Scans a workspace directory off the UI thread honoring `.gitignore` rules.
///
/// Thread-safety: StartScan(), SnapshotPaths(), and FuzzyQuery() are thread-safe.
class WorkspaceIndexer {
   public:
    WorkspaceIndexer() = default;
    ~WorkspaceIndexer();

    WorkspaceIndexer(const WorkspaceIndexer &) = delete;
    WorkspaceIndexer &operator=(const WorkspaceIndexer &) = delete;
    WorkspaceIndexer(WorkspaceIndexer &&) = delete;
    WorkspaceIndexer &operator=(WorkspaceIndexer &&) = delete;

    /// @brief Cancels any active scan and launches a fresh std::jthread scan of `root`.
    void StartScan(const std::filesystem::path &root, IndexCompletedCallback on_completed = {});
    void CancelScan();

    [[nodiscard]] bool IsScanning() const noexcept { return m_scanning.load(); }
    [[nodiscard]] std::vector<std::string> SnapshotPaths() const;
    [[nodiscard]] std::vector<FuzzyFileResult> FuzzyQuery(std::string_view query,
                                                          std::size_t max_results = 30U) const;

   private:
    mutable std::mutex m_mutex;
    std::vector<std::string> m_paths;
    std::vector<std::uint64_t> m_char_masks;
    std::atomic<bool> m_scanning{false};
    std::jthread m_worker;
};

}  // namespace uyawa::services
