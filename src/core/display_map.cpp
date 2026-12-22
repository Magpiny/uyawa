// /////////////////////////////////////////////////////////////////////////////
// Name:        src/core/display_map.cpp
// Purpose:     Code folding DisplayMap implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/core/display_map.hpp"

#include <algorithm>
#include <unordered_set>

namespace uyawa::core {

void DisplayMap::SetFoldRegions(std::vector<FoldRegion> regions) {
    std::unordered_set<LineIndex> previously_collapsed;
    for (const auto &r : m_regions) {
        if (r.m_collapsed) {
            previously_collapsed.insert(r.m_start_line);
        }
    }

    std::sort(regions.begin(), regions.end(), [](const FoldRegion &a, const FoldRegion &b) {
        if (a.m_start_line != b.m_start_line) {
            return a.m_start_line < b.m_start_line;
        }
        return a.m_end_line > b.m_end_line;
    });

    for (auto &r : regions) {
        if (previously_collapsed.contains(r.m_start_line)) {
            r.m_collapsed = true;
        }
    }
    m_regions = std::move(regions);
    RebuildHiddenSpans();
}

bool DisplayMap::ToggleFoldAt(LineIndex start_line) noexcept {
    for (auto &r : m_regions) {
        if (r.m_start_line == start_line && r.m_end_line > r.m_start_line) {
            r.m_collapsed = !r.m_collapsed;
            RebuildHiddenSpans();
            return true;
        }
    }
    return false;
}

void DisplayMap::FoldAll() noexcept {
    for (auto &r : m_regions) {
        if (r.m_end_line > r.m_start_line) {
            r.m_collapsed = true;
        }
    }
    RebuildHiddenSpans();
}

void DisplayMap::UnfoldAll() noexcept {
    for (auto &r : m_regions) {
        r.m_collapsed = false;
    }
    m_hidden_spans.clear();
}

bool DisplayMap::IsFoldHeader(LineIndex buffer_line) const noexcept {
    return std::any_of(m_regions.begin(), m_regions.end(), [buffer_line](const FoldRegion &r) {
        return r.m_start_line == buffer_line && r.m_end_line > r.m_start_line;
    });
}

bool DisplayMap::IsFoldCollapsed(LineIndex buffer_line) const noexcept {
    return std::any_of(m_regions.begin(), m_regions.end(), [buffer_line](const FoldRegion &r) {
        return r.m_start_line == buffer_line && r.m_collapsed;
    });
}

void DisplayMap::RebuildHiddenSpans() {
    m_hidden_spans.clear();
    for (const auto &r : m_regions) {
        if (!r.m_collapsed || r.m_end_line <= r.m_start_line) {
            continue;
        }
        const LineIndex first = r.m_start_line + 1U;
        const LineIndex last = r.m_end_line;
        if (!m_hidden_spans.empty() && first <= m_hidden_spans.back().m_last_hidden + 1U) {
            m_hidden_spans.back().m_last_hidden =
                std::max(m_hidden_spans.back().m_last_hidden, last);
        } else {
            m_hidden_spans.push_back(HiddenSpan{first, last, 0U});
        }
    }

    LineIndex total_hidden = 0U;
    for (auto &span : m_hidden_spans) {
        total_hidden += (span.m_last_hidden - span.m_first_hidden) + 1U;
        span.m_cumulative_hidden = total_hidden;
    }
}

LineIndex DisplayMap::VisualRowCount(LineIndex total_buffer_lines) const noexcept {
    if (m_hidden_spans.empty()) {
        return total_buffer_lines;
    }
    const LineIndex hidden = m_hidden_spans.back().m_cumulative_hidden;
    return hidden >= total_buffer_lines ? 1U : (total_buffer_lines - hidden);
}

LineIndex DisplayMap::VisualRowToBufferLine(LineIndex visual_row,
                                            LineIndex total_buffer_lines) const noexcept {
    if (total_buffer_lines == 0U) {
        return 0U;
    }
    LineIndex buf_line = visual_row;
    for (const auto &span : m_hidden_spans) {
        if (buf_line < span.m_first_hidden) {
            break;
        }
        buf_line += (span.m_last_hidden - span.m_first_hidden) + 1U;
    }
    return std::min(buf_line, total_buffer_lines - 1U);
}

LineIndex DisplayMap::BufferLineToVisualRow(LineIndex buffer_line) const noexcept {
    LineIndex hidden_before = 0U;
    for (const auto &span : m_hidden_spans) {
        if (buffer_line < span.m_first_hidden) {
            break;
        }
        if (buffer_line <= span.m_last_hidden) {
            return (span.m_first_hidden - 1U) - hidden_before;
        }
        hidden_before = span.m_cumulative_hidden;
    }
    return buffer_line - hidden_before;
}

std::vector<FoldRegion> DisplayMap::ComputeBraceFoldRegions(const TextBuffer &buffer) {
    std::vector<FoldRegion> regions;
    std::vector<LineIndex> open_stack;
    const LineIndex lines = buffer.LineCount();

    for (LineIndex row = 0U; row < lines; ++row) {
        const auto text = buffer.LineText(row);
        if (!text) {
            continue;
        }
        for (const char ch : *text) {
            if (ch == '{') {
                open_stack.push_back(row);
            } else if (ch == '}' && !open_stack.empty()) {
                const LineIndex start = open_stack.back();
                open_stack.pop_back();
                if (row > start) {
                    regions.push_back(FoldRegion{start, row, false});
                }
            }
        }
    }
    return regions;
}

}  // namespace uyawa::core
