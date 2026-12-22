// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/services/gitignore_filter.hpp
// Purpose:     Lightweight .gitignore glob matcher supporting negation & dir rules
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace uyawa::services {

enum class EntryKind : std::uint8_t { REGULAR_FILE, DIRECTORY };

/// @brief Matches workspace-relative POSIX paths against .gitignore rules.
class GitignoreFilter {
   public:
    GitignoreFilter() = default;
    ~GitignoreFilter() = default;

    GitignoreFilter(const GitignoreFilter &) = default;
    GitignoreFilter &operator=(const GitignoreFilter &) = default;
    GitignoreFilter(GitignoreFilter &&) noexcept = default;
    GitignoreFilter &operator=(GitignoreFilter &&) noexcept = default;

    /// @brief Parses lines from a `.gitignore` string and appends rules in order.
    void ParseRules(std::string_view gitignore_text);

    /// @brief Loads `.gitignore` from disk if present; silently succeeds if missing.
    void LoadFromFileIfExists(const std::filesystem::path &gitignore_path);

    /// @brief Returns true if `rel_posix_path` should be ignored.
    [[nodiscard]] bool IsIgnored(std::string_view rel_posix_path, EntryKind kind) const noexcept;

   private:
    struct Rule {
        std::string m_pattern;
        bool m_negated{false};
        bool m_dir_only{false};
        bool m_anchored{false};
    };

    [[nodiscard]] static bool GlobMatch(std::string_view pattern, std::string_view text) noexcept;

    std::vector<Rule> m_rules;
};

}  // namespace uyawa::services
