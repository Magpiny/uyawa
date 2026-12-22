// /////////////////////////////////////////////////////////////////////////////
// Name:        src/core/fuzzy_matcher.cpp
// Purpose:     fzy-style subsequence fuzzy matcher implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/core/fuzzy_matcher.hpp"

#include <algorithm>
#include <cctype>

namespace uyawa::core {

namespace {

[[nodiscard]] char to_lower_ch(char c) noexcept {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

[[nodiscard]] double position_bonus(std::string_view candidate, std::size_t idx,
                                    std::size_t basename_start) noexcept {
    double bonus = 0.0;
    if (idx >= basename_start) {
        bonus += 4.0;
    }
    if (idx == 0U || idx == basename_start) {
        return bonus + 12.0;
    }
    const char prev = candidate[idx - 1U];
    const char cur = candidate[idx];
    if (prev == '/' || prev == '\\') {
        return bonus + 11.0;
    }
    if (prev == '_' || prev == '-' || prev == '.' || prev == ' ') {
        return bonus + 9.0;
    }
    if (std::islower(static_cast<unsigned char>(prev)) != 0 &&
        std::isupper(static_cast<unsigned char>(cur)) != 0) {
        return bonus + 8.0;  // CamelCase hump
    }
    return bonus;
}

}  // namespace

std::optional<FuzzyMatch> fuzzy_match(std::string_view query, std::string_view candidate) {
    if (query.empty()) {
        return FuzzyMatch{0.0, {}};
    }
    if (query.size() > candidate.size()) {
        return std::nullopt;
    }

    // Fast subsequence pre-check before scoring.
    std::size_t qi = 0U;
    for (std::size_t ci = 0U; ci < candidate.size() && qi < query.size(); ++ci) {
        if (to_lower_ch(candidate[ci]) == to_lower_ch(query[qi])) {
            ++qi;
        }
    }
    if (qi < query.size()) {
        return std::nullopt;
    }

    const std::size_t last_sep = candidate.find_last_of("/\\");
    const std::size_t basename_start = (last_sep == std::string_view::npos) ? 0U : (last_sep + 1U);

    // Greedy-best-boundary alignment: prefers basename/word-start matches and consecutive runs.
    FuzzyMatch result;
    result.m_positions.reserve(query.size());
    std::size_t search_from = 0U;

    for (std::size_t q = 0U; q < query.size(); ++q) {
        const char qch = to_lower_ch(query[q]);
        const std::size_t rem = query.size() - q - 1U;

        // Compute rightmost valid index for query[q] so remaining chars can still match.
        std::size_t max_pos = candidate.size();
        if (rem > 0U) {
            std::size_t rq = query.size() - 1U;
            for (std::size_t rc = candidate.size(); rc-- > search_from;) {
                if (to_lower_ch(candidate[rc]) == to_lower_ch(query[rq])) {
                    if (rq == q + 1U) {
                        max_pos = rc;
                        break;
                    }
                    --rq;
                }
            }
        }

        std::size_t best_idx = search_from;
        double best_step = -1e9;
        for (std::size_t ci = search_from; ci < max_pos; ++ci) {
            if (to_lower_ch(candidate[ci]) != qch) {
                continue;
            }
            double step = position_bonus(candidate, ci, basename_start);
            if (!result.m_positions.empty()) {
                const std::size_t prev_pos = result.m_positions.back();
                if (ci == prev_pos + 1U) {
                    step += 10.0;  // Consecutive run bonus
                } else {
                    step -= static_cast<double>(ci - prev_pos - 1U) * 0.35;
                }
            }
            if (candidate[ci] == query[q]) {
                step += 0.5;  // Exact case match tie-breaker
            }
            if (step > best_step) {
                best_step = step;
                best_idx = ci;
            }
        }

        result.m_score += best_step;
        result.m_positions.push_back(static_cast<std::uint32_t>(best_idx));
        search_from = best_idx + 1U;
    }

    // Mild length penalty so exact/shorter filenames rank ahead of deeply nested paths.
    result.m_score -= static_cast<double>(candidate.size()) * 0.05;
    return result;
}

std::vector<RankedFuzzyHit> fuzzy_rank(std::string_view query,
                                       std::span<const std::string> candidates,
                                       std::size_t max_results) {
    std::vector<RankedFuzzyHit> hits;
    hits.reserve(std::min(candidates.size(), max_results * 2U));

    for (std::size_t i = 0U; i < candidates.size(); ++i) {
        if (auto m = fuzzy_match(query, candidates[i]); m) {
            hits.push_back(RankedFuzzyHit{i, std::move(*m)});
        }
    }

    const std::size_t keep = std::min(hits.size(), max_results);
    std::partial_sort(hits.begin(), hits.begin() + static_cast<std::ptrdiff_t>(keep), hits.end(),
                      [](const RankedFuzzyHit &a, const RankedFuzzyHit &b) {
                          return a.m_match.m_score > b.m_match.m_score;
                      });
    hits.resize(keep);
    return hits;
}

}  // namespace uyawa::core
