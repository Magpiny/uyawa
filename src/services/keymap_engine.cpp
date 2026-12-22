// /////////////////////////////////////////////////////////////////////////////
// Name:        src/services/keymap_engine.cpp
// Purpose:     Context-scoped stateful chorded keymap FSM implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/services/keymap_engine.hpp"

#include <algorithm>

namespace uyawa::services {

KeymapEngine::KeymapEngine(std::chrono::milliseconds chord_timeout) noexcept
    : m_chord_timeout(chord_timeout) {}

KeymapEngine KeymapEngine::CreateDefault() {
    KeymapEngine km;
    const auto ctrl = static_cast<std::uint8_t>(KeyMod::CTRL);
    const auto ctrl_shift = KeyMod::CTRL | KeyMod::SHIFT;
    const auto alt_shift = KeyMod::ALT | KeyMod::SHIFT;

    // Global workspace & Uyawa menu chords
    km.Bind(KeyContext::GLOBAL, KeyChord{{KeyStroke{'B', ctrl}}}, "view.toggle_sidebar");
    km.Bind(KeyContext::GLOBAL, KeyChord{{KeyStroke{'N', ctrl}}}, "file.new_tab");
    km.Bind(KeyContext::GLOBAL, KeyChord{{KeyStroke{'S', ctrl}}}, "file.save");
    km.Bind(KeyContext::GLOBAL, KeyChord{{KeyStroke{'Q', ctrl}}}, "app.quit");
    km.Bind(KeyContext::GLOBAL, KeyChord{{KeyStroke{'K', ctrl}, KeyStroke{'T', ctrl}}},
            "appearance.select_theme");
    km.Bind(KeyContext::GLOBAL, KeyChord{{KeyStroke{'K', ctrl}, KeyStroke{'S', ctrl}}},
            "keymap.open");

    // Editor-scoped editing & multi-cursor shortcuts
    km.Bind(KeyContext::EDITOR, KeyChord{{KeyStroke{'A', ctrl}}}, "editor.select_all");
    km.Bind(KeyContext::EDITOR, KeyChord{{KeyStroke{'D', ctrl}}}, "editor.select_next_occurrence");
    km.Bind(KeyContext::EDITOR, KeyChord{{KeyStroke{'Z', ctrl}}}, "editor.undo");
    km.Bind(KeyContext::EDITOR, KeyChord{{KeyStroke{'Z', ctrl_shift}}}, "editor.redo");
    km.Bind(KeyContext::EDITOR, KeyChord{{KeyStroke{'Y', ctrl}}}, "editor.redo");
    km.Bind(KeyContext::EDITOR, KeyChord{{KeyStroke{'C', ctrl}}}, "editor.copy");
    km.Bind(KeyContext::EDITOR, KeyChord{{KeyStroke{'X', ctrl}}}, "editor.cut");
    km.Bind(KeyContext::EDITOR, KeyChord{{KeyStroke{'V', ctrl}}}, "editor.paste");
    km.Bind(KeyContext::EDITOR, KeyChord{{KeyStroke{'D', alt_shift}}}, "editor.duplicate_line");
    return km;
}

void KeymapEngine::Bind(KeyContext context, KeyChord chord, std::string action_id) {
    if (chord.m_strokes.empty()) {
        return;
    }
    // Later bindings override earlier identical context+chord bindings (user overrides default).
    for (auto &b : m_bindings) {
        if (b.m_context == context && b.m_chord == chord) {
            b.m_action_id = std::move(action_id);
            return;
        }
    }
    m_bindings.push_back(Binding{context, std::move(chord), std::move(action_id)});
}

void KeymapEngine::ResetPending() noexcept {
    m_pending.clear();
}

bool KeymapEngine::ContextMatches(KeyContext binding_ctx, KeyContext active_ctx) noexcept {
    return binding_ctx == KeyContext::GLOBAL || binding_ctx == active_ctx;
}

std::string KeymapEngine::FormatChord(const std::vector<KeyStroke> &strokes) const {
    std::string out;
    for (std::size_t i = 0; i < strokes.size(); ++i) {
        if (i > 0U) {
            out += ' ';
        }
        const auto m = strokes[i].m_mods;
        if ((m & static_cast<std::uint8_t>(KeyMod::CTRL)) != 0U) {
            out += "Ctrl+";
        }
        if ((m & static_cast<std::uint8_t>(KeyMod::ALT)) != 0U) {
            out += "Alt+";
        }
        if ((m & static_cast<std::uint8_t>(KeyMod::SHIFT)) != 0U) {
            out += "Shift+";
        }
        if ((m & static_cast<std::uint8_t>(KeyMod::SUPER)) != 0U) {
            out += "Super+";
        }
        if (strokes[i].m_key_code >= 32U && strokes[i].m_key_code < 127U) {
            out.push_back(static_cast<char>(strokes[i].m_key_code));
        } else {
            out += "#" + std::to_string(strokes[i].m_key_code);
        }
    }
    return out;
}

KeyMatchResult KeymapEngine::ProcessKey(KeyContext context, KeyStroke stroke, TimePoint now) {
    if (!m_pending.empty() && (now - m_pending_since) > m_chord_timeout) {
        m_pending.clear();
    }

    std::vector<KeyStroke> candidate = m_pending;
    candidate.push_back(stroke);

    auto match_sequence = [&](const std::vector<KeyStroke> &seq) -> KeyMatchResult {
        const Binding *exact_match = nullptr;
        bool has_prefix = false;

        for (const auto &b : m_bindings) {
            if (!ContextMatches(b.m_context, context)) {
                continue;
            }
            const auto &target = b.m_chord.m_strokes;
            if (target.size() < seq.size()) {
                continue;
            }
            if (!std::equal(seq.begin(), seq.end(), target.begin())) {
                continue;
            }
            if (target.size() == seq.size()) {
                // Prefer specific context binding over GLOBAL binding.
                if (exact_match == nullptr || b.m_context != KeyContext::GLOBAL) {
                    exact_match = &b;
                }
            } else {
                has_prefix = true;
            }
        }

        if (exact_match != nullptr && !has_prefix) {
            m_pending.clear();
            return KeyMatchResult{KeyMatchStatus::MATCHED, exact_match->m_action_id, {}};
        }
        if (has_prefix) {
            m_pending = seq;
            m_pending_since = now;
            return KeyMatchResult{KeyMatchStatus::PENDING_CHORD, {}, FormatChord(seq) + " ..."};
        }
        return KeyMatchResult{KeyMatchStatus::NO_MATCH, {}, {}};
    };

    KeyMatchResult res = match_sequence(candidate);
    if (res.m_status == KeyMatchStatus::NO_MATCH && !m_pending.empty()) {
        // Chord prefix aborted; retry stroke cleanly from root state.
        m_pending.clear();
        res = match_sequence({stroke});
    }
    return res;
}

}  // namespace uyawa::services
