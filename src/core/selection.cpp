// /////////////////////////////////////////////////////////////////////////////
// Name:        src/core/selection.cpp
// Purpose:     Multi-cursor SelectionSet sorting, clamping, and overlap merging
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/core/selection.hpp"

#include <algorithm>

namespace uyawa::core {

SelectionSet::SelectionSet() : m_selections{Selection::Caret(0U)} {}

SelectionSet::SelectionSet(Selection primary) : m_selections{primary} {}

SelectionSet::SelectionSet(std::vector<Selection> selections)
    : m_selections(std::move(selections)) {
    NormalizeAndMerge();
}

void SelectionSet::SetSingle(Selection selection) {
    m_selections.clear();
    m_selections.push_back(selection);
}

void SelectionSet::Add(Selection selection) {
    m_selections.push_back(selection);
    NormalizeAndMerge();
}

void SelectionSet::ClampTo(ByteOffset max_byte) noexcept {
    for (auto &sel : m_selections) {
        sel.m_anchor = std::min(sel.m_anchor, max_byte);
        sel.m_head = std::min(sel.m_head, max_byte);
    }
    NormalizeAndMerge();
}

void SelectionSet::NormalizeAndMerge() {
    if (m_selections.empty()) {
        m_selections.push_back(Selection::Caret(0U));
        return;
    }

    std::sort(m_selections.begin(), m_selections.end(), [](const Selection &a, const Selection &b) {
        if (a.Start() != b.Start()) {
            return a.Start() < b.Start();
        }
        return a.End() < b.End();
    });

    std::vector<Selection> merged;
    merged.reserve(m_selections.size());
    merged.push_back(m_selections.front());

    for (std::size_t i = 1; i < m_selections.size(); ++i) {
        auto &prev = merged.back();
        const auto &cur = m_selections[i];
        const bool same_caret = prev.IsCaret() && cur.IsCaret() && prev.Start() == cur.Start();
        const bool overlaps = (!prev.IsCaret() || !cur.IsCaret()) && cur.Start() <= prev.End();

        if (same_caret) {
            continue;
        }
        if (overlaps) {
            const ByteOffset new_start = std::min(prev.Start(), cur.Start());
            const ByteOffset new_end = std::max(prev.End(), cur.End());
            if (cur.IsReversed() && prev.IsReversed()) {
                prev.m_anchor = new_end;
                prev.m_head = new_start;
            } else {
                prev.m_anchor = new_start;
                prev.m_head = new_end;
            }
            prev.m_goal_column = std::nullopt;
        } else {
            merged.push_back(cur);
        }
    }

    m_selections = std::move(merged);
}

}  // namespace uyawa::core
