// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/services/keymap_engine.hpp
// Purpose:     Context-scoped stateful chorded keymap FSM (e.g. Ctrl+K Ctrl+T)
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace uyawa::services {

enum class KeyContext : std::uint8_t { GLOBAL, EDITOR, SIDEBAR, PALETTE };

enum class KeyMod : std::uint8_t {
    NONE = 0U,
    CTRL = 1U << 0U,
    SHIFT = 1U << 1U,
    ALT = 1U << 2U,
    SUPER = 1U << 3U
};

[[nodiscard]] constexpr std::uint8_t operator|(KeyMod a, KeyMod b) noexcept {
    return static_cast<std::uint8_t>(a) | static_cast<std::uint8_t>(b);
}

[[nodiscard]] constexpr std::uint8_t operator|(std::uint8_t a, KeyMod b) noexcept {
    return a | static_cast<std::uint8_t>(b);
}

struct KeyStroke {
    std::uint32_t m_key_code{0};  // Normalized uppercase ASCII or platform key code
    std::uint8_t m_mods{0};

    [[nodiscard]] constexpr bool operator==(const KeyStroke &) const noexcept = default;
};

struct KeyChord {
    std::vector<KeyStroke> m_strokes;

    [[nodiscard]] bool operator==(const KeyChord &) const noexcept = default;
};

enum class KeyMatchStatus : std::uint8_t { NO_MATCH, PENDING_CHORD, MATCHED };

struct KeyMatchResult {
    KeyMatchStatus m_status{KeyMatchStatus::NO_MATCH};
    std::string m_action_id;
    std::string m_pending_label;
};

/// @brief Stateful multi-key chord matcher supporting focus scopes and chord timeouts.
class KeymapEngine {
   public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

    explicit KeymapEngine(
        std::chrono::milliseconds chord_timeout = std::chrono::milliseconds(1500)) noexcept;
    ~KeymapEngine() = default;

    KeymapEngine(const KeymapEngine &) = delete;
    KeymapEngine &operator=(const KeymapEngine &) = delete;
    KeymapEngine(KeymapEngine &&) noexcept = default;
    KeymapEngine &operator=(KeymapEngine &&) noexcept = default;

    /// @brief Creates a KeymapEngine preloaded with Uyawa's canonical v1.0 bindings.
    [[nodiscard]] static KeymapEngine CreateDefault();

    void Bind(KeyContext context, KeyChord chord, std::string action_id);
    void ResetPending() noexcept;

    /// @brief Processes one keystroke in `context` at timestamp `now`.
    [[nodiscard]] KeyMatchResult ProcessKey(KeyContext context, KeyStroke stroke, TimePoint now);

    [[nodiscard]] bool HasPendingChord() const noexcept { return !m_pending.empty(); }
    [[nodiscard]] std::string FormatChord(const std::vector<KeyStroke> &strokes) const;

   private:
    struct Binding {
        KeyContext m_context{KeyContext::GLOBAL};
        KeyChord m_chord;
        std::string m_action_id;
    };

    [[nodiscard]] static bool ContextMatches(KeyContext binding_ctx,
                                             KeyContext active_ctx) noexcept;

    std::chrono::milliseconds m_chord_timeout{1500};
    std::vector<Binding> m_bindings;
    std::vector<KeyStroke> m_pending;
    TimePoint m_pending_since{};
};

}  // namespace uyawa::services
