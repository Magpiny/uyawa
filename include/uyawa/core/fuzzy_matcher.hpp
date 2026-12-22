// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/core/fuzzy_matcher.hpp
// Purpose:     fzy-style subsequence fuzzy matcher for Ctrl+P & Command Palette
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace uyawa::core {

struct FuzzyMatch {
    double m_score{0.0};
    std::vector<std::uint32_t> m_positions;
};

struct RankedFuzzyHit {
    std::size_t m_candidate_index{0};
    FuzzyMatch m_match;
};

/// @brief Scores `query` against `candidate` using boundary/consecutive bonuses.
/// Returns std::nullopt if `query` is not a case-insensitive subsequence of `candidate`.
[[nodiscard]] std::optional<FuzzyMatch> fuzzy_match(std::string_view query,
                                                    std::string_view candidate);

/// @brief Ranks `candidates` by descending fuzzy score, returning up to `max_results`.
[[nodiscard]] std::vector<RankedFuzzyHit> fuzzy_rank(std::string_view query,
                                                     std::span<const std::string> candidates,
                                                     std::size_t max_results = 50U);

}  // namespace uyawa::core
