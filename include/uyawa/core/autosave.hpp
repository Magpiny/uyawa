// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/core/autosave.hpp
// Purpose:     Debounced & focus-loss AutosaveController with OS lock backoff
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>

#include "uyawa/core/command_bus.hpp"
#include "uyawa/core/types.hpp"

namespace uyawa::core {

enum class AutosaveMode : std::uint8_t { OFF, AFTER_DELAY, ON_FOCUS_LOSS };

enum class AutosaveTrigger : std::uint8_t { TIMER_TICK, FOCUS_LOST, MANUAL_FLUSH };

enum class AutosaveOutcome : std::uint8_t {
    SAVED,
    SKIPPED_CLEAN,
    SKIPPED_DISABLED,
    SKIPPED_UNTITLED,
    SKIPPED_DEBOUNCED,
    SKIPPED_BACKOFF
};

struct AutosaveConfig {
    AutosaveMode m_mode{AutosaveMode::AFTER_DELAY};
    std::chrono::milliseconds m_delay{1000};
    std::chrono::milliseconds m_initial_backoff{2000};
    std::chrono::milliseconds m_max_backoff{30000};
};

/// @brief Deterministic autosave scheduler for a single document buffer.
///
/// Handles cross-platform quirks cleanly:
/// - Debounces rapid keystrokes so Windows Defender / disk I/O are never hammered.
/// - Skips untitled buffers (routed to WAL crash recovery instead of disk).
/// - Uses exponential backoff on transient OS permission/AV sharing errors.
class AutosaveController {
   public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

    explicit AutosaveController(AutosaveConfig config = {}) noexcept : m_config(config) {}
    ~AutosaveController() = default;

    AutosaveController(const AutosaveController &) = delete;
    AutosaveController &operator=(const AutosaveController &) = delete;
    AutosaveController(AutosaveController &&) noexcept = default;
    AutosaveController &operator=(AutosaveController &&) noexcept = default;

    void SetConfig(AutosaveConfig config) noexcept { m_config = config; }
    [[nodiscard]] const AutosaveConfig &Config() const noexcept { return m_config; }

    /// @brief Records the timestamp of the most recent buffer mutation for debouncing.
    void NotifyEdit(TimePoint now) noexcept;

    /// @brief Evaluates whether an autosave should fire right now without touching disk.
    [[nodiscard]] AutosaveOutcome Evaluate(const CommandBus &bus,
                                           const std::optional<std::filesystem::path> &file_path,
                                           AutosaveTrigger trigger, TimePoint now) const noexcept;

    /// @brief Attempts an atomic autosave if due; marks the CommandBus clean on success.
    [[nodiscard]] auto Tick(CommandBus &bus, const std::optional<std::filesystem::path> &file_path,
                            AutosaveTrigger trigger, TimePoint now)
        -> std::expected<AutosaveOutcome, IoError>;

    [[nodiscard]] std::uint32_t ConsecutiveFailures() const noexcept {
        return m_consecutive_failures;
    }

   private:
    AutosaveConfig m_config;
    std::optional<TimePoint> m_last_edit_time;
    std::optional<TimePoint> m_backoff_until;
    std::uint32_t m_consecutive_failures{0};
};

}  // namespace uyawa::core
