// /////////////////////////////////////////////////////////////////////////////
// Name:        src/services/gitignore_filter.cpp
// Purpose:     Lightweight .gitignore glob matcher implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/services/gitignore_filter.hpp"

#include <fstream>
#include <sstream>

namespace uyawa::services {

void GitignoreFilter::ParseRules(std::string_view gitignore_text) {
    std::size_t pos = 0U;
    while (pos < gitignore_text.size()) {
        std::size_t nl = gitignore_text.find('\n', pos);
        if (nl == std::string_view::npos) {
            nl = gitignore_text.size();
        }
        std::string_view line = gitignore_text.substr(pos, nl - pos);
        pos = nl + 1U;

        while (!line.empty() &&
               (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
            line.remove_suffix(1U);
        }
        while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) {
            line.remove_prefix(1U);
        }
        if (line.empty() || line.front() == '#') {
            continue;
        }

        Rule rule;
        if (line.front() == '!') {
            rule.m_negated = true;
            line.remove_prefix(1U);
        }
        if (line.empty()) {
            continue;
        }
        if (line.back() == '/') {
            rule.m_dir_only = true;
            line.remove_suffix(1U);
        }
        if (!line.empty() && line.front() == '/') {
            rule.m_anchored = true;
            line.remove_prefix(1U);
        }
        if (line.find('/') != std::string_view::npos) {
            rule.m_anchored = true;
        }
        if (line.empty()) {
            continue;
        }
        rule.m_pattern = std::string(line);
        m_rules.push_back(std::move(rule));
    }
}

void GitignoreFilter::LoadFromFileIfExists(const std::filesystem::path &gitignore_path) {
    std::ifstream in(gitignore_path);
    if (!in.is_open()) {
        return;
    }
    std::ostringstream oss;
    oss << in.rdbuf();
    ParseRules(oss.str());
}

bool GitignoreFilter::GlobMatch(std::string_view pattern, std::string_view text) noexcept {
    std::size_t p = 0U;
    std::size_t t = 0U;
    std::size_t star_p = std::string_view::npos;
    std::size_t star_t = 0U;

    while (t < text.size()) {
        if (p < pattern.size() && (pattern[p] == '?' || pattern[p] == text[t])) {
            ++p;
            ++t;
        } else if (p < pattern.size() && pattern[p] == '*') {
            star_p = p++;
            star_t = t;
        } else if (star_p != std::string_view::npos) {
            p = star_p + 1U;
            t = ++star_t;
        } else {
            return false;
        }
    }
    while (p < pattern.size() && pattern[p] == '*') {
        ++p;
    }
    return p == pattern.size();
}

bool GitignoreFilter::IsIgnored(std::string_view rel_posix_path, EntryKind kind) const noexcept {
    // Always skip internal .git metadata directory.
    if (rel_posix_path == ".git" || rel_posix_path.starts_with(".git/")) {
        return true;
    }

    const std::size_t sep = rel_posix_path.find_last_of('/');
    const std::string_view basename =
        (sep == std::string_view::npos) ? rel_posix_path : rel_posix_path.substr(sep + 1U);

    bool ignored = false;
    for (const auto &rule : m_rules) {
        if (rule.m_dir_only && kind != EntryKind::DIRECTORY) {
            continue;
        }
        const bool matched = rule.m_anchored ? GlobMatch(rule.m_pattern, rel_posix_path)
                                             : GlobMatch(rule.m_pattern, basename);
        if (matched) {
            ignored = !rule.m_negated;
        }
    }
    return ignored;
}

}  // namespace uyawa::services
